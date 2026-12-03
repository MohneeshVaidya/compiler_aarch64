#include "instruction_selection.hpp"

#include "arena.hpp"
#include "ast.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>

static int failures = 0;
static int tests_run = 0;

static void check(bool condition, const char* name) {
    ++tests_run;
    if (condition) {
        std::printf("[PASS] %s\n", name);
    } else {
        std::printf("[FAIL] %s\n", name);
        ++failures;
    }
}

static bool initialize(
    Arena* arena,
    MachineModule* module,
    InstructionSelectionContext* selection
) {
    return arena_init(arena)
        && machine_module_init(module, arena)
        && instruction_selection_init(selection, arena, module);
}

static void test_context_initialization() {
    Arena arena{};
    MachineModule module{};
    InstructionSelectionContext selection{};
    const bool initialized = initialize(&arena, &module, &selection);
    check(initialized && selection.current_function == nullptr
        && selection.current_block == nullptr
        && instruction_selection_error(&selection) == nullptr,
        "selection context initializes against its Machine IR arena");
    arena_destroy(&arena);
}

static void test_arena_mismatch_rejected() {
    Arena first{};
    Arena second{};
    MachineModule module{};
    InstructionSelectionContext selection{};
    const bool initialized = arena_init(&first) && arena_init(&second)
        && machine_module_init(&module, &first);
    check(initialized && !instruction_selection_init(&selection, &second, &module),
        "selection context rejects a mismatched arena");
    arena_destroy(&first);
    arena_destroy(&second);
}

static void test_begin_function_and_entry_block() {
    Arena arena{};
    MachineModule module{};
    InstructionSelectionContext selection{};
    MachineFunction* function = nullptr;
    const bool initialized = initialize(&arena, &module, &selection);
    const bool begun = initialized
        && instruction_selection_begin_function(&selection, "main",
            MachineType::I32, nullptr, 0U, &function);
    check(begun && function != nullptr && function->has_entry_block
        && selection.current_function == function
        && selection.current_block == machine_function_get_block(
            function, function->entry_block_id),
        "begin-function creates and selects the entry block");
    arena_destroy(&arena);
}

static void test_parameter_emits_arg() {
    Arena arena{};
    MachineModule module{};
    InstructionSelectionContext selection{};
    MachineFunction* function = nullptr;
    MachineFunctionParameter parameter{};
    const bool initialized = initialize(&arena, &module, &selection);
    const bool begun = initialized
        && instruction_selection_begin_function(&selection, "identity",
            MachineType::I32, nullptr, 0U, &function);
    const bool added = begun && instruction_selection_add_parameter(
        &selection, "value", MachineType::I32, &parameter);
    MachineBasicBlock* entry = function == nullptr ? nullptr
        : machine_function_get_block(function, function->entry_block_id);
    check(added && parameter.index == 0U
        && parameter.type == MachineType::I32
        && entry != nullptr && entry->instruction_count == 1U
        && entry->instructions[0].opcode == MachineOpcode::ARG
        && entry->instructions[0].operands[0].data.reg.virtual_register_id
            == parameter.virtual_register_id,
        "adding a parameter creates its virtual register and ARG instruction");
    arena_destroy(&arena);
}

static void test_parameter_signature_is_enforced() {
    Arena arena{};
    MachineModule module{};
    InstructionSelectionContext selection{};
    MachineFunction* function = nullptr;
    const MachineType signature[] = {MachineType::I32};
    const bool initialized = initialize(&arena, &module, &selection);
    const bool begun = initialized
        && instruction_selection_begin_function(&selection, "f",
            MachineType::I32, signature, 1U, &function);
    MachineFunctionParameter parameter{};
    const bool first = begun && instruction_selection_add_parameter(
        &selection, "x", MachineType::I32, &parameter);
    const bool second = first && !instruction_selection_add_parameter(
        &selection, "y", MachineType::I32, nullptr);
    check(first && second
        && instruction_selection_error(&selection) != nullptr
        && instruction_selection_error(&selection)->kind
            == InstructionSelectionErrorKind::MachineIRFailure,
        "function parameters must match the declared Machine IR signature");
    arena_destroy(&arena);
}

