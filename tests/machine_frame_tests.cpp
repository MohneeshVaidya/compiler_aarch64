#include "machine_frame.hpp"

#include "arena.hpp"

#include <cstdio>
#include <cstdint>
#include <string_view>

static std::size_t tests_run = 0U;
static std::size_t tests_failed = 0U;

static void expect(bool condition, std::string_view name) {
    ++tests_run;
    if (condition) {
        std::printf("[PASS] %.*s\n", static_cast<int>(name.size()), name.data());
    } else {
        ++tests_failed;
        std::printf("[FAIL] %.*s\n", static_cast<int>(name.size()), name.data());
    }
}

struct TestFixture {
    Arena arena;
    MachineModule module;
    MachineFunction* function;
    MachineBasicBlock* block;
};

static bool fixture_init(TestFixture* fixture, std::size_t parameter_count = 0U) {
    if (fixture == nullptr || !arena_init(&fixture->arena)
        || !machine_module_init(&fixture->module, &fixture->arena)) {
        return false;
    }
    MachineType* types = nullptr;
    if (parameter_count != 0U) {
        void* memory = nullptr;
        if (!arena_allocate_array(&fixture->arena, parameter_count,
                sizeof(MachineType), alignof(MachineType), &memory)) {
            return false;
        }
        types = static_cast<MachineType*>(memory);
        for (std::size_t i = 0U; i < parameter_count; ++i) {
            types[i] = MachineType::I64;
        }
    }
    if (!machine_module_add_function(&fixture->module, "frame_test",
            MachineType::I32, types, parameter_count, &fixture->function)) {
        return false;
    }
    for (std::size_t i = 0U; i < parameter_count; ++i) {
        MachineFunctionParameter parameter{};
        if (!machine_function_add_parameter(&fixture->module,
                fixture->function, "arg", MachineType::I64, &parameter)) {
            return false;
        }
    }
    if (!machine_function_create_block(&fixture->module,
            fixture->function, "entry", &fixture->block)) {
        return false;
    }
    fixture->function->registers_allocated = true;
    return true;
}

static bool fixture_finish(TestFixture* fixture) {
    const MachineInstruction ret = machine_terminator(
        MachineOpcode::RET, nullptr, 0U);
    return machine_block_set_terminator(&fixture->module, fixture->block, &ret);
}

static void fixture_destroy(TestFixture* fixture) {
    if (fixture != nullptr) {
        arena_destroy(&fixture->arena);
    }
}

static void test_stack_object_layout_and_alignment() {
    TestFixture fixture{};
    bool ok = fixture_init(&fixture);
    MachineFrameIndex first{};
    MachineFrameIndex second{};
    MachineFrameIndex third{};
    ok = ok && machine_function_add_stack_object(&fixture.module,
        fixture.function, 1U, 1U, MachineStackObjectKind::Local, &first);
    ok = ok && machine_function_add_stack_object(&fixture.module,
        fixture.function, 8U, 8U, MachineStackObjectKind::Spill, &second);
    ok = ok && machine_function_add_stack_object(&fixture.module,
        fixture.function, 16U, 16U, MachineStackObjectKind::Structure, &third);
    ok = ok && fixture_finish(&fixture);
    MachineFrameLayout layout{};
    MachineFrameError error{};
    ok = ok && machine_frame_layout_compute(&fixture.arena,
        fixture.function, &layout, &error);
    expect(ok && layout.object_count == 3U
        && layout.objects[0].frame_index.id == first.id
        && layout.objects[0].stack_pointer_offset == 0U
        && layout.objects[1].stack_pointer_offset == 8U
        && layout.objects[2].stack_pointer_offset == 16U
        && layout.local_frame_size == 32U
        && layout.total_frame_size == 48U,
        "stack objects receive aligned offsets and a 16-byte aligned frame");
    fixture_destroy(&fixture);
}

static void test_incoming_stack_argument_layout() {
    TestFixture fixture{};
    bool ok = fixture_init(&fixture, 10U);
    ok = ok && fixture_finish(&fixture);
    MachineFrameLayout layout{};
    MachineFrameError error{};
    ok = ok && machine_frame_layout_compute(&fixture.arena,
        fixture.function, &layout, &error);
    expect(ok && layout.incoming_argument_count == 10U
        && layout.incoming_arguments[7].passed_in_register
        && !layout.incoming_arguments[8].passed_in_register
        && layout.incoming_arguments[8].entry_stack_pointer_offset == 0U
        && layout.incoming_arguments[9].entry_stack_pointer_offset == 8U
        && layout.incoming_stack_argument_size == 16U,
        "incoming arguments beyond X0-X7 map to caller stack slots");
    fixture_destroy(&fixture);
}

