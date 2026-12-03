#include "machine_ir.hpp"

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

static bool add_returning_i32_function(
    Arena* arena,
    MachineModule* module,
    MachineFunction** function_result,
    std::uint32_t* value_id
) {
    if (!initialize(arena, module)
        || !machine_module_add_function(module, "main", MachineType::I32,
            nullptr, 0U, function_result)) {
        return false;
    }
    MachineFunction* function = *function_result;
    MachineBasicBlock* entry = nullptr;
    if (!machine_function_create_virtual_register(module, function,
            MachineType::I32, value_id)
        || !machine_function_create_block(module, function, "entry", &entry)) {
        return false;
    }
    const MachineOperand move_operands[] = {
        machine_operand_vreg(*value_id), machine_operand_immediate(7)
    };
    MachineInstruction move = machine_instruction(
        MachineOpcode::MOV, move_operands, 2U);
    const MachineOperand return_operands[] = {
        machine_operand_vreg(*value_id)
    };
    MachineInstruction ret = machine_terminator(
        MachineOpcode::RETURN, return_operands, 1U);
    return machine_block_append_instruction(module, entry, &move)
        && machine_block_set_terminator(module, entry, &ret);
}

static void test_type_mapping() {
    SemType semantic{};
    semantic.kind = SemTypeKind::Primitive;
    semantic.data.primitive = PrimitiveType::U16;
    MachineType type = MachineType::Void;
    check(machine_type_from_semantic(&semantic, &type)
        && type == MachineType::U16
        && machine_type_width(type) == 16U
        && !machine_type_is_signed(type),
        "semantic integer type maps to typed machine representation");

    semantic.kind = SemTypeKind::Pointer;
    check(machine_type_from_semantic(&semantic, &type)
        && type == MachineType::Ptr
        && machine_type_width(type) == 64U,
        "semantic pointer maps to 64-bit machine pointer");
}

static void test_physical_aliases() {
    check(machine_physical_register_alias(MachinePhysicalRegister::X0)
            == machine_physical_register_alias(MachinePhysicalRegister::W0)
        && machine_physical_register_alias(MachinePhysicalRegister::X30)
            == machine_physical_register_alias(MachinePhysicalRegister::W30),
        "X and W register views share architectural aliases");
    check(machine_physical_register_alias(MachinePhysicalRegister::SP)
            == machine_physical_register_alias(MachinePhysicalRegister::WSP)
        && machine_physical_register_alias(MachinePhysicalRegister::XZR)
            == machine_physical_register_alias(MachinePhysicalRegister::WZR),
        "stack-pointer and zero-register views share aliases");
}

static void test_valid_minimal_function() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    std::uint32_t value_id = 0U;
    const bool built = add_returning_i32_function(
        &arena, &module, &function, &value_id);
    MachineIRError error{};
    check(built && machine_verify_module(&module, &error),
        "typed virtual register, instruction, block, and return verify");
    arena_destroy(&arena);
}

static void test_missing_terminator_rejected() {
    Arena arena{};
    MachineModule module{};
    bool built = initialize(&arena, &module);
    MachineFunction* function = nullptr;
    MachineBasicBlock* entry = nullptr;
    built = built && machine_module_add_function(&module, "f",
        MachineType::Void, nullptr, 0U, &function)
        && machine_function_create_block(&module, function, "entry", &entry);
    MachineIRError error{};
    check(built && !machine_verify_module(&module, &error)
        && error.kind == MachineIRErrorKind::MissingTerminator,
        "basic block without terminator is rejected");
    arena_destroy(&arena);
}

static void test_invalid_branch_target_rejected() {
    Arena arena{};
    MachineModule module{};
    bool built = initialize(&arena, &module);
    MachineFunction* function = nullptr;
    MachineBasicBlock* entry = nullptr;
    built = built && machine_module_add_function(&module, "f",
        MachineType::Void, nullptr, 0U, &function)
        && machine_function_create_block(&module, function, "entry", &entry);
    const MachineOperand operands[] = {machine_operand_block(99U)};
    MachineInstruction branch = machine_terminator(MachineOpcode::B, operands, 1U);
    built = built && machine_block_set_terminator(&module, entry, &branch);
    MachineIRError error{};
    check(built && !machine_verify_module(&module, &error)
        && error.kind == MachineIRErrorKind::InvalidBranchTarget,
        "branch to unknown basic block is rejected");
    arena_destroy(&arena);
}

