#include "register_allocation.hpp"

#include "arena.hpp"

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

static bool initialize(Arena* arena, MachineModule* module) {
    return arena_init(arena) && machine_module_init(module, arena);
}

static bool make_function(
    Arena* arena,
    MachineModule* module,
    MachineFunction** function,
    std::uint32_t* first_id,
    std::uint32_t* second_id
) {
    if (!initialize(arena, module)
        || !machine_module_add_function(module, "work", MachineType::I32,
            nullptr, 0U, function)
        || !machine_function_create_virtual_register(module, *function,
            MachineType::I32, first_id)
        || !machine_function_create_virtual_register(module, *function,
            MachineType::Ptr, second_id)) {
        return false;
    }
    MachineBasicBlock* entry = nullptr;
    if (!machine_function_create_block(module, *function, "entry", &entry)) {
        return false;
    }
    const MachineOperand move_operands[] = {
        machine_operand_vreg(*first_id), machine_operand_immediate(1)
    };
    const MachineInstruction move = machine_instruction(
        MachineOpcode::MOV, move_operands, 2U);
    const MachineOperand return_operands[] = {
        machine_operand_vreg(*first_id)
    };
    const MachineInstruction ret = machine_terminator(
        MachineOpcode::RETURN, return_operands, 1U);
    return machine_block_append_instruction(module, entry, &move)
        && machine_block_set_terminator(module, entry, &ret);
}

static void test_context_initializes_value_records() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    std::uint32_t first_id = 0U;
    std::uint32_t second_id = 0U;
    RAFunctionContext context{};
    const bool ok = make_function(&arena, &module, &function,
            &first_id, &second_id)
        && ra_context_init(&context, &arena, &module, function);
    const RAValue* first = ra_context_find_value_const(&context, first_id);
    const RAValue* second = ra_context_find_value_const(&context, second_id);
    check(ok && context.initialized && context.value_count == 2U
        && first != nullptr && first->type == MachineType::I32
        && first->width == 32U
        && first->location_kind == RAValueLocationKind::Unassigned
        && second != nullptr && second->type == MachineType::Ptr
        && second->width == 64U,
        "allocation context creates typed records for every virtual register");
    arena_destroy(&arena);
}

static void test_lookup_by_virtual_register_id() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    std::uint32_t first_id = 0U;
    std::uint32_t second_id = 0U;
    RAFunctionContext context{};
    const bool ok = make_function(&arena, &module, &function,
            &first_id, &second_id)
        && ra_context_init(&context, &arena, &module, function);
    RAValue* value = ra_context_find_value(&context, second_id);
    check(ok && value != nullptr && value->virtual_register_id == second_id
        && value->type == MachineType::Ptr,
        "allocation records are found by virtual-register identifier");
    arena_destroy(&arena);
}

static void test_unknown_virtual_register_is_reported() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    std::uint32_t first_id = 0U;
    std::uint32_t second_id = 0U;
    RAFunctionContext context{};
    const bool ok = make_function(&arena, &module, &function,
            &first_id, &second_id)
        && ra_context_init(&context, &arena, &module, function);
    const RAValue* value = ra_context_find_value_const(&context, 99U);
    check(ok && value == nullptr,
        "const lookup returns null for an unknown virtual register");
    (void)ra_context_find_value(&context, 99U);
    const RAError* error = ra_context_error(&context);
    check(error != nullptr && error->kind == RAErrorKind::UnknownVirtualRegister,
        "mutable lookup records an unknown virtual-register error");
    arena_destroy(&arena);
}

static void test_function_must_belong_to_module() {
    Arena arena;
    MachineModule module{};
    MachineFunction* function = nullptr;
    std::uint32_t first_id = 0U;
    std::uint32_t second_id = 0U;
    RAFunctionContext context{};
    const bool created = make_function(&arena, &module, &function,
        &first_id, &second_id);
    MachineFunction outside{};
    const bool initialized = created
        && !ra_context_init(&context, &arena, &module, &outside);
    const RAError* error = ra_context_error(&context);
    check(initialized && error != nullptr
        && error->kind == RAErrorKind::FunctionNotInModule,
        "allocation context rejects a function outside the module");
    arena_destroy(&arena);
}

static void test_function_declaration_is_rejected() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    RAFunctionContext context{};
    const bool created = initialize(&arena, &module)
        && machine_module_add_function(&module, "external", MachineType::I32,
            nullptr, 0U, &function);
    if (created) {
        function->is_declaration = true;
    }
    const bool rejected = created
        && !ra_context_init(&context, &arena, &module, function);
    const RAError* error = ra_context_error(&context);
    check(rejected && error != nullptr
        && error->kind == RAErrorKind::FunctionDeclaration,
        "allocation context rejects function declarations");
    arena_destroy(&arena);
}

static void test_empty_function_register_set() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    RAFunctionContext context{};
    const bool created = initialize(&arena, &module)
        && machine_module_add_function(&module, "empty", MachineType::Void,
            nullptr, 0U, &function);
    MachineBasicBlock* entry = nullptr;
    const bool completed = created
        && machine_function_create_block(&module, function, "entry", &entry);
    const MachineInstruction ret = machine_terminator(
        MachineOpcode::RETURN, nullptr, 0U);
    const bool terminated = completed
        && machine_block_set_terminator(&module, entry, &ret);
    const bool initialized = terminated
        && ra_context_init(&context, &arena, &module, function);
    check(initialized && context.initialized && context.value_count == 0U
        && context.values == nullptr,
        "allocation context supports functions without virtual registers");
    arena_destroy(&arena);
}


static void test_linear_liveness_and_instruction_sets() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    std::uint32_t value_id = 0U;
    const bool created = initialize(&arena, &module)
        && machine_module_add_function(&module, "linear", MachineType::I32,
            nullptr, 0U, &function)
        && machine_function_create_virtual_register(&module, function,
            MachineType::I32, &value_id);
    MachineBasicBlock* entry = nullptr;
    bool built = created && machine_function_create_block(
        &module, function, "entry", &entry);
    const MachineOperand move_operands[] = {
        machine_operand_vreg(value_id), machine_operand_immediate(5)
    };
    const MachineInstruction move = machine_instruction(
        MachineOpcode::MOV, move_operands, 2U);
    const MachineOperand return_operands[] = { machine_operand_vreg(value_id) };
    const MachineInstruction ret = machine_terminator(
        MachineOpcode::RETURN, return_operands, 1U);
    built = built && machine_block_append_instruction(&module, entry, &move)
        && machine_block_set_terminator(&module, entry, &ret);
    RAFunctionContext context{};
    const bool analyzed = built && ra_context_init(
        &context, &arena, &module, function) && ra_liveness_compute(&context);
    const RABlockLiveness* block = ra_liveness_find_block(
        &context, entry == nullptr ? 0U : entry->id);
    const RAInstructionLiveness* move_live = ra_liveness_find_instruction(
        &context, entry == nullptr ? 0U : entry->id, 0U, false);
    const RAInstructionLiveness* return_live = ra_liveness_find_instruction(
        &context, entry == nullptr ? 0U : entry->id, 1U, true);
    check(analyzed && block != nullptr
        && !ra_liveness_contains(&context, &block->live_in, value_id)
        && !ra_liveness_contains(&context, &block->live_out, value_id)
        && move_live != nullptr
        && !ra_liveness_contains(&context, &move_live->live_before, value_id)
        && ra_liveness_contains(&context, &move_live->live_after, value_id)
        && return_live != nullptr
        && ra_liveness_contains(&context, &return_live->live_before, value_id)
        && !ra_liveness_contains(&context, &return_live->live_after, value_id),
        "linear liveness computes block and per-instruction live sets");
    arena_destroy(&arena);
}