static void test_register_creation_and_instruction_emission() {
    Arena arena{};
    MachineModule module{};
    InstructionSelectionContext selection{};
    MachineFunction* function = nullptr;
    std::uint32_t value_id = 0U;
    const bool initialized = initialize(&arena, &module, &selection);
    const bool begun = initialized
        && instruction_selection_begin_function(&selection, "constant",
            MachineType::I32, nullptr, 0U, &function);
    const bool created = begun && instruction_selection_create_register(
        &selection, MachineType::I32, &value_id);
    const MachineOperand operands[] = {
        machine_operand_vreg(value_id), machine_operand_immediate(42)
    };
    const bool emitted = created && instruction_selection_emit(
        &selection, MachineOpcode::MOV, operands, 2U);
    check(emitted && selection.current_block->instruction_count == 1U
        && selection.current_block->instructions[0].opcode == MachineOpcode::MOV
        && machine_function_get_virtual_register(function, value_id) != nullptr,
        "selection creates typed virtual registers and emits instructions");
    arena_destroy(&arena);
}

static void test_block_creation_and_insertion_point() {
    Arena arena{};
    MachineModule module{};
    InstructionSelectionContext selection{};
    MachineFunction* function = nullptr;
    MachineBasicBlock* body = nullptr;
    const bool initialized = initialize(&arena, &module, &selection);
    const bool begun = initialized
        && instruction_selection_begin_function(&selection, "blocks",
            MachineType::Void, nullptr, 0U, &function);
    const bool created = begun && instruction_selection_create_block(
        &selection, "body", &body);
    const bool selected = created && instruction_selection_set_insert_point(
        &selection, body);
    check(selected && body != nullptr && selection.current_block == body
        && body->id != function->entry_block_id,
        "selection creates blocks and changes the insertion point");
    arena_destroy(&arena);
}

static void test_foreign_block_rejected() {
    Arena arena{};
    MachineModule module{};
    InstructionSelectionContext selection{};
    MachineFunction* first = nullptr;
    MachineFunction* second = nullptr;
    MachineBasicBlock* foreign = nullptr;
    const bool initialized = initialize(&arena, &module, &selection);
    const bool first_begun = initialized
        && instruction_selection_begin_function(&selection, "first",
            MachineType::Void, nullptr, 0U, &first);
    const bool created = first_begun
        && instruction_selection_create_block(&selection, "foreign", &foreign);
    const bool ended = created && instruction_selection_end_function(&selection);
    const bool second_begun = ended
        && instruction_selection_begin_function(&selection, "second",
            MachineType::Void, nullptr, 0U, &second);
    const bool rejected = second_begun
        && !instruction_selection_set_insert_point(&selection, foreign);
    check(rejected && first != second
        && instruction_selection_error(&selection)->kind
            == InstructionSelectionErrorKind::InvalidBlock,
        "insertion point rejects blocks owned by another function");
    arena_destroy(&arena);
}

static void test_terminator_and_successor() {
    Arena arena{};
    MachineModule module{};
    InstructionSelectionContext selection{};
    MachineFunction* function = nullptr;
    MachineBasicBlock* exit_block = nullptr;
    const bool initialized = initialize(&arena, &module, &selection);
    const bool begun = initialized
        && instruction_selection_begin_function(&selection, "branch",
            MachineType::Void, nullptr, 0U, &function);
    const bool created = begun && instruction_selection_create_block(
        &selection, "exit", &exit_block);
    const std::uint32_t exit_id = exit_block == nullptr ? 0U : exit_block->id;
    const MachineOperand branch_operands[] = {machine_operand_block(exit_id)};
    const bool successor = created
        && instruction_selection_add_successor(&selection, exit_id);
    const bool terminated = successor && instruction_selection_terminate(
        &selection, MachineOpcode::B, branch_operands, 1U);
    check(terminated && selection.current_block->terminator != nullptr
        && selection.current_block->successor_count == 1U
        && selection.current_block->successors[0] == exit_id,
        "selection emits block terminators and explicit CFG successors");
    arena_destroy(&arena);
}

static void test_unknown_successor_rejected() {
    Arena arena{};
    MachineModule module{};
    InstructionSelectionContext selection{};
    MachineFunction* function = nullptr;
    const bool initialized = initialize(&arena, &module, &selection);
    const bool begun = initialized
        && instruction_selection_begin_function(&selection, "bad_cfg",
            MachineType::Void, nullptr, 0U, &function);
    const bool rejected = begun
        && !instruction_selection_add_successor(&selection, 999U);
    check(rejected && instruction_selection_error(&selection)->kind
        == InstructionSelectionErrorKind::MachineIRFailure,
        "selection rejects CFG successors that do not exist");
    arena_destroy(&arena);
}

static void test_stack_object_creation() {
    Arena arena{};
    MachineModule module{};
    InstructionSelectionContext selection{};
    MachineFunction* function = nullptr;
    MachineFrameIndex frame_index{};
    const bool initialized = initialize(&arena, &module, &selection);
    const bool begun = initialized
        && instruction_selection_begin_function(&selection, "stack",
            MachineType::Void, nullptr, 0U, &function);
    const bool created = begun && instruction_selection_add_stack_object(
        &selection, 16U, 8U, MachineStackObjectKind::Local, &frame_index);
    check(created && frame_index.id == 0U
        && function->stack_object_count == 1U
        && function->stack_objects[0].size == 16U,
        "selection creates stack objects through the Machine IR interface");
    arena_destroy(&arena);
}