static void test_cfg_successors() {
    Arena arena{};
    MachineModule module{};
    bool built = initialize(&arena, &module);
    MachineFunction* function = nullptr;
    MachineBasicBlock* entry = nullptr;
    MachineBasicBlock* exit = nullptr;
    built = built && machine_module_add_function(&module, "f",
        MachineType::Void, nullptr, 0U, &function)
        && machine_function_create_block(&module, function, "entry", &entry)
        && machine_function_create_block(&module, function, "exit", &exit);
    const MachineOperand operands[] = {machine_operand_block(exit->id)};
    MachineInstruction branch = machine_terminator(MachineOpcode::B, operands, 1U);
    built = built && machine_block_set_terminator(&module, entry, &branch)
        && machine_block_add_successor(&module, entry, exit->id);
    MachineInstruction ret = machine_terminator(MachineOpcode::RETURN, nullptr, 0U);
    built = built && machine_block_set_terminator(&module, exit, &ret);
    MachineIRError error{};
    check(built && machine_verify_module(&module, &error),
        "branch target and explicit CFG successor are verified");
    arena_destroy(&arena);
}

static void test_stack_objects_and_memory() {
    Arena arena{};
    MachineModule module{};
    bool built = initialize(&arena, &module);
    MachineFunction* function = nullptr;
    MachineBasicBlock* entry = nullptr;
    std::uint32_t loaded_id = 0U;
    MachineFrameIndex frame{};
    built = built && machine_module_add_function(&module, "load",
        MachineType::I32, nullptr, 0U, &function)
        && machine_function_create_virtual_register(&module, function,
            MachineType::I32, &loaded_id)
        && machine_function_add_stack_object(&module, function, 8U, 8U,
            MachineStackObjectKind::Temporary, &frame)
        && machine_function_create_block(&module, function, "entry", &entry);
    const MachineOperand load_operands[] = {
        machine_operand_vreg(loaded_id),
        machine_operand_memory_frame_index(frame.id,
            MachineMemoryOffsetKind::Immediate, 0, MachineRegisterOperand{},
            MachineAddressingMode::Offset)
    };
    MachineInstruction load = machine_instruction(
        MachineOpcode::LDR, load_operands, 2U);
    const MachineOperand return_operands[] = {machine_operand_vreg(loaded_id)};
    MachineInstruction ret = machine_terminator(
        MachineOpcode::RETURN, return_operands, 1U);
    built = built && machine_block_append_instruction(&module, entry, &load)
        && machine_block_set_terminator(&module, entry, &ret);
    MachineIRError error{};
    check(built && machine_verify_module(&module, &error),
        "stack-object frame indices are supported as memory bases");
    arena_destroy(&arena);
}

static void test_invalid_frame_index_rejected() {
    Arena arena{};
    MachineModule module{};
    bool built = initialize(&arena, &module);
    MachineFunction* function = nullptr;
    MachineBasicBlock* entry = nullptr;
    std::uint32_t loaded_id = 0U;
    built = built && machine_module_add_function(&module, "bad_frame",
        MachineType::I32, nullptr, 0U, &function)
        && machine_function_create_virtual_register(&module, function,
            MachineType::I32, &loaded_id)
        && machine_function_create_block(&module, function, "entry", &entry);
    const MachineOperand operands[] = {
        machine_operand_vreg(loaded_id),
        machine_operand_memory_frame_index(42U,
            MachineMemoryOffsetKind::None, 0, MachineRegisterOperand{},
            MachineAddressingMode::Offset)
    };
    MachineInstruction load = machine_instruction(MachineOpcode::LDR, operands, 2U);
    const MachineOperand return_ops[] = {machine_operand_vreg(loaded_id)};
    MachineInstruction ret = machine_terminator(
        MachineOpcode::RETURN, return_ops, 1U);
    built = built && machine_block_append_instruction(&module, entry, &load)
        && machine_block_set_terminator(&module, entry, &ret);
    MachineIRError error{};
    check(built && !machine_verify_module(&module, &error)
        && error.kind == MachineIRErrorKind::InvalidFrameIndex,
        "unknown frame index is rejected");
    arena_destroy(&arena);
}