static void test_liveness_flows_across_successors() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    std::uint32_t value_id = 0U;
    std::uint32_t condition_id = 0U;
    bool built = initialize(&arena, &module)
        && machine_module_add_function(&module, "diamond", MachineType::I32,
            nullptr, 0U, &function)
        && machine_function_create_virtual_register(&module, function,
            MachineType::I32, &value_id)
        && machine_function_create_virtual_register(&module, function,
            MachineType::Bool, &condition_id);
    MachineBasicBlock* entry = nullptr;
    MachineBasicBlock* left = nullptr;
    MachineBasicBlock* right = nullptr;
    MachineBasicBlock* merge = nullptr;
    built = built && machine_function_create_block(&module, function, "entry", &entry)
        && machine_function_create_block(&module, function, "left", &left)
        && machine_function_create_block(&module, function, "right", &right)
        && machine_function_create_block(&module, function, "merge", &merge);
    const MachineOperand value_move_ops[] = {
        machine_operand_vreg(value_id), machine_operand_immediate(9)
    };
    const MachineInstruction value_move = machine_instruction(
        MachineOpcode::MOV, value_move_ops, 2U);
    const MachineOperand condition_move_ops[] = {
        machine_operand_vreg(condition_id), machine_operand_immediate(1)
    };
    const MachineInstruction condition_move = machine_instruction(
        MachineOpcode::MOV, condition_move_ops, 2U);
    const MachineOperand branch_ops[] = {
        machine_operand_vreg(condition_id), machine_operand_block(left->id)
    };
    const MachineInstruction branch = machine_terminator(
        MachineOpcode::CBNZ, branch_ops, 2U);
    const MachineOperand b_ops[] = { machine_operand_block(merge->id) };
    const MachineInstruction b = machine_terminator(MachineOpcode::B, b_ops, 1U);
    const MachineOperand return_ops[] = { machine_operand_vreg(value_id) };
    const MachineInstruction ret = machine_terminator(
        MachineOpcode::RETURN, return_ops, 1U);
    built = built && machine_block_append_instruction(&module, entry, &value_move)
        && machine_block_append_instruction(&module, entry, &condition_move)
        && machine_block_set_terminator(&module, entry, &branch)
        && machine_block_add_successor(&module, entry, left->id)
        && machine_block_add_successor(&module, entry, right->id)
        && machine_block_set_terminator(&module, left, &b)
        && machine_block_add_successor(&module, left, merge->id)
        && machine_block_set_terminator(&module, right, &b)
        && machine_block_add_successor(&module, right, merge->id)
        && machine_block_set_terminator(&module, merge, &ret);
    RAFunctionContext context{};
    const bool analyzed = built && ra_context_init(
        &context, &arena, &module, function) && ra_liveness_compute(&context);
    const bool live_left = analyzed && ra_liveness_contains(&context,
        &ra_liveness_find_block(&context, left->id)->live_in, value_id);
    const bool live_right = analyzed && ra_liveness_contains(&context,
        &ra_liveness_find_block(&context, right->id)->live_in, value_id);
    const bool live_entry_out = analyzed && ra_liveness_contains(&context,
        &ra_liveness_find_block(&context, entry->id)->live_out, value_id);
    check(analyzed && live_left && live_right && live_entry_out,
        "liveness propagates values across both CFG successor paths");
    arena_destroy(&arena);
}

static void test_liveness_fixed_point_handles_loop_backedge() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    std::uint32_t value_id = 0U;
    std::uint32_t condition_id = 0U;
    bool built = initialize(&arena, &module)
        && machine_module_add_function(&module, "loop", MachineType::I32,
            nullptr, 0U, &function)
        && machine_function_create_virtual_register(&module, function,
            MachineType::I32, &value_id)
        && machine_function_create_virtual_register(&module, function,
            MachineType::Bool, &condition_id);
    MachineBasicBlock* entry = nullptr;
    MachineBasicBlock* header = nullptr;
    MachineBasicBlock* body = nullptr;
    MachineBasicBlock* exit = nullptr;
    built = built && machine_function_create_block(&module, function, "entry", &entry)
        && machine_function_create_block(&module, function, "header", &header)
        && machine_function_create_block(&module, function, "body", &body)
        && machine_function_create_block(&module, function, "exit", &exit);
    const MachineOperand init_ops[] = {
        machine_operand_vreg(value_id), machine_operand_immediate(3)
    };
    const MachineInstruction init = machine_instruction(MachineOpcode::MOV, init_ops, 2U);
    const MachineOperand cond_ops[] = {
        machine_operand_vreg(condition_id), machine_operand_immediate(1)
    };
    const MachineInstruction cond = machine_instruction(MachineOpcode::MOV, cond_ops, 2U);
    const MachineOperand entry_branch_ops[] = { machine_operand_block(header->id) };
    const MachineInstruction entry_branch = machine_terminator(
        MachineOpcode::B, entry_branch_ops, 1U);
    const MachineOperand header_branch_ops[] = {
        machine_operand_vreg(condition_id), machine_operand_block(body->id)
    };
    const MachineInstruction header_branch = machine_terminator(
        MachineOpcode::CBNZ, header_branch_ops, 2U);
    const MachineOperand body_use_ops[] = {
        machine_operand_vreg(condition_id), machine_operand_vreg(value_id)
    };
    const MachineInstruction body_use = machine_instruction(
        MachineOpcode::CMP, body_use_ops, 2U);
    const MachineOperand back_ops[] = { machine_operand_block(header->id) };
    const MachineInstruction back = machine_terminator(MachineOpcode::B, back_ops, 1U);
    const MachineOperand ret_ops[] = { machine_operand_vreg(value_id) };
    const MachineInstruction ret = machine_terminator(MachineOpcode::RETURN, ret_ops, 1U);
    built = built && machine_block_append_instruction(&module, entry, &init)
        && machine_block_set_terminator(&module, entry, &entry_branch)
        && machine_block_add_successor(&module, entry, header->id)
        && machine_block_append_instruction(&module, header, &cond)
        && machine_block_set_terminator(&module, header, &header_branch)
        && machine_block_add_successor(&module, header, body->id)
        && machine_block_add_successor(&module, header, exit->id)
        && machine_block_append_instruction(&module, body, &body_use)
        && machine_block_set_terminator(&module, body, &back)
        && machine_block_add_successor(&module, body, header->id)
        && machine_block_set_terminator(&module, exit, &ret);
    RAFunctionContext context{};
    const bool analyzed = built && ra_context_init(
        &context, &arena, &module, function) && ra_liveness_compute(&context);
    const RABlockLiveness* header_live = ra_liveness_find_block(
        &context, header == nullptr ? 0U : header->id);
    check(analyzed && header_live != nullptr
        && ra_liveness_contains(&context, &header_live->live_in, value_id)
        && ra_liveness_contains(&context, &header_live->live_out, value_id),
        "liveness fixed point propagates values through loop backedges");
    arena_destroy(&arena);
}