static void test_outgoing_stack_argument_area() {
    TestFixture fixture{};
    bool ok = fixture_init(&fixture);
    MachineType types[10]{};
    MachineCallArgument arguments[10]{};
    for (std::size_t i = 0U; i < 10U; ++i) {
        types[i] = MachineType::I64;
        arguments[i].argument_index = static_cast<std::uint32_t>(i);
        arguments[i].passed_in_register = i < 8U;
        arguments[i].required_register = static_cast<MachinePhysicalRegister>(i);
        arguments[i].stack_argument_index = i < 8U
            ? 0U : static_cast<std::uint32_t>(i - 8U);
        arguments[i].assigned_source_register = MachinePhysicalRegister::X9;
        arguments[i].source_register_assigned = true;
    }
    MachineCallInfo call{};
    call.arguments = arguments;
    call.argument_count = 10U;
    call.parameter_types = types;
    call.parameter_count = 10U;
    call.return_type = MachineType::Void;
    const MachineOperand move_operands[2] = {
        machine_operand_preg(MachinePhysicalRegister::X0),
        machine_operand_preg(MachinePhysicalRegister::X1)
    };
    MachineInstruction bl = machine_instruction(
        MachineOpcode::MOV, move_operands, 2U);
    bl.call_info = &call;
    const bool appended = machine_block_append_instruction(&fixture.module,
        fixture.block, &bl);
    ok = ok && appended;
    const bool finished = fixture_finish(&fixture);
    ok = ok && finished;
    MachineFrameLayout layout{};
    MachineFrameError error{};
    ok = ok && machine_frame_layout_compute(&fixture.arena,
        fixture.function, &layout, &error);
    expect(ok && layout.outgoing_stack_argument_size == 16U
        && layout.local_frame_size == 16U,
        "outgoing stack arguments reserve one eight-byte slot per stack argument");
    fixture_destroy(&fixture);
}

static void test_callee_saved_register_discovery() {
    TestFixture fixture{};
    bool ok = fixture_init(&fixture);
    const MachineOperand operands[2] = {
        machine_operand_preg(MachinePhysicalRegister::X19),
        machine_operand_preg(MachinePhysicalRegister::W23)
    };
    const MachineInstruction use = machine_instruction(
        MachineOpcode::MOV, operands, 2U);
    ok = ok && machine_block_append_instruction(&fixture.module,
        fixture.block, &use);
    ok = ok && fixture_finish(&fixture);
    MachineFrameLayout layout{};
    MachineFrameError error{};
    ok = ok && machine_frame_layout_compute(&fixture.arena,
        fixture.function, &layout, &error);
    const std::uint64_t expected = (std::uint64_t{1} << 19U)
        | (std::uint64_t{1} << 23U);
    expect(ok && layout.callee_saved_gpr_mask == expected
        && layout.callee_saved_register_count == 2U
        && layout.callee_saved_registers[0].register_view
            == MachinePhysicalRegister::X19
        && layout.callee_saved_registers[0].stack_pointer_offset == 0U
        && layout.callee_saved_registers[1].register_view
            == MachinePhysicalRegister::X23
        && layout.callee_saved_registers[1].stack_pointer_offset == 8U
        && layout.callee_saved_gpr_save_size == 16U
        && layout.local_frame_size == 16U,
        "callee-saved X/W aliases receive aligned save slots by architectural identity");
    fixture_destroy(&fixture);
}

static void test_reject_unallocated_function() {
    TestFixture fixture{};
    bool ok = fixture_init(&fixture);
    fixture.function->registers_allocated = false;
    ok = ok && fixture_finish(&fixture);
    MachineFrameLayout layout{};
    MachineFrameError error{};
    const bool result = machine_frame_layout_compute(&fixture.arena,
        fixture.function, &layout, &error);
    expect(ok && !result
        && error.kind == MachineFrameErrorKind::FunctionNotAllocated,
        "frame layout requires physical register allocation");
    fixture_destroy(&fixture);
}

int main() {
    test_stack_object_layout_and_alignment();
    test_incoming_stack_argument_layout();
    test_outgoing_stack_argument_area();
    test_callee_saved_register_discovery();
    test_reject_unallocated_function();
    std::printf("%zu/%zu tests passed\n", tests_run - tests_failed, tests_run);
    return tests_failed == 0U ? 0 : 1;
}