static void test_physical_register_operand() {
    Arena arena{};
    MachineModule module{};
    bool built = initialize(&arena, &module);
    MachineFunction* function = nullptr;
    MachineBasicBlock* entry = nullptr;
    std::uint32_t value_id = 0U;
    built = built && machine_module_add_function(&module, "physical",
        MachineType::Void, nullptr, 0U, &function)
        && machine_function_create_virtual_register(&module, function,
            MachineType::I64, &value_id)
        && machine_function_create_block(&module, function, "entry", &entry);
    const MachineOperand operands[] = {
        machine_operand_vreg(value_id),
        machine_operand_preg(MachinePhysicalRegister::X0)
    };
    MachineInstruction move = machine_instruction(MachineOpcode::MOV, operands, 2U);
    MachineInstruction ret = machine_terminator(MachineOpcode::RETURN, nullptr, 0U);
    built = built && machine_block_append_instruction(&module, entry, &move)
        && machine_block_set_terminator(&module, entry, &ret);
    MachineIRError error{};
    const bool verified = built && machine_verify_module(&module, &error);
    check(verified,
        "physical register operands are accepted for fixed-register operations");
    arena_destroy(&arena);
}

static void test_function_parameter_arg() {
    Arena arena{};
    MachineModule module{};
    bool built = initialize(&arena, &module);
    MachineFunction* function = nullptr;
    MachineFunctionParameter parameter{};
    MachineBasicBlock* entry = nullptr;
    built = built && machine_module_add_function(&module, "identity",
        MachineType::I32, nullptr, 0U, &function)
        && machine_function_add_parameter(&module, function, "value",
            MachineType::I32, &parameter)
        && machine_function_create_block(&module, function, "entry", &entry);
    const MachineOperand arg_operands[] = {
        machine_operand_vreg(parameter.virtual_register_id),
        machine_operand_immediate(0)
    };
    MachineInstruction arg = machine_instruction(MachineOpcode::ARG, arg_operands, 2U);
    const MachineOperand return_operands[] = {
        machine_operand_vreg(parameter.virtual_register_id)
    };
    MachineInstruction ret = machine_terminator(
        MachineOpcode::RETURN, return_operands, 1U);
    built = built && machine_block_append_instruction(&module, entry, &arg)
        && machine_block_set_terminator(&module, entry, &ret);
    MachineIRError error{};
    check(built && machine_verify_module(&module, &error),
        "ARG pseudo-instruction defines the declared parameter virtual register");
    arena_destroy(&arena);
}

static void test_condition_flags() {
    Arena arena{};
    MachineModule module{};
    bool built = initialize(&arena, &module);
    MachineFunction* function = nullptr;
    MachineBasicBlock* entry = nullptr;
    MachineBasicBlock* yes = nullptr;
    MachineBasicBlock* no = nullptr;
    std::uint32_t left = 0U;
    std::uint32_t right = 0U;
    built = built && machine_module_add_function(&module, "compare",
        MachineType::Void, nullptr, 0U, &function)
        && machine_function_create_virtual_register(&module, function,
            MachineType::I32, &left)
        && machine_function_create_virtual_register(&module, function,
            MachineType::I32, &right)
        && machine_function_create_block(&module, function, "entry", &entry)
        && machine_function_create_block(&module, function, "yes", &yes)
        && machine_function_create_block(&module, function, "no", &no);
    const MachineOperand mov_left_ops[] = {
        machine_operand_vreg(left), machine_operand_immediate(1)
    };
    const MachineOperand mov_right_ops[] = {
        machine_operand_vreg(right), machine_operand_immediate(2)
    };
    MachineInstruction mov_left = machine_instruction(
        MachineOpcode::MOV, mov_left_ops, 2U);
    MachineInstruction mov_right = machine_instruction(
        MachineOpcode::MOV, mov_right_ops, 2U);
    const MachineOperand cmp_ops[] = {
        machine_operand_vreg(left), machine_operand_vreg(right)
    };
    MachineInstruction cmp = machine_instruction(MachineOpcode::CMP, cmp_ops, 2U);
    cmp.defines_condition_flags = true;
    const MachineOperand branch_ops[] = {
        machine_operand_block(yes->id)
    };
    MachineInstruction branch = machine_terminator(
        MachineOpcode::BCond, branch_ops, 1U);
    branch.condition = MachineCondition::LT;
    branch.uses_condition_flags = true;
    MachineInstruction yes_ret = machine_terminator(
        MachineOpcode::RETURN, nullptr, 0U);
    MachineInstruction no_ret = machine_terminator(
        MachineOpcode::RETURN, nullptr, 0U);
    built = built
        && machine_block_append_instruction(&module, entry, &mov_left)
        && machine_block_append_instruction(&module, entry, &mov_right)
        && machine_block_append_instruction(&module, entry, &cmp)
        && machine_block_set_terminator(&module, entry, &branch)
        && machine_block_add_successor(&module, entry, yes->id)
        && machine_block_add_successor(&module, entry, no->id)
        && machine_block_set_terminator(&module, yes, &yes_ret)
        && machine_block_set_terminator(&module, no, &no_ret);
    MachineIRError error{};
    check(built && machine_verify_module(&module, &error),
        "condition-code definition and conditional branch dependency are preserved");
    arena_destroy(&arena);
}