static void test_liveness_handles_zero_registers() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    bool built = initialize(&arena, &module)
        && machine_module_add_function(&module, "void_main", MachineType::Void,
            nullptr, 0U, &function);
    MachineBasicBlock* entry = nullptr;
    built = built && machine_function_create_block(&module, function, "entry", &entry);
    const MachineInstruction ret = machine_terminator(
        MachineOpcode::RETURN, nullptr, 0U);
    built = built && machine_block_set_terminator(&module, entry, &ret);
    RAFunctionContext context{};
    const bool analyzed = built && ra_context_init(
        &context, &arena, &module, function) && ra_liveness_compute(&context);
    check(analyzed && context.liveness_computed
        && context.bitset_word_count == 0U,
        "liveness analysis supports functions without virtual registers");
    arena_destroy(&arena);
}



static void test_interference_graph_connects_simultaneously_live_values() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    std::uint32_t left_id = 0U;
    std::uint32_t right_id = 0U;
    std::uint32_t result_id = 0U;
    bool built = initialize(&arena, &module)
        && machine_module_add_function(&module, "interference", MachineType::I32,
            nullptr, 0U, &function)
        && machine_function_create_virtual_register(&module, function,
            MachineType::I32, &left_id)
        && machine_function_create_virtual_register(&module, function,
            MachineType::I32, &right_id)
        && machine_function_create_virtual_register(&module, function,
            MachineType::I32, &result_id);
    MachineBasicBlock* entry = nullptr;
    built = built && machine_function_create_block(&module, function, "entry", &entry);
    const MachineOperand left_ops[] = {
        machine_operand_vreg(left_id), machine_operand_immediate(10)
    };
    const MachineOperand right_ops[] = {
        machine_operand_vreg(right_id), machine_operand_immediate(20)
    };
    const MachineOperand add_ops[] = {
        machine_operand_vreg(result_id), machine_operand_vreg(left_id),
        machine_operand_vreg(right_id)
    };
    const MachineInstruction left = machine_instruction(MachineOpcode::MOV, left_ops, 2U);
    const MachineInstruction right = machine_instruction(MachineOpcode::MOV, right_ops, 2U);
    const MachineInstruction add = machine_instruction(MachineOpcode::ADD, add_ops, 3U);
    const MachineOperand ret_ops[] = { machine_operand_vreg(result_id) };
    const MachineInstruction ret = machine_terminator(MachineOpcode::RETURN, ret_ops, 1U);
    built = built && machine_block_append_instruction(&module, entry, &left)
        && machine_block_append_instruction(&module, entry, &right)
        && machine_block_append_instruction(&module, entry, &add)
        && machine_block_set_terminator(&module, entry, &ret);
    RAFunctionContext context{};
    const bool analyzed = built && ra_context_init(&context, &arena, &module, function)
        && ra_liveness_compute(&context) && ra_interference_build(&context);
    check(analyzed && ra_interference_has_edge(&context, left_id, right_id)
        && ra_interference_has_edge(&context, right_id, left_id)
        && !ra_interference_has_edge(&context, left_id, result_id),
        "interference graph connects overlapping operands symmetrically");
    arena_destroy(&arena);
}

static void test_interference_graph_keeps_nonoverlapping_values_disconnected() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    std::uint32_t first_id = 0U;
    std::uint32_t second_id = 0U;
    bool built = initialize(&arena, &module)
        && machine_module_add_function(&module, "nonoverlap", MachineType::I32,
            nullptr, 0U, &function)
        && machine_function_create_virtual_register(&module, function,
            MachineType::I32, &first_id)
        && machine_function_create_virtual_register(&module, function,
            MachineType::I32, &second_id);
    MachineBasicBlock* entry = nullptr;
    built = built && machine_function_create_block(&module, function, "entry", &entry);
    const MachineOperand first_ops[] = {
        machine_operand_vreg(first_id), machine_operand_immediate(1)
    };
    const MachineOperand copy_ops[] = {
        machine_operand_vreg(second_id), machine_operand_vreg(first_id)
    };
    const MachineInstruction first = machine_instruction(MachineOpcode::MOV, first_ops, 2U);
    const MachineInstruction copy = machine_instruction(MachineOpcode::MOV, copy_ops, 2U);
    const MachineOperand ret_ops[] = { machine_operand_vreg(second_id) };
    const MachineInstruction ret = machine_terminator(MachineOpcode::RETURN, ret_ops, 1U);
    built = built && machine_block_append_instruction(&module, entry, &first)
        && machine_block_append_instruction(&module, entry, &copy)
        && machine_block_set_terminator(&module, entry, &ret);
    RAFunctionContext context{};
    const bool analyzed = built && ra_context_init(&context, &arena, &module, function)
        && ra_liveness_compute(&context) && ra_interference_build(&context);
    check(analyzed && !ra_interference_has_edge(&context, first_id, second_id)
        && ra_interference_degree(&context, first_id) == 0U,
        "non-overlapping virtual registers do not interfere");
    arena_destroy(&arena);
}

static void test_interference_requires_liveness() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    std::uint32_t first_id = 0U;
    std::uint32_t second_id = 0U;
    RAFunctionContext context{};
    const bool created = make_function(&arena, &module, &function,
        &first_id, &second_id) && ra_context_init(&context, &arena, &module, function);
    const bool rejected = created && !ra_interference_build(&context);
    const RAError* error = ra_context_error(&context);
    check(rejected && error != nullptr
        && error->kind == RAErrorKind::LivenessNotComputed
        && !context.interference_computed,
        "interference construction requires completed liveness analysis");
    arena_destroy(&arena);
}