static void test_expression_value_binding() {
    Arena arena{};
    MachineModule module{};
    InstructionSelectionContext selection{};
    MachineFunction* function = nullptr;
    Expr expression{};
    std::uint32_t value_id = 0U;
    std::uint32_t retrieved_id = 99U;
    const bool initialized = initialize(&arena, &module, &selection);
    const bool begun = initialized
        && instruction_selection_begin_function(&selection, "values",
            MachineType::I32, nullptr, 0U, &function);
    const bool created = begun && instruction_selection_create_register(
        &selection, MachineType::I32, &value_id);
    const bool bound = created && instruction_selection_bind_value(
        &selection, &expression, value_id);
    const bool retrieved = bound && instruction_selection_get_value(
        &selection, &expression, &retrieved_id);
    check(retrieved && retrieved_id == value_id,
        "selected expression values can be bound and retrieved");
    arena_destroy(&arena);
}

static void test_duplicate_expression_binding_rejected() {
    Arena arena{};
    MachineModule module{};
    InstructionSelectionContext selection{};
    MachineFunction* function = nullptr;
    Expr expression{};
    std::uint32_t value_id = 0U;
    const bool initialized = initialize(&arena, &module, &selection);
    const bool begun = initialized
        && instruction_selection_begin_function(&selection, "duplicate",
            MachineType::I32, nullptr, 0U, &function);
    const bool created = begun && instruction_selection_create_register(
        &selection, MachineType::I32, &value_id);
    const bool bound = created && instruction_selection_bind_value(
        &selection, &expression, value_id);
    const bool rejected = bound && !instruction_selection_bind_value(
        &selection, &expression, value_id);
    check(rejected && instruction_selection_error(&selection)->kind
        == InstructionSelectionErrorKind::DuplicateValue,
        "an AST expression cannot be bound to multiple selected values");
    arena_destroy(&arena);
}

static void test_unknown_virtual_register_binding_rejected() {
    Arena arena{};
    MachineModule module{};
    InstructionSelectionContext selection{};
    MachineFunction* function = nullptr;
    Expr expression{};
    const bool initialized = initialize(&arena, &module, &selection);
    const bool begun = initialized
        && instruction_selection_begin_function(&selection, "unknown",
            MachineType::I32, nullptr, 0U, &function);
    const bool rejected = begun && !instruction_selection_bind_value(
        &selection, &expression, 123U);
    check(rejected && instruction_selection_error(&selection)->kind
        == InstructionSelectionErrorKind::InvalidValue,
        "expression binding rejects unknown virtual registers");
    arena_destroy(&arena);
}

static void test_function_end_resets_selection_state() {
    Arena arena{};
    MachineModule module{};
    InstructionSelectionContext selection{};
    MachineFunction* function = nullptr;
    Expr expression{};
    std::uint32_t value_id = 0U;
    const bool initialized = initialize(&arena, &module, &selection);
    const bool begun = initialized
        && instruction_selection_begin_function(&selection, "end",
            MachineType::I32, nullptr, 0U, &function);
    const bool created = begun && instruction_selection_create_register(
        &selection, MachineType::I32, &value_id);
    const bool bound = created && instruction_selection_bind_value(
        &selection, &expression, value_id);
    const bool ended = bound && instruction_selection_end_function(&selection);
    std::uint32_t retrieved_id = 0U;
    check(ended && selection.current_function == nullptr
        && selection.current_block == nullptr
        && !instruction_selection_get_value(&selection, &expression, &retrieved_id),
        "ending a function clears active insertion and expression-value state");
    arena_destroy(&arena);
}

int main() {
    test_context_initialization();
    test_arena_mismatch_rejected();
    test_begin_function_and_entry_block();
    test_parameter_emits_arg();
    test_parameter_signature_is_enforced();
    test_register_creation_and_instruction_emission();
    test_block_creation_and_insertion_point();
    test_foreign_block_rejected();
    test_terminator_and_successor();
    test_unknown_successor_rejected();
    test_stack_object_creation();
    test_expression_value_binding();
    test_duplicate_expression_binding_rejected();
    test_unknown_virtual_register_binding_rejected();
    test_function_end_resets_selection_state();
    std::printf("\n%d/%d tests passed\n", tests_run - failures, tests_run);
    return failures == 0 ? 0 : 1;
}