static void test_direct_call_metadata() {
    Arena arena{};
    MachineModule module{};
    bool built = initialize(&arena, &module);
    MachineFunction* callee = nullptr;
    MachineFunction* caller = nullptr;
    MachineFunctionParameter callee_parameter{};
    MachineBasicBlock* callee_entry = nullptr;
    MachineBasicBlock* caller_entry = nullptr;
    std::uint32_t argument_id = 0U;
    std::uint32_t result_id = 0U;
    built = built
        && machine_module_add_function(&module, "identity",
            MachineType::I32, nullptr, 0U, &callee)
        && machine_function_add_parameter(&module, callee, "x",
            MachineType::I32, &callee_parameter)
        && machine_function_create_block(&module, callee, "entry", &callee_entry)
        && machine_module_add_function(&module, "main",
            MachineType::I32, nullptr, 0U, &caller)
        && machine_function_create_virtual_register(&module, caller,
            MachineType::I32, &argument_id)
        && machine_function_create_virtual_register(&module, caller,
            MachineType::I32, &result_id)
        && machine_function_create_block(&module, caller, "entry", &caller_entry);
    const MachineOperand arg_ops[] = {
        machine_operand_vreg(callee_parameter.virtual_register_id),
        machine_operand_immediate(0)
    };
    MachineInstruction arg = machine_instruction(MachineOpcode::ARG, arg_ops, 2U);
    const MachineOperand callee_return_ops[] = {
        machine_operand_vreg(callee_parameter.virtual_register_id)
    };
    MachineInstruction callee_return = machine_terminator(
        MachineOpcode::RETURN, callee_return_ops, 1U);
    const MachineOperand caller_move_ops[] = {
        machine_operand_vreg(argument_id), machine_operand_immediate(9)
    };
    MachineInstruction caller_move = machine_instruction(
        MachineOpcode::MOV, caller_move_ops, 2U);
    const MachineType parameter_types[] = {MachineType::I32};
    MachineCallInfo* call_info = nullptr;
    built = built && machine_call_info_init(&module, MachineType::I32,
        parameter_types, 1U, false, &call_info)
        && machine_call_info_set_argument(call_info, 0U, argument_id)
        && machine_call_info_set_result(call_info, result_id);
    const MachineOperand call_ops[] = {machine_operand_symbol("identity")};
    MachineInstruction call = machine_instruction(MachineOpcode::BL, call_ops, 1U);
    call.call_info = call_info;
    const MachineOperand caller_return_ops[] = {machine_operand_vreg(result_id)};
    MachineInstruction caller_return = machine_terminator(
        MachineOpcode::RETURN, caller_return_ops, 1U);
    built = built
        && machine_block_append_instruction(&module, callee_entry, &arg)
        && machine_block_set_terminator(&module, callee_entry, &callee_return)
        && machine_block_append_instruction(&module, caller_entry, &caller_move)
        && machine_block_append_instruction(&module, caller_entry, &call)
        && machine_block_set_terminator(&module, caller_entry, &caller_return);
    MachineIRError error{};
    check(built && machine_verify_module(&module, &error),
        "direct call preserves signature, arguments, return type, and result register");
    arena_destroy(&arena);
}