static void test_interference_supports_empty_functions() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    bool built = initialize(&arena, &module)
        && machine_module_add_function(&module, "empty_graph", MachineType::Void,
            nullptr, 0U, &function);
    MachineBasicBlock* entry = nullptr;
    built = built && machine_function_create_block(&module, function, "entry", &entry);
    const MachineInstruction ret = machine_terminator(MachineOpcode::RETURN, nullptr, 0U);
    built = built && machine_block_set_terminator(&module, entry, &ret);
    RAFunctionContext context{};
    const bool analyzed = built && ra_context_init(&context, &arena, &module, function)
        && ra_liveness_compute(&context) && ra_interference_build(&context);
    check(analyzed && context.interference_computed
        && context.interference == nullptr,
        "interference graph supports functions without virtual registers");
    arena_destroy(&arena);
}

static void test_aarch64_register_classes_and_reserved_registers() {
    RARegisterInfo info{};
    const bool x0 = ra_register_info(MachinePhysicalRegister::X0, &info)
        && info.allocatable && info.caller_saved && !info.callee_saved;
    const bool x19 = ra_register_info(MachinePhysicalRegister::W19, &info)
        && info.allocatable && !info.caller_saved && info.callee_saved
        && info.x_view == MachinePhysicalRegister::X19;
    const bool reserved = ra_register_info(MachinePhysicalRegister::X18, &info)
        && info.reserved && !info.allocatable;
    const bool frame_link = ra_register_info(MachinePhysicalRegister::X29, &info)
        && info.reserved && info.callee_saved;
    const bool link = ra_register_info(MachinePhysicalRegister::X30, &info)
        && info.reserved && info.caller_saved;
    check(x0 && x19 && reserved && frame_link && link
        && !ra_register_is_allocatable(MachinePhysicalRegister::SP)
        && !ra_register_is_allocatable(MachinePhysicalRegister::XZR),
        "AArch64 register classes and reserved registers follow the target ABI model");
}

static void test_register_views_follow_machine_type_width() {
    MachinePhysicalRegister view = MachinePhysicalRegister::X0;
    const bool narrow = ra_register_view_for_type(
        MachinePhysicalRegister::X9, MachineType::I32, &view)
        && view == MachinePhysicalRegister::W9;
    const bool wide = ra_register_view_for_type(
        MachinePhysicalRegister::W9, MachineType::Ptr, &view)
        && view == MachinePhysicalRegister::X9;
    check(narrow && wide,
        "register view selection respects W/X architectural aliases and value width");
}

static void test_constraints_require_liveness() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    std::uint32_t first_id = 0U;
    std::uint32_t second_id = 0U;
    RAFunctionContext context{};
    const bool created = make_function(&arena, &module, &function,
        &first_id, &second_id) && ra_context_init(&context, &arena, &module, function);
    const bool rejected = created && !ra_register_constraints_compute(&context);
    const RAError* error = ra_context_error(&context);
    check(rejected && error != nullptr
        && error->kind == RAErrorKind::LivenessNotComputed,
        "register constraints require completed liveness analysis");
    arena_destroy(&arena);
}

static void test_values_without_calls_can_use_all_allocatable_registers() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    std::uint32_t value_id = 0U;
    bool built = initialize(&arena, &module)
        && machine_module_add_function(&module, "no_call", MachineType::I32,
            nullptr, 0U, &function)
        && machine_function_create_virtual_register(&module, function,
            MachineType::I32, &value_id);
    MachineBasicBlock* entry = nullptr;
    built = built && machine_function_create_block(&module, function, "entry", &entry);
    const MachineOperand mov_ops[] = {
        machine_operand_vreg(value_id), machine_operand_immediate(7)
    };
    const MachineInstruction mov = machine_instruction(MachineOpcode::MOV, mov_ops, 2U);
    const MachineOperand ret_ops[] = { machine_operand_vreg(value_id) };
    const MachineInstruction ret = machine_terminator(MachineOpcode::RETURN, ret_ops, 1U);
    built = built && machine_block_append_instruction(&module, entry, &mov)
        && machine_block_set_terminator(&module, entry, &ret);
    RAFunctionContext context{};
    const bool computed = built && ra_context_init(&context, &arena, &module, function)
        && ra_liveness_compute(&context)
        && ra_register_constraints_compute(&context);
    const std::uint64_t expected =
        ((std::uint64_t{1U} << 18U) - 1U) | (((std::uint64_t{1U} << 10U) - 1U) << 19U);
    check(computed && !ra_value_live_across_call(&context, value_id)
        && ra_value_allowed_register_mask(&context, value_id) == expected,
        "values not live across calls may use all allocatable GPRs");
    arena_destroy(&arena);
}

static void test_values_live_across_calls_use_callee_saved_registers() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    std::uint32_t value_id = 0U;
    bool built = initialize(&arena, &module)
        && machine_module_add_function(&module, "cross_call", MachineType::I32,
            nullptr, 0U, &function)
        && machine_function_create_virtual_register(&module, function,
            MachineType::I32, &value_id);
    MachineBasicBlock* entry = nullptr;
    built = built && machine_function_create_block(&module, function, "entry", &entry);
    const MachineOperand mov_ops[] = {
        machine_operand_vreg(value_id), machine_operand_immediate(7)
    };
    const MachineInstruction mov = machine_instruction(MachineOpcode::MOV, mov_ops, 2U);
    MachineCallInfo* call_info = nullptr;
    built = built && machine_call_info_init(&module, MachineType::Void,
        nullptr, 0U, false, &call_info);
    const MachineOperand call_ops[] = { machine_operand_symbol("callee") };
    MachineInstruction call = machine_instruction(MachineOpcode::BL, call_ops, 1U);
    call.call_info = call_info;
    const MachineOperand ret_ops[] = { machine_operand_vreg(value_id) };
    const MachineInstruction ret = machine_terminator(MachineOpcode::RETURN, ret_ops, 1U);
    built = built && machine_block_append_instruction(&module, entry, &mov)
        && machine_block_append_instruction(&module, entry, &call)
        && machine_block_set_terminator(&module, entry, &ret);
    RAFunctionContext context{};
    const bool computed = built && ra_context_init(&context, &arena, &module, function)
        && ra_liveness_compute(&context)
        && ra_register_constraints_compute(&context);
    const std::uint64_t expected_callee_saved =
        ((std::uint64_t{1U} << 10U) - 1U) << 19U;
    check(computed && ra_value_live_across_call(&context, value_id)
        && ra_value_allowed_register_mask(&context, value_id) == expected_callee_saved,
        "values live across calls are restricted to non-clobbered callee-saved GPRs");
    arena_destroy(&arena);
}


