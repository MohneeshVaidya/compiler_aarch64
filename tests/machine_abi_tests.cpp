#include "machine_abi.hpp"

#include "arena.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>

static int tests_run = 0;
static int failures = 0;

static void check(bool condition, const char* description) {
    ++tests_run;

    if (condition) {
        std::printf("[PASS] %s\n", description);
    } else {
        std::printf("[FAIL] %s\n", description);
        ++failures;
    }
}

static bool build_nine_argument_function(
    Arena* arena,
    MachineModule* module,
    MachineFunction** function_result,
    MachineFrameLayout* frame
) {
    if (arena == nullptr || module == nullptr
        || function_result == nullptr || frame == nullptr
        || !arena_init(arena)
        || !machine_module_init(module, arena)) {
        return false;
    }

    MachineFunction* function = nullptr;

    if (!machine_module_add_function(
            module, "nine_arguments", MachineType::Void,
            nullptr, 0U, &function)) {
        return false;
    }

    MachineBasicBlock* entry = nullptr;

    if (!machine_function_create_block(
            module, function, "entry", &entry)) {
        return false;
    }

    for (std::uint32_t i = 0U; i < 9U; ++i) {
        MachineFunctionParameter parameter{};

        if (!machine_function_add_parameter(
                module, function, "arg", MachineType::I64, &parameter)) {
            return false;
        }

        const MachinePhysicalRegister destination =
            static_cast<MachinePhysicalRegister>(
                static_cast<std::uint8_t>(MachinePhysicalRegister::X9)
                + static_cast<std::uint8_t>(i)
            );

        const MachineOperand operands[] = {
            machine_operand_preg(destination),
            machine_operand_immediate(static_cast<std::int64_t>(i))
        };

        MachineInstruction arg = machine_instruction(
            MachineOpcode::ARG, operands, 2U);

        if (!machine_block_append_instruction(module, entry, &arg)) {
            return false;
        }
    }

    MachineInstruction ret = machine_terminator(
        MachineOpcode::RETURN, nullptr, 0U);

    if (!machine_block_set_terminator(module, entry, &ret)) {
        return false;
    }

    // This fixture models the post-register-allocation state expected by
    // the ABI lowering pass. Each ARG destination is already physical.
    function->registers_allocated = true;

    MachineFrameError frame_error{};

    if (!machine_frame_layout_compute(
            arena, function, frame, &frame_error)) {
        std::printf("Frame layout failed: %.*s\n",
            static_cast<int>(frame_error.message.size()),
            frame_error.message.data());
        return false;
    }

    *function_result = function;
    return true;
}

static void test_register_and_stack_argument_lowering() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    MachineFrameLayout frame{};

    const bool built = build_nine_argument_function(
        &arena, &module, &function, &frame);

    MachineABIError abi_error{};
    const bool lowered = built
        && machine_abi_lower_incoming_arguments(
            function, &frame, &abi_error);

    bool has_eight_moves = false;
    bool has_stack_load = false;
    bool no_arg_pseudo_instructions = false;

    if (lowered) {
        MachineBasicBlock* entry = machine_function_get_block(
            function, function->entry_block_id);

        std::size_t move_count = 0U;
        std::size_t load_count = 0U;
        std::size_t arg_count = 0U;

        if (entry != nullptr) {
            for (std::size_t i = 0U; i < entry->instruction_count; ++i) {
                const MachineInstruction& instruction =
                    entry->instructions[i];

                if (instruction.opcode == MachineOpcode::MOV) {
                    ++move_count;
                } else if (instruction.opcode == MachineOpcode::LDR) {
                    ++load_count;
                } else if (instruction.opcode == MachineOpcode::ARG) {
                    ++arg_count;
                }
            }
        }

        has_eight_moves = move_count == 8U;
        has_stack_load = load_count == 1U;
        no_arg_pseudo_instructions = arg_count == 0U;
    }

    check(lowered,
        "incoming argument lowering accepts eight register args and one stack arg");
    check(has_eight_moves,
        "first eight incoming arguments become register MOV instructions");
    check(has_stack_load,
        "ninth incoming argument becomes an SP-relative LDR");
    check(no_arg_pseudo_instructions,
        "successful incoming argument lowering removes all ARG pseudo-instructions");

    arena_destroy(&arena);
}


static void test_boolean_stack_argument_uses_byte_load() {
    Arena arena{};
    MachineModule module{};
    bool built = arena_init(&arena) && machine_module_init(&module, &arena);
    MachineFunction* function = nullptr;
    built = built && machine_module_add_function(&module, "bool_stack_argument",
        MachineType::Void, nullptr, 0U, &function);
    MachineBasicBlock* entry = nullptr;
    built = built && machine_function_create_block(&module, function, "entry", &entry);
    for (std::uint32_t i = 0U; i < 9U && built; ++i) {
        const MachineType type = i == 8U ? MachineType::Bool : MachineType::I64;
        MachineFunctionParameter parameter{};
        built = machine_function_add_parameter(&module, function, "p", type, &parameter);
        const MachinePhysicalRegister destination = i == 8U
            ? MachinePhysicalRegister::W9
            : static_cast<MachinePhysicalRegister>(
                static_cast<std::uint8_t>(MachinePhysicalRegister::X9)
                + static_cast<std::uint8_t>(i));
        const MachineOperand operands[] = {
            machine_operand_preg(destination),
            machine_operand_immediate(static_cast<std::int64_t>(i))
        };
        const MachineInstruction arg = machine_instruction(MachineOpcode::ARG, operands, 2U);
        built = built && machine_block_append_instruction(&module, entry, &arg);
    }
    const MachineInstruction ret = machine_terminator(MachineOpcode::RETURN, nullptr, 0U);
    built = built && machine_block_set_terminator(&module, entry, &ret);
    function->registers_allocated = true;
    MachineFrameLayout frame{};
    MachineFrameError frame_error{};
    built = built && machine_frame_layout_compute(&arena, function, &frame, &frame_error);
    MachineABIError abi_error{};
    const bool lowered = built && machine_abi_lower_incoming_arguments(function, &frame, &abi_error);
    bool has_byte_load = false;
    bool has_word_load = false;
    if (lowered) {
        for (std::size_t i = 0U; i < entry->instruction_count; ++i) {
            has_byte_load = has_byte_load || entry->instructions[i].opcode == MachineOpcode::LDRB;
            has_word_load = has_word_load || entry->instructions[i].opcode == MachineOpcode::LDR;
        }
    }
    check(lowered, "incoming Boolean stack argument lowering succeeds");
    check(has_byte_load && !has_word_load,
        "Boolean stack argument is zero-extended with LDRB rather than a word load");
    arena_destroy(&arena);
}

static void test_lowering_requires_register_allocation() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    MachineFrameLayout frame{};

    bool built = arena_init(&arena)
        && machine_module_init(&module, &arena);

    built = built && machine_module_add_function(
        &module, "unallocated", MachineType::Void,
        nullptr, 0U, &function);

    if (built) {
        function->registers_allocated = false;
    }

    MachineABIError error{};
    const bool lowered = built
        && machine_abi_lower_incoming_arguments(
            function, &frame, &error);

    check(built && !lowered
        && error.kind == MachineABIErrorKind::FunctionNotAllocated,
        "incoming argument lowering rejects unallocated Machine IR");

    arena_destroy(&arena);
}

int main() {
    test_register_and_stack_argument_lowering();
    test_boolean_stack_argument_uses_byte_load();
    test_lowering_requires_register_allocation();

    std::printf("\n%d tests, %d failures\n",
        tests_run, failures);

    return failures == 0 ? 0 : 1;
}