static void test_mixed_width_arithmetic_rejected() {
    Arena arena{};
    MachineModule module{};
    bool built = initialize(&arena, &module);
    MachineFunction* function = nullptr;
    MachineBasicBlock* entry = nullptr;
    std::uint32_t left = 0U;
    std::uint32_t right = 0U;
    std::uint32_t result = 0U;
    built = built && machine_module_add_function(&module, "mixed",
        MachineType::Void, nullptr, 0U, &function)
        && machine_function_create_virtual_register(&module, function,
            MachineType::I32, &left)
        && machine_function_create_virtual_register(&module, function,
            MachineType::I64, &right)
        && machine_function_create_virtual_register(&module, function,
            MachineType::I32, &result)
        && machine_function_create_block(&module, function, "entry", &entry);
    const MachineOperand left_ops[] = {
        machine_operand_vreg(left), machine_operand_immediate(1)
    };
    const MachineOperand right_ops[] = {
        machine_operand_vreg(right), machine_operand_immediate(2)
    };
    const MachineOperand add_ops[] = {
        machine_operand_vreg(result), machine_operand_vreg(left),
        machine_operand_vreg(right)
    };
    MachineInstruction left_move = machine_instruction(MachineOpcode::MOV, left_ops, 2U);
    MachineInstruction right_move = machine_instruction(MachineOpcode::MOV, right_ops, 2U);
    MachineInstruction add = machine_instruction(MachineOpcode::ADD, add_ops, 3U);
    MachineInstruction ret = machine_terminator(MachineOpcode::RETURN, nullptr, 0U);
    built = built && machine_block_append_instruction(&module, entry, &left_move)
        && machine_block_append_instruction(&module, entry, &right_move)
        && machine_block_append_instruction(&module, entry, &add)
        && machine_block_set_terminator(&module, entry, &ret);
    MachineIRError error{};
    check(built && !machine_verify_module(&module, &error)
        && error.kind == MachineIRErrorKind::InvalidOperand,
        "arithmetic with incompatible machine register widths is rejected");
    arena_destroy(&arena);
}


static void test_stack_argument_representation() {
    Arena arena{};
    MachineModule module{};
    bool built = initialize(&arena, &module);
    MachineType parameter_types[9] = {
        MachineType::I32, MachineType::I32, MachineType::I32,
        MachineType::I32, MachineType::I32, MachineType::I32,
        MachineType::I32, MachineType::I32, MachineType::I32
    };
    MachineCallInfo* call = nullptr;
    built = built && machine_call_info_init(&module, MachineType::Void,
        parameter_types, 9U, false, &call)
        && machine_call_info_set_argument(call, 8U, 123U);
    check(built && call->arguments[7].passed_in_register
        && call->arguments[7].required_register == MachinePhysicalRegister::X7
        && !call->arguments[8].passed_in_register
        && call->arguments[8].stack_argument_index == 0U,
        "AAPCS64 arguments beyond X0-X7 are represented as stack arguments");
    arena_destroy(&arena);
}


static void test_use_before_definition_rejected() {
    Arena arena{};
    MachineModule module{};
    bool built = initialize(&arena, &module);
    MachineFunction* function = nullptr;
    MachineBasicBlock* entry = nullptr;
    std::uint32_t value = 0U;
    std::uint32_t result = 0U;
    built = built && machine_module_add_function(&module, "use_before_def",
        MachineType::I32, nullptr, 0U, &function)
        && machine_function_create_virtual_register(&module, function,
            MachineType::I32, &value)
        && machine_function_create_virtual_register(&module, function,
            MachineType::I32, &result)
        && machine_function_create_block(&module, function, "entry", &entry);
    const MachineOperand add_ops[] = {
        machine_operand_vreg(result), machine_operand_vreg(value),
        machine_operand_vreg(value)
    };
    const MachineOperand move_ops[] = {
        machine_operand_vreg(value), machine_operand_immediate(1)
    };
    const MachineOperand return_ops[] = {machine_operand_vreg(result)};
    MachineInstruction add = machine_instruction(MachineOpcode::ADD, add_ops, 3U);
    MachineInstruction move = machine_instruction(MachineOpcode::MOV, move_ops, 2U);
    MachineInstruction ret = machine_terminator(MachineOpcode::RETURN, return_ops, 1U);
    built = built && machine_block_append_instruction(&module, entry, &add)
        && machine_block_append_instruction(&module, entry, &move)
        && machine_block_set_terminator(&module, entry, &ret);
    MachineIRError error{};
    check(built && !machine_verify_module(&module, &error)
        && error.kind == MachineIRErrorKind::InvalidDefinition,
        "use of a virtual register before its local definition is rejected");
    arena_destroy(&arena);
}