static void test_graph_coloring_assigns_width_correct_register_views() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    std::uint32_t first_id = 0U;
    std::uint32_t second_id = 0U;
    RAFunctionContext context{};
    const bool prepared = make_function(&arena, &module, &function,
            &first_id, &second_id)
        && ra_context_init(&context, &arena, &module, function)
        && ra_liveness_compute(&context)
        && ra_interference_build(&context)
        && ra_register_constraints_compute(&context)
        && ra_register_assignment_compute(&context);
    const RAValue* first = ra_context_find_value_const(&context, first_id);
    const RAValue* second = ra_context_find_value_const(&context, second_id);
    check(prepared && context.register_assignment_computed
        && first != nullptr
        && first->location_kind == RAValueLocationKind::PhysicalRegister
        && first->physical_register >= MachinePhysicalRegister::W0
        && first->physical_register <= MachinePhysicalRegister::W30
        && second != nullptr
        && second->location_kind == RAValueLocationKind::PhysicalRegister
        && second->physical_register >= MachinePhysicalRegister::X0
        && second->physical_register <= MachinePhysicalRegister::X30,
        "graph coloring assigns physical registers using each value's W/X width");
    arena_destroy(&arena);
}

static void test_graph_coloring_requires_all_prior_analyses() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    std::uint32_t first_id = 0U;
    std::uint32_t second_id = 0U;
    RAFunctionContext context{};
    const bool created = make_function(&arena, &module, &function,
        &first_id, &second_id) && ra_context_init(&context, &arena, &module, function);
    const bool rejected = created && !ra_register_assignment_compute(&context);
    const RAError* error = ra_context_error(&context);
    check(rejected && error != nullptr
        && error->kind == RAErrorKind::LivenessNotComputed
        && !context.register_assignment_computed,
        "graph coloring requires liveness, interference, and register constraints");
    arena_destroy(&arena);
}

static void test_spill_slots_are_allocated_with_type_size_and_alignment() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    std::uint32_t first_id = 0U;
    std::uint32_t second_id = 0U;
    RAFunctionContext context{};
    bool prepared = make_function(&arena, &module, &function,
            &first_id, &second_id)
        && ra_context_init(&context, &arena, &module, function)
        && ra_liveness_compute(&context)
        && ra_interference_build(&context)
        && ra_register_constraints_compute(&context)
        && ra_register_assignment_compute(&context);
    RAValue* first = ra_context_find_value(&context, first_id);
    RAValue* second = ra_context_find_value(&context, second_id);
    prepared = prepared && first != nullptr && second != nullptr;
    if (prepared) {
        first->spill_required = true;
        first->location_kind = RAValueLocationKind::Unassigned;
        second->spill_required = true;
        second->location_kind = RAValueLocationKind::Unassigned;
        context.spill_count = 2U;
    }
    const bool allocated = prepared && ra_spill_slots_allocate(&context);
    const bool first_found = allocated
        && first->location_kind == RAValueLocationKind::SpillSlot
        && first->spill_slot.id < function->next_frame_index;
    const bool second_found = allocated
        && second->location_kind == RAValueLocationKind::SpillSlot
        && second->spill_slot.id < function->next_frame_index;
    bool first_layout = false;
    bool second_layout = false;
    for (std::size_t i = 0U; i < function->stack_object_count; ++i) {
        const MachineStackObject& object = function->stack_objects[i];
        if (first_found && object.frame_index.id == first->spill_slot.id) {
            first_layout = object.kind == MachineStackObjectKind::Spill
                && object.size == 4U && object.alignment == 4U;
        }
        if (second_found && object.frame_index.id == second->spill_slot.id) {
            second_layout = object.kind == MachineStackObjectKind::Spill
                && object.size == 8U && object.alignment == 8U;
        }
    }
    check(allocated && context.spill_slots_computed
        && function->stack_object_count == 2U
        && first_layout && second_layout,
        "spill slots use each value's byte size and natural alignment");
    arena_destroy(&arena);
}

static void test_spill_slot_allocation_requires_register_assignment() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    std::uint32_t first_id = 0U;
    std::uint32_t second_id = 0U;
    RAFunctionContext context{};
    const bool created = make_function(&arena, &module, &function,
            &first_id, &second_id)
        && ra_context_init(&context, &arena, &module, function);
    const bool rejected = created && !ra_spill_slots_allocate(&context);
    const RAError* error = ra_context_error(&context);
    check(rejected && error != nullptr
        && error->kind == RAErrorKind::RegisterAssignmentNotComputed
        && !context.spill_slots_computed,
        "spill-slot allocation requires completed register assignment");
    arena_destroy(&arena);
}

static void test_spill_slot_allocation_is_idempotent_without_spills() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    std::uint32_t first_id = 0U;
    std::uint32_t second_id = 0U;
    RAFunctionContext context{};
    const bool prepared = make_function(&arena, &module, &function,
            &first_id, &second_id)
        && ra_context_init(&context, &arena, &module, function)
        && ra_liveness_compute(&context)
        && ra_interference_build(&context)
        && ra_register_constraints_compute(&context)
        && ra_register_assignment_compute(&context);
    const bool first = prepared && ra_spill_slots_allocate(&context);
    const std::size_t count_after_first = function->stack_object_count;
    const bool second = first && ra_spill_slots_allocate(&context);
    check(second && context.spill_slots_computed
        && count_after_first == 0U && function->stack_object_count == 0U,
        "spill-slot allocation is idempotent when no values spill");
    arena_destroy(&arena);
}


static void test_spill_code_rewrite_inserts_reload_and_store() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    std::uint32_t first_id = 0U;
    std::uint32_t second_id = 0U;
    RAFunctionContext context{};
    bool prepared = make_function(&arena, &module, &function,
            &first_id, &second_id);
    if (prepared) {
        function->virtual_register_count = 1U;
    }
    prepared = prepared && ra_context_init(&context, &arena, &module, function)
        && ra_liveness_compute(&context)
        && ra_interference_build(&context)
        && ra_register_constraints_compute(&context)
        && ra_register_assignment_compute(&context);
    RAValue* spilled = ra_context_find_value(&context, first_id);
    prepared = prepared && spilled != nullptr;
    if (prepared) {
        spilled->spill_required = true;
        spilled->location_kind = RAValueLocationKind::Unassigned;
        context.spill_count = 1U;
    }
    const bool slots = prepared && ra_spill_slots_allocate(&context);
    const bool rewritten = slots && ra_spill_code_rewrite(&context);
    MachineBasicBlock* block = function->basic_blocks[0];
    const bool shape = rewritten && block->instruction_count == 3U
        && block->instructions[0].opcode == MachineOpcode::MOV
        && block->instructions[1].opcode == MachineOpcode::STR
        && block->instructions[2].opcode == MachineOpcode::LDR
        && block->terminator != nullptr
        && block->terminator->opcode == MachineOpcode::RETURN;
    const std::uint32_t definition_id = shape
        ? block->instructions[0].operands[0].data.reg.virtual_register_id : 0U;
    const std::uint32_t reload_id = shape
        ? block->instructions[2].operands[0].data.reg.virtual_register_id : 0U;
    const bool rewritten_ids = shape && definition_id != first_id
        && definition_id == block->instructions[1].operands[0].data.reg.virtual_register_id
        && reload_id != first_id
        && reload_id == block->terminator->operands[0].data.reg.virtual_register_id;
    MachineIRError verify_error{};
    const bool verified = rewritten && machine_verify_module(&module, &verify_error);
    check(rewritten && context.spill_code_rewritten && shape
        && rewritten_ids && verified,
        "spill rewriting inserts a reload before uses and a store after definitions");
    arena_destroy(&arena);
}


static void test_spill_rewrite_handles_read_modify_write_instruction() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    std::uint32_t value_id = 0U;
    bool created = initialize(&arena, &module)
        && machine_module_add_function(&module, "update", MachineType::I32,
            nullptr, 0U, &function)
        && machine_function_create_virtual_register(&module, function,
            MachineType::I32, &value_id);
    MachineBasicBlock* block = nullptr;
    created = created && machine_function_create_block(&module, function,
        "entry", &block);
    const MachineOperand initial_operands[] = {
        machine_operand_vreg(value_id), machine_operand_immediate(7)
    };
    const MachineOperand update_operands[] = {
        machine_operand_vreg(value_id), machine_operand_immediate(1)
    };
    const MachineOperand return_operands[] = {machine_operand_vreg(value_id)};
    const MachineInstruction initial = machine_instruction(
        MachineOpcode::MOVZ, initial_operands, 2U);
    const MachineInstruction update = machine_instruction(
        MachineOpcode::MOVK, update_operands, 2U);
    const MachineInstruction ret = machine_terminator(
        MachineOpcode::RETURN, return_operands, 1U);
    created = created && machine_block_append_instruction(&module, block, &initial)
        && machine_block_append_instruction(&module, block, &update)
        && machine_block_set_terminator(&module, block, &ret);
    RAFunctionContext context{};
    bool prepared = created && ra_context_init(&context, &arena, &module, function)
        && ra_liveness_compute(&context)
        && ra_interference_build(&context)
        && ra_register_constraints_compute(&context)
        && ra_register_assignment_compute(&context);
    RAValue* value = prepared ? ra_context_find_value(&context, value_id) : nullptr;
    prepared = prepared && value != nullptr;
    if (prepared) {
        value->spill_required = true;
        value->location_kind = RAValueLocationKind::Unassigned;
        context.spill_count = 1U;
    }
    const bool slots = prepared && ra_spill_slots_allocate(&context);
    const bool rewritten = slots && ra_spill_code_rewrite(&context);
    const bool sequence = rewritten && block->instruction_count == 6U
        && block->instructions[0].opcode == MachineOpcode::MOVZ
        && block->instructions[1].opcode == MachineOpcode::STR
        && block->instructions[2].opcode == MachineOpcode::LDR
        && block->instructions[3].opcode == MachineOpcode::MOVK
        && block->instructions[4].opcode == MachineOpcode::STR
        && block->instructions[5].opcode == MachineOpcode::LDR;
    const std::uint32_t read_modify_write_id = sequence
        ? block->instructions[2].operands[0].data.reg.virtual_register_id : 0U;
    const bool same_temporary = sequence
        && read_modify_write_id
            == block->instructions[3].operands[0].data.reg.virtual_register_id
        && read_modify_write_id
            == block->instructions[4].operands[0].data.reg.virtual_register_id;
    MachineIRError verify_error{};
    const bool verified = rewritten && machine_verify_module(&module, &verify_error);
    check(rewritten && sequence && same_temporary && verified,
        "spill rewriting uses one temporary for read-modify-write instructions");
    arena_destroy(&arena);
}

static void test_spill_code_rewrite_requires_spill_slots() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    std::uint32_t first_id = 0U;
    std::uint32_t second_id = 0U;
    RAFunctionContext context{};
    const bool created = make_function(&arena, &module, &function,
            &first_id, &second_id)
        && ra_context_init(&context, &arena, &module, function);
    const bool rejected = created && !ra_spill_code_rewrite(&context);
    const RAError* error = ra_context_error(&context);
    check(rejected && error != nullptr
        && error->kind == RAErrorKind::SpillSlotsNotComputed,
        "spill-code rewriting requires allocated spill slots");
    arena_destroy(&arena);
}

static void test_spill_code_rewrite_rejects_second_rewrite() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    std::uint32_t first_id = 0U;
    std::uint32_t second_id = 0U;
    RAFunctionContext context{};
    bool prepared = make_function(&arena, &module, &function,
            &first_id, &second_id)
        && ra_context_init(&context, &arena, &module, function)
        && ra_liveness_compute(&context)
        && ra_interference_build(&context)
        && ra_register_constraints_compute(&context)
        && ra_register_assignment_compute(&context);
    const bool slots = prepared && ra_spill_slots_allocate(&context);
    const bool first = slots && ra_spill_code_rewrite(&context);
    const bool second = first && !ra_spill_code_rewrite(&context);
    const RAError* error = ra_context_error(&context);
    check(first && second && error != nullptr
        && error->kind == RAErrorKind::SpillCodeAlreadyRewritten,
        "spill-code rewriting rejects repeated mutation with the same context");
    arena_destroy(&arena);
}