static void test_dominating_definition_across_blocks() {
    Arena arena{};
    MachineModule module{};
    bool built = initialize(&arena, &module);
    MachineFunction* function = nullptr;
    MachineBasicBlock* entry = nullptr;
    MachineBasicBlock* use_block = nullptr;
    std::uint32_t value = 0U;
    built = built && machine_module_add_function(&module, "dominating_def",
        MachineType::I32, nullptr, 0U, &function)
        && machine_function_create_virtual_register(&module, function,
            MachineType::I32, &value)
        && machine_function_create_block(&module, function, "entry", &entry)
        && machine_function_create_block(&module, function, "use", &use_block);
    const MachineOperand move_ops[] = {
        machine_operand_vreg(value), machine_operand_immediate(5)
    };
    const MachineOperand branch_ops[] = {machine_operand_block(use_block->id)};
    const MachineOperand return_ops[] = {machine_operand_vreg(value)};
    MachineInstruction move = machine_instruction(MachineOpcode::MOV, move_ops, 2U);
    MachineInstruction branch = machine_terminator(MachineOpcode::B, branch_ops, 1U);
    MachineInstruction ret = machine_terminator(MachineOpcode::RETURN, return_ops, 1U);
    built = built && machine_block_append_instruction(&module, entry, &move)
        && machine_block_set_terminator(&module, entry, &branch)
        && machine_block_add_successor(&module, entry, use_block->id)
        && machine_block_set_terminator(&module, use_block, &ret);
    MachineIRError error{};
    check(built && machine_verify_module(&module, &error),
        "definition in a dominating block may be used in a successor block");
    arena_destroy(&arena);
}

static void test_non_dominating_definition_rejected() {
    Arena arena{};
    MachineModule module{};
    bool built = initialize(&arena, &module);
    MachineFunction* function = nullptr;
    MachineBasicBlock* entry = nullptr;
    MachineBasicBlock* left = nullptr;
    MachineBasicBlock* right = nullptr;
    MachineBasicBlock* merge = nullptr;
    std::uint32_t condition = 0U;
    std::uint32_t value = 0U;
    built = built && machine_module_add_function(&module, "non_dominating_def",
        MachineType::I32, nullptr, 0U, &function)
        && machine_function_create_virtual_register(&module, function,
            MachineType::Bool, &condition)
        && machine_function_create_virtual_register(&module, function,
            MachineType::I32, &value)
        && machine_function_create_block(&module, function, "entry", &entry)
        && machine_function_create_block(&module, function, "left", &left)
        && machine_function_create_block(&module, function, "right", &right)
        && machine_function_create_block(&module, function, "merge", &merge);
    const MachineOperand condition_move_ops[] = {
        machine_operand_vreg(condition), machine_operand_immediate(0)
    };
    const MachineOperand conditional_ops[] = {
        machine_operand_vreg(condition), machine_operand_block(left->id)
    };
    const MachineOperand value_move_ops[] = {
        machine_operand_vreg(value), machine_operand_immediate(1)
    };
    const MachineOperand left_branch_ops[] = {machine_operand_block(merge->id)};
    const MachineOperand right_branch_ops[] = {machine_operand_block(merge->id)};
    const MachineOperand return_ops[] = {machine_operand_vreg(value)};
    MachineInstruction condition_move = machine_instruction(
        MachineOpcode::MOV, condition_move_ops, 2U);
    MachineInstruction conditional = machine_terminator(
        MachineOpcode::CBZ, conditional_ops, 2U);
    MachineInstruction value_move = machine_instruction(
        MachineOpcode::MOV, value_move_ops, 2U);
    MachineInstruction left_branch = machine_terminator(
        MachineOpcode::B, left_branch_ops, 1U);
    MachineInstruction right_branch = machine_terminator(
        MachineOpcode::B, right_branch_ops, 1U);
    MachineInstruction ret = machine_terminator(
        MachineOpcode::RETURN, return_ops, 1U);
    built = built && machine_block_append_instruction(
            &module, entry, &condition_move)
        && machine_block_set_terminator(&module, entry, &conditional)
        && machine_block_add_successor(&module, entry, left->id)
        && machine_block_add_successor(&module, entry, right->id)
        && machine_block_append_instruction(&module, left, &value_move)
        && machine_block_set_terminator(&module, left, &left_branch)
        && machine_block_add_successor(&module, left, merge->id)
        && machine_block_set_terminator(&module, right, &right_branch)
        && machine_block_add_successor(&module, right, merge->id)
        && machine_block_set_terminator(&module, merge, &ret);
    MachineIRError error{};
    check(built && !machine_verify_module(&module, &error)
        && error.kind == MachineIRErrorKind::InvalidDefinition,
        "definition on only one incoming path is rejected at a merge use");
    arena_destroy(&arena);
}