static bool make_register_pressure_function(
    Arena* arena,
    MachineModule* module,
    MachineFunction** function
) {
    if (!initialize(arena, module)
        || !machine_module_add_function(module, "pressure", MachineType::I32,
            nullptr, 0U, function)) {
        return false;
    }
    constexpr std::size_t value_count = 29U;
    std::uint32_t ids[value_count]{};
    for (std::size_t i = 0U; i < value_count; ++i) {
        if (!machine_function_create_virtual_register(module, *function,
                MachineType::I32, &ids[i])) {
            return false;
        }
    }
    MachineBasicBlock* entry = nullptr;
    if (!machine_function_create_block(module, *function, "entry", &entry)) {
        return false;
    }
    for (std::size_t i = 0U; i < value_count; ++i) {
        const MachineOperand operands[] = {
            machine_operand_vreg(ids[i]),
            machine_operand_immediate(static_cast<std::int64_t>(i + 1U))
        };
        const MachineInstruction instruction = machine_instruction(
            MachineOpcode::MOV, operands, 2U);
        if (!machine_block_append_instruction(module, entry, &instruction)) {
            return false;
        }
    }
    std::uint32_t accumulator = 0U;
    if (!machine_function_create_virtual_register(module, *function,
            MachineType::I32, &accumulator)) {
        return false;
    }
    MachineOperand first_add_operands[] = {
        machine_operand_vreg(accumulator),
        machine_operand_vreg(ids[0]),
        machine_operand_vreg(ids[1])
    };
    MachineInstruction first_add = machine_instruction(
        MachineOpcode::ADD, first_add_operands, 3U);
    if (!machine_block_append_instruction(module, entry, &first_add)) {
        return false;
    }
    for (std::size_t i = 2U; i < value_count; ++i) {
        std::uint32_t next_accumulator = 0U;
        if (!machine_function_create_virtual_register(module, *function,
                MachineType::I32, &next_accumulator)) {
            return false;
        }
        const MachineOperand operands[] = {
            machine_operand_vreg(next_accumulator),
            machine_operand_vreg(accumulator),
            machine_operand_vreg(ids[i])
        };
        const MachineInstruction instruction = machine_instruction(
            MachineOpcode::ADD, operands, 3U);
        if (!machine_block_append_instruction(module, entry, &instruction)) {
            return false;
        }
        accumulator = next_accumulator;
    }
    const MachineOperand return_operands[] = {
        machine_operand_vreg(accumulator)
    };
    const MachineInstruction terminator = machine_terminator(
        MachineOpcode::RETURN, return_operands, 1U);
    return machine_block_set_terminator(module, entry, &terminator);
}

static void test_allocation_driver_converges_without_spills() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    RAFunctionAllocationResult result{};
    std::uint32_t first_id = 0U;
    std::uint32_t second_id = 0U;
    const bool created = make_function(&arena, &module, &function,
        &first_id, &second_id);
    const bool allocated = created && ra_allocate_function(
        &arena, &module, function, 4U, &result);
    check(allocated && result.converged && result.iteration_count == 1U
        && result.final_context.register_assignment_computed
        && result.final_context.spill_count == 0U,
        "allocation driver converges in one iteration when no values spill");
    arena_destroy(&arena);
}

static void test_allocation_driver_rewrites_spills_and_retries() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    RAFunctionAllocationResult result{};
    const bool created = make_register_pressure_function(
        &arena, &module, &function);
    const bool allocated = created && ra_allocate_function(
        &arena, &module, function, 4U, &result);
    MachineIRError verify_error{};
    const bool verified = allocated
        && machine_verify_module(&module, &verify_error);
    check(allocated && result.converged && result.iteration_count >= 2U
        && result.final_context.spill_count == 0U && verified,
        "allocation driver rewrites spills and retries until allocation converges");
    arena_destroy(&arena);
}

static void test_allocation_driver_reports_iteration_limit() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    RAFunctionAllocationResult result{};
    const bool created = make_register_pressure_function(
        &arena, &module, &function);
    const bool allocated = created && ra_allocate_function(
        &arena, &module, function, 1U, &result);
    check(!allocated && !result.converged && result.iteration_count == 1U
        && result.error.kind == RAErrorKind::ConvergenceLimitExceeded,
        "allocation driver reports the configured iteration limit");
    arena_destroy(&arena);
}


static void test_physical_register_application_rewrites_all_register_operands() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    RAFunctionAllocationResult result{};
    std::uint32_t first_id = 0U;
    std::uint32_t second_id = 0U;
    const bool created = make_function(&arena, &module, &function,
        &first_id, &second_id);
    const bool allocated = created && ra_allocate_function(
        &arena, &module, function, 4U, &result);
    const bool applied = allocated
        && ra_apply_physical_registers(&result.final_context);
    const MachineBasicBlock* entry = function == nullptr
        ? nullptr : function->basic_blocks[0];
    const bool operands_physical = applied && entry != nullptr
        && entry->instructions[0].operands[0].kind
            == MachineOperandKind::PhysicalRegister
        && entry->terminator->operands[0].kind
            == MachineOperandKind::PhysicalRegister
        && function->registers_allocated;
    MachineIRError verify_error{};
    const bool verified = operands_physical
        && machine_verify_module(&module, &verify_error);
    check(verified,
        "physical-register application rewrites operands and verifies allocated Machine IR");
    arena_destroy(&arena);
}

static void test_physical_register_application_rewrites_memory_registers() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    const MachineType parameter_types[] = { MachineType::Ptr };
    std::uint32_t pointer_id = 0U;
    std::uint32_t loaded_id = 0U;
    MachineFunctionParameter parameter{};
    bool built = initialize(&arena, &module)
        && machine_module_add_function(&module, "load_value", MachineType::I32,
            parameter_types, 1U, &function)
        && machine_function_add_parameter(&module, function, "address",
            MachineType::Ptr, &parameter)
        && machine_function_create_virtual_register(&module, function,
            MachineType::I32, &loaded_id);
    pointer_id = parameter.virtual_register_id;
    MachineBasicBlock* entry = nullptr;
    built = built && machine_function_create_block(
        &module, function, "entry", &entry);
    const MachineOperand arg_operands[] = {
        machine_operand_vreg(pointer_id), machine_operand_immediate(0)
    };
    const MachineInstruction arg = machine_instruction(
        MachineOpcode::ARG, arg_operands, 2U);
    const MachineOperand load_operands[] = {
        machine_operand_vreg(loaded_id),
        machine_operand_memory(machine_register_vreg(pointer_id),
            MachineMemoryOffsetKind::None, 0,
            machine_register_vreg(0U), MachineAddressingMode::Offset)
    };
    const MachineInstruction load = machine_instruction(
        MachineOpcode::LDR, load_operands, 2U);
    const MachineOperand return_operands[] = {
        machine_operand_vreg(loaded_id)
    };
    const MachineInstruction ret = machine_terminator(
        MachineOpcode::RETURN, return_operands, 1U);
    built = built && machine_block_append_instruction(&module, entry, &arg)
        && machine_block_append_instruction(&module, entry, &load)
        && machine_block_set_terminator(&module, entry, &ret);
    RAFunctionAllocationResult result{};
    const bool allocated = built && ra_allocate_function(
        &arena, &module, function, 4U, &result);
    const bool applied = allocated
        && ra_apply_physical_registers(&result.final_context);
    const MachineMemoryOperand* memory = applied
        ? &entry->instructions[1].operands[1].data.memory : nullptr;
    check(applied && memory != nullptr
        && !memory->base.is_virtual
        && memory->base.physical_register == result.final_context.values[0].physical_register,
        "physical-register application rewrites virtual registers nested in memory operands");
    arena_destroy(&arena);
}