static void test_instruction_after_terminator_rejected() {
    Arena arena{};
    MachineModule module{};
    bool built = initialize(&arena, &module);
    MachineFunction* function = nullptr;
    MachineBasicBlock* entry = nullptr;
    built = built && machine_module_add_function(&module, "after_terminator",
        MachineType::Void, nullptr, 0U, &function)
        && machine_function_create_block(&module, function, "entry", &entry);
    MachineInstruction ret = machine_terminator(MachineOpcode::RETURN, nullptr, 0U);
    const MachineOperand move_ops[] = {
        machine_operand_vreg(0U), machine_operand_immediate(1)
    };
    MachineInstruction move = machine_instruction(MachineOpcode::MOV, move_ops, 2U);
    built = built && machine_block_set_terminator(&module, entry, &ret);
    check(built && !machine_block_append_instruction(&module, entry, &move),
        "instructions cannot be appended after a block terminator");
    arena_destroy(&arena);
}

static void test_physical_register_frame_instructions() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    MachineBasicBlock* entry = nullptr;
    bool built = initialize(&arena, &module)
        && machine_module_add_function(&module, "physical_frame",
            MachineType::Void, nullptr, 0U, &function)
        && machine_function_create_block(&module, function, "entry", &entry);

    const MachineOperand materialize_ops[] = {
        machine_operand_preg(MachinePhysicalRegister::X16),
        machine_operand_immediate(64)
    };
    const MachineOperand allocate_ops[] = {
        machine_operand_preg(MachinePhysicalRegister::SP),
        machine_operand_preg(MachinePhysicalRegister::SP),
        machine_operand_immediate(64)
    };
    const MachineOperand frame_pointer_ops[] = {
        machine_operand_preg(MachinePhysicalRegister::X29),
        machine_operand_preg(MachinePhysicalRegister::SP),
        machine_operand_immediate(16)
    };
    const MachineOperand store_ops[] = {
        machine_operand_preg(MachinePhysicalRegister::X30),
        machine_operand_memory(machine_register_preg(MachinePhysicalRegister::SP),
            MachineMemoryOffsetKind::Immediate, 8, MachineRegisterOperand{},
            MachineAddressingMode::Offset)
    };
    MachineInstruction materialize = machine_instruction(
        MachineOpcode::MOVZ, materialize_ops, 2U);
    MachineInstruction allocate = machine_instruction(
        MachineOpcode::SUB, allocate_ops, 3U);
    MachineInstruction frame_pointer = machine_instruction(
        MachineOpcode::ADD, frame_pointer_ops, 3U);
    MachineInstruction store = machine_instruction(
        MachineOpcode::STR, store_ops, 2U);
    MachineInstruction ret = machine_terminator(MachineOpcode::RET, nullptr, 0U);

    built = built && machine_block_append_instruction(&module, entry, &materialize)
        && machine_block_append_instruction(&module, entry, &allocate)
        && machine_block_append_instruction(&module, entry, &frame_pointer)
        && machine_block_append_instruction(&module, entry, &store)
        && machine_block_set_terminator(&module, entry, &ret);
    MachineIRError error{};
    check(built && machine_verify_module(&module, &error),
        "physical-register destinations and SP-relative frame instructions verify");
    arena_destroy(&arena);
}

static void test_stack_pointer_register_arithmetic_rejected() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    MachineBasicBlock* entry = nullptr;
    bool built = initialize(&arena, &module)
        && machine_module_add_function(&module, "invalid_sp_register_form",
            MachineType::Void, nullptr, 0U, &function)
        && machine_function_create_block(&module, function, "entry", &entry);
    const MachineOperand arithmetic_ops[] = {
        machine_operand_preg(MachinePhysicalRegister::SP),
        machine_operand_preg(MachinePhysicalRegister::SP),
        machine_operand_preg(MachinePhysicalRegister::X16)
    };
    MachineInstruction arithmetic = machine_instruction(
        MachineOpcode::SUB, arithmetic_ops, 3U);
    MachineInstruction ret = machine_terminator(MachineOpcode::RET, nullptr, 0U);
    built = built && machine_block_append_instruction(&module, entry, &arithmetic)
        && machine_block_set_terminator(&module, entry, &ret);
    MachineIRError error{};
    check(built && !machine_verify_module(&module, &error)
        && error.kind == MachineIRErrorKind::InvalidOperand,
        "SP is rejected in shifted-register arithmetic forms");
    arena_destroy(&arena);
}