static void test_physical_register_application_updates_call_metadata() {
    Arena arena{};
    MachineModule module{};
    const MachineType callee_parameters[] = { MachineType::I32 };
    MachineFunction* callee = nullptr;
    MachineFunction* caller = nullptr;
    bool built = initialize(&arena, &module)
        && machine_module_add_function(&module, "callee", MachineType::I32,
            callee_parameters, 1U, &callee);
    MachineFunctionParameter callee_parameter{};
    built = built && machine_function_add_parameter(&module, callee, "value",
        MachineType::I32, &callee_parameter);
    MachineBasicBlock* callee_entry = nullptr;
    built = built && machine_function_create_block(
        &module, callee, "callee_entry", &callee_entry);
    const MachineOperand callee_arg_operands[] = {
        machine_operand_vreg(callee_parameter.virtual_register_id),
        machine_operand_immediate(0)
    };
    const MachineInstruction callee_arg = machine_instruction(
        MachineOpcode::ARG, callee_arg_operands, 2U);
    const MachineOperand callee_return_operands[] = {
        machine_operand_vreg(callee_parameter.virtual_register_id)
    };
    const MachineInstruction callee_return = machine_terminator(
        MachineOpcode::RETURN, callee_return_operands, 1U);
    built = built && machine_block_append_instruction(
            &module, callee_entry, &callee_arg)
        && machine_block_set_terminator(&module, callee_entry, &callee_return)
        && machine_module_add_function(&module, "caller", MachineType::I32,
            nullptr, 0U, &caller);
    std::uint32_t argument_id = 0U;
    std::uint32_t result_id = 0U;
    built = built && machine_function_create_virtual_register(
            &module, caller, MachineType::I32, &argument_id)
        && machine_function_create_virtual_register(
            &module, caller, MachineType::I32, &result_id);
    MachineBasicBlock* caller_entry = nullptr;
    built = built && machine_function_create_block(
        &module, caller, "caller_entry", &caller_entry);
    const MachineOperand materialize_operands[] = {
        machine_operand_vreg(argument_id), machine_operand_immediate(9)
    };
    const MachineInstruction materialize = machine_instruction(
        MachineOpcode::MOV, materialize_operands, 2U);
    MachineCallInfo* call_info = nullptr;
    const MachineType call_parameters[] = { MachineType::I32 };
    built = built && machine_call_info_init(&module, MachineType::I32,
            call_parameters, 1U, false, &call_info)
        && machine_call_info_set_argument(call_info, 0U, argument_id)
        && machine_call_info_set_result(call_info, result_id);
    const MachineOperand call_operands[] = { machine_operand_symbol("callee") };
    MachineInstruction call = machine_instruction(
        MachineOpcode::BL, call_operands, 1U);
    call.call_info = call_info;
    const MachineOperand caller_return_operands[] = {
        machine_operand_vreg(result_id)
    };
    const MachineInstruction caller_return = machine_terminator(
        MachineOpcode::RETURN, caller_return_operands, 1U);
    built = built && machine_block_append_instruction(
            &module, caller_entry, &materialize)
        && machine_block_append_instruction(&module, caller_entry, &call)
        && machine_block_set_terminator(&module, caller_entry, &caller_return);
    RAFunctionAllocationResult allocation{};
    const bool allocated = built && ra_allocate_function(
        &arena, &module, caller, 4U, &allocation);
    const bool applied = allocated
        && ra_apply_physical_registers(&allocation.final_context);
    MachineIRError verify_error{};
    const bool verified = applied && machine_verify_module(&module, &verify_error);
    check(verified && call_info->arguments[0].source_register_assigned
        && call_info->result_destination_assigned
        && machine_physical_register_valid(
            call_info->arguments[0].assigned_source_register)
        && machine_physical_register_valid(
            call_info->result_destination_register),
        "physical-register application updates call argument and result metadata");
    arena_destroy(&arena);
}

static void test_physical_register_application_requires_converged_assignment() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    std::uint32_t first_id = 0U;
    std::uint32_t second_id = 0U;
    RAFunctionContext context{};
    const bool created = make_function(&arena, &module, &function,
        &first_id, &second_id)
        && ra_context_init(&context, &arena, &module, function);
    const bool rejected = created && !ra_apply_physical_registers(&context);
    const RAError* error = ra_context_error(&context);
    check(rejected && error != nullptr
        && error->kind == RAErrorKind::RegisterAssignmentNotComputed,
        "physical-register application requires a completed spill-free assignment");
    arena_destroy(&arena);
}

static void test_physical_register_application_is_idempotent() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    RAFunctionAllocationResult result{};
    std::uint32_t first_id = 0U;
    std::uint32_t second_id = 0U;
    const bool created = make_function(&arena, &module, &function,
        &first_id, &second_id);
    const bool allocated = created && ra_allocate_function(
        &arena, &module, function, 4U, &result);
    const bool first = allocated
        && ra_apply_physical_registers(&result.final_context);
    const bool second = first
        && ra_apply_physical_registers(&result.final_context);
    check(second,
        "physical-register application is idempotent for the same allocation context");
    arena_destroy(&arena);
}

int main() {
    test_physical_register_application_rewrites_all_register_operands();
    test_physical_register_application_rewrites_memory_registers();
    test_physical_register_application_updates_call_metadata();
    test_physical_register_application_requires_converged_assignment();
    test_physical_register_application_is_idempotent();
    test_allocation_driver_converges_without_spills();
    test_allocation_driver_rewrites_spills_and_retries();
    test_allocation_driver_reports_iteration_limit();
    test_spill_code_rewrite_inserts_reload_and_store();
    test_spill_rewrite_handles_read_modify_write_instruction();
    test_spill_code_rewrite_requires_spill_slots();
    test_spill_code_rewrite_rejects_second_rewrite();
    test_spill_slots_are_allocated_with_type_size_and_alignment();
    test_spill_slot_allocation_requires_register_assignment();
    test_spill_slot_allocation_is_idempotent_without_spills();
    test_graph_coloring_assigns_width_correct_register_views();
    test_graph_coloring_requires_all_prior_analyses();
    test_context_initializes_value_records();
    test_lookup_by_virtual_register_id();
    test_unknown_virtual_register_is_reported();
    test_function_must_belong_to_module();
    test_function_declaration_is_rejected();
    test_empty_function_register_set();
    test_linear_liveness_and_instruction_sets();
    test_liveness_flows_across_successors();
    test_liveness_fixed_point_handles_loop_backedge();
    test_liveness_handles_zero_registers();
    test_interference_graph_connects_simultaneously_live_values();
    test_interference_graph_keeps_nonoverlapping_values_disconnected();
    test_interference_requires_liveness();
    test_interference_supports_empty_functions();
    test_aarch64_register_classes_and_reserved_registers();
    test_register_views_follow_machine_type_width();
    test_constraints_require_liveness();
    test_values_without_calls_can_use_all_allocatable_registers();
    test_values_live_across_calls_use_callee_saved_registers();
    std::printf("\n%d/%d tests passed\n", tests_run - failures, tests_run);
    return failures == 0 ? 0 : 1;
}