static void test_stack_pointer_width_mismatch_rejected() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    MachineBasicBlock* entry = nullptr;
    bool built = initialize(&arena, &module)
        && machine_module_add_function(&module, "invalid_sp_width",
            MachineType::Void, nullptr, 0U, &function)
        && machine_function_create_block(&module, function, "entry", &entry);
    const MachineOperand arithmetic_ops[] = {
        machine_operand_preg(MachinePhysicalRegister::SP),
        machine_operand_preg(MachinePhysicalRegister::WSP),
        machine_operand_immediate(16)
    };
    MachineInstruction arithmetic = machine_instruction(
        MachineOpcode::SUB, arithmetic_ops, 3U);
    MachineInstruction ret = machine_terminator(MachineOpcode::RET, nullptr, 0U);
    built = built && machine_block_append_instruction(&module, entry, &arithmetic)
        && machine_block_set_terminator(&module, entry, &ret);
    MachineIRError error{};
    check(built && !machine_verify_module(&module, &error)
        && error.kind == MachineIRErrorKind::InvalidOperand,
        "SP and WSP width mismatches are rejected");
    arena_destroy(&arena);
}

static void test_stack_pointer_branch_target_rejected() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    MachineBasicBlock* entry = nullptr;
    bool built = initialize(&arena, &module)
        && machine_module_add_function(&module, "invalid_sp_branch",
            MachineType::Void, nullptr, 0U, &function)
        && machine_function_create_block(&module, function, "entry", &entry);
    const MachineOperand branch_ops[] = {
        machine_operand_preg(MachinePhysicalRegister::SP)
    };
    MachineInstruction branch = machine_terminator(
        MachineOpcode::BR, branch_ops, 1U);
    built = built && machine_block_set_terminator(&module, entry, &branch);
    MachineIRError error{};
    check(built && !machine_verify_module(&module, &error)
        && error.kind == MachineIRErrorKind::InvalidOperand,
        "SP is rejected as an indirect branch target");
    arena_destroy(&arena);
}

static void test_stack_pointer_memory_index_rejected() {
    Arena arena{};
    MachineModule module{};
    MachineFunction* function = nullptr;
    MachineBasicBlock* entry = nullptr;
    bool built = initialize(&arena, &module)
        && machine_module_add_function(&module, "invalid_sp_index",
            MachineType::Void, nullptr, 0U, &function)
        && machine_function_create_block(&module, function, "entry", &entry);
    const MachineOperand store_ops[] = {
        machine_operand_preg(MachinePhysicalRegister::X1),
        machine_operand_memory(machine_register_preg(MachinePhysicalRegister::X2),
            MachineMemoryOffsetKind::Register, 0,
            machine_register_preg(MachinePhysicalRegister::SP),
            MachineAddressingMode::Offset)
    };
    MachineInstruction store = machine_instruction(
        MachineOpcode::STR, store_ops, 2U);
    MachineInstruction ret = machine_terminator(MachineOpcode::RET, nullptr, 0U);
    built = built && machine_block_append_instruction(&module, entry, &store)
        && machine_block_set_terminator(&module, entry, &ret);
    MachineIRError error{};
    check(built && !machine_verify_module(&module, &error)
        && error.kind == MachineIRErrorKind::InvalidOperand,
        "SP is rejected as a register-offset memory index");
    arena_destroy(&arena);
}

int main() {
    test_type_mapping();
    test_physical_aliases();
    test_valid_minimal_function();
    test_missing_terminator_rejected();
    test_invalid_branch_target_rejected();
    test_cfg_successors();
    test_stack_objects_and_memory();
    test_invalid_frame_index_rejected();
    test_physical_register_operand();
    test_function_parameter_arg();
    test_condition_flags();
    test_direct_call_metadata();
    test_mixed_width_arithmetic_rejected();
    test_stack_argument_representation();
    test_use_before_definition_rejected();
    test_dominating_definition_across_blocks();
    test_non_dominating_definition_rejected();
    test_instruction_after_terminator_rejected();
    test_physical_register_frame_instructions();
    test_stack_pointer_register_arithmetic_rejected();
    test_stack_pointer_width_mismatch_rejected();
    test_stack_pointer_branch_target_rejected();
    test_stack_pointer_memory_index_rejected();

    std::printf("\n%d/%d tests passed\n", tests_run - failures, tests_run);
    return failures == 0 ? 0 : 1;
}
