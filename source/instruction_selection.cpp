#include "instruction_selection.hpp"

#include "arena.hpp"
#include "ast.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>

namespace {

void record_error(
    InstructionSelectionContext* context,
    InstructionSelectionErrorKind kind,
    std::string_view message
) {
    if (context == nullptr || context->error.kind != InstructionSelectionErrorKind::None) {
        return;
    }
    context->error.kind = kind;
    context->error.message = message;
}

bool grow_values(InstructionSelectionContext* context) {
    if (context->value_count < context->value_capacity) {
        return true;
    }
    std::size_t new_capacity = context->value_capacity == 0U
        ? 16U : context->value_capacity * 2U;
    if (new_capacity < context->value_capacity
        || new_capacity > (std::numeric_limits<std::size_t>::max)()
            / sizeof(InstructionSelectionValue)) {
        record_error(context, InstructionSelectionErrorKind::AllocationFailure,
            "expression-value table capacity overflow");
        return false;
    }
    void* memory = nullptr;
    if (!arena_allocate_array(context->arena, new_capacity,
            sizeof(InstructionSelectionValue), alignof(InstructionSelectionValue),
            &memory)) {
        record_error(context, InstructionSelectionErrorKind::AllocationFailure,
            "unable to grow expression-value table");
        return false;
    }
    InstructionSelectionValue* entries =
        static_cast<InstructionSelectionValue*>(memory);
    for (std::size_t i = 0; i < context->value_count; ++i) {
        entries[i] = context->values[i];
    }
    context->values = entries;
    context->value_capacity = new_capacity;
    return true;
}

bool block_belongs_to_function(
    const MachineFunction* function,
    const MachineBasicBlock* block
) {
    if (function == nullptr || block == nullptr) {
        return false;
    }
    for (std::size_t i = 0; i < function->basic_block_count; ++i) {
        if (function->basic_blocks[i] == block) {
            return true;
        }
    }
    return false;
}

} // namespace

bool instruction_selection_init(
    InstructionSelectionContext* context,
    Arena* arena,
    MachineModule* module
) {
    if (context == nullptr || arena == nullptr || module == nullptr
        || module->arena != arena) {
        return false;
    }
    context->arena = arena;
    context->module = module;
    context->current_function = nullptr;
    context->current_block = nullptr;
    context->values = nullptr;
    context->value_count = 0U;
    context->value_capacity = 0U;
    context->error.kind = InstructionSelectionErrorKind::None;
    context->error.message = {};
    return true;
}

bool instruction_selection_begin_function(
    InstructionSelectionContext* context,
    std::string_view name,
    MachineType return_type,
    const MachineType* parameter_types,
    std::size_t parameter_count,
    MachineFunction** result
) {
    if (context == nullptr || context->arena == nullptr || context->module == nullptr
        || result == nullptr || name.empty()
        || (parameter_count != 0U && parameter_types == nullptr)) {
        record_error(context, InstructionSelectionErrorKind::InvalidArgument,
            "invalid function-begin arguments");
        return false;
    }
    if (context->current_function != nullptr) {
        record_error(context, InstructionSelectionErrorKind::InvalidArgument,
            "a function is already active");
        return false;
    }
    MachineFunction* function = nullptr;
    if (!machine_module_add_function(context->module, name, return_type,
            parameter_types, parameter_count, &function)) {
        record_error(context, InstructionSelectionErrorKind::MachineIRFailure,
            "unable to create Machine IR function");
        return false;
    }
    MachineBasicBlock* entry = nullptr;
    if (!machine_function_create_block(context->module, function, "entry", &entry)) {
        record_error(context, InstructionSelectionErrorKind::MachineIRFailure,
            "unable to create function entry block");
        return false;
    }
    context->current_function = function;
    context->current_block = entry;
    context->value_count = 0U;
    *result = function;
    return true;
}

bool instruction_selection_add_parameter(
    InstructionSelectionContext* context,
    std::string_view name,
    MachineType type,
    MachineFunctionParameter* result
) {
    if (context == nullptr || context->current_function == nullptr) {
        record_error(context, InstructionSelectionErrorKind::NoActiveFunction,
            "cannot add a parameter without an active function");
        return false;
    }
    MachineBasicBlock* entry = machine_function_get_block(
        context->current_function, context->current_function->entry_block_id);
    if (entry == nullptr || context->current_block != entry) {
        record_error(context, InstructionSelectionErrorKind::InvalidBlock,
            "function parameters must be added while positioned at the entry block");
        return false;
    }
    MachineFunctionParameter parameter{};
    if (!machine_function_add_parameter(context->module, context->current_function,
            name, type, &parameter)) {
        record_error(context, InstructionSelectionErrorKind::MachineIRFailure,
            "unable to add Machine IR function parameter");
        return false;
    }
    const MachineOperand operands[] = {
        machine_operand_vreg(parameter.virtual_register_id),
        machine_operand_immediate(static_cast<std::int64_t>(parameter.index))
    };
    const MachineInstruction instruction = machine_instruction(
        MachineOpcode::ARG, operands, 2U);
    if (!machine_block_append_instruction(context->module, entry, &instruction)) {
        record_error(context, InstructionSelectionErrorKind::MachineIRFailure,
            "unable to emit ARG instruction");
        return false;
    }
    if (result != nullptr) {
        *result = parameter;
    }
    return true;
}

bool instruction_selection_create_block(
    InstructionSelectionContext* context,
    std::string_view name,
    MachineBasicBlock** result
) {
    if (context == nullptr || context->current_function == nullptr) {
        record_error(context, InstructionSelectionErrorKind::NoActiveFunction,
            "cannot create a block without an active function");
        return false;
    }
    if (result == nullptr || name.empty()) {
        record_error(context, InstructionSelectionErrorKind::InvalidArgument,
            "invalid basic-block creation arguments");
        return false;
    }
    if (!machine_function_create_block(context->module, context->current_function,
            name, result)) {
        record_error(context, InstructionSelectionErrorKind::MachineIRFailure,
            "unable to create Machine IR basic block");
        return false;
    }
    return true;
}

bool instruction_selection_set_insert_point(
    InstructionSelectionContext* context,
    MachineBasicBlock* block
) {
    if (context == nullptr || context->current_function == nullptr) {
        record_error(context, InstructionSelectionErrorKind::NoActiveFunction,
            "cannot set an insertion point without an active function");
        return false;
    }
    if (!block_belongs_to_function(context->current_function, block)) {
        record_error(context, InstructionSelectionErrorKind::InvalidBlock,
            "insertion block does not belong to the active function");
        return false;
    }
    context->current_block = block;
    return true;
}

bool instruction_selection_create_register(
    InstructionSelectionContext* context,
    MachineType type,
    std::uint32_t* result_id
) {
    if (context == nullptr || context->current_function == nullptr) {
        record_error(context, InstructionSelectionErrorKind::NoActiveFunction,
            "cannot create a virtual register without an active function");
        return false;
    }
    if (result_id == nullptr) {
        record_error(context, InstructionSelectionErrorKind::InvalidArgument,
            "virtual-register result pointer is null");
        return false;
    }
    if (!machine_function_create_virtual_register(context->module,
            context->current_function, type, result_id)) {
        record_error(context, InstructionSelectionErrorKind::MachineIRFailure,
            "unable to create Machine IR virtual register");
        return false;
    }
    return true;
}

bool instruction_selection_emit(
    InstructionSelectionContext* context,
    MachineOpcode opcode,
    const MachineOperand* operands,
    std::uint8_t operand_count
) {
    if (context == nullptr || context->current_function == nullptr) {
        record_error(context, InstructionSelectionErrorKind::NoActiveFunction,
            "cannot emit an instruction without an active function");
        return false;
    }
    if (context->current_block == nullptr) {
        record_error(context, InstructionSelectionErrorKind::NoActiveBlock,
            "cannot emit an instruction without an active block");
        return false;
    }
    const MachineInstruction instruction = machine_instruction(
        opcode, operands, operand_count);
    if (!machine_block_append_instruction(context->module,
            context->current_block, &instruction)) {
        record_error(context, InstructionSelectionErrorKind::MachineIRFailure,
            "Machine IR rejected the instruction");
        return false;
    }
    return true;
}

bool instruction_selection_terminate(
    InstructionSelectionContext* context,
    MachineOpcode opcode,
    const MachineOperand* operands,
    std::uint8_t operand_count
) {
    if (context == nullptr || context->current_function == nullptr) {
        record_error(context, InstructionSelectionErrorKind::NoActiveFunction,
            "cannot terminate a block without an active function");
        return false;
    }
    if (context->current_block == nullptr) {
        record_error(context, InstructionSelectionErrorKind::NoActiveBlock,
            "cannot terminate without an active block");
        return false;
    }
    const MachineInstruction instruction = machine_terminator(
        opcode, operands, operand_count);
    if (!machine_block_set_terminator(context->module,
            context->current_block, &instruction)) {
        record_error(context, InstructionSelectionErrorKind::MachineIRFailure,
            "Machine IR rejected the block terminator");
        return false;
    }
    return true;
}

bool instruction_selection_add_successor(
    InstructionSelectionContext* context,
    std::uint32_t successor_block_id
) {
    if (context == nullptr || context->current_function == nullptr) {
        record_error(context, InstructionSelectionErrorKind::NoActiveFunction,
            "cannot add a CFG successor without an active function");
        return false;
    }
    if (context->current_block == nullptr) {
        record_error(context, InstructionSelectionErrorKind::NoActiveBlock,
            "cannot add a CFG successor without an active block");
        return false;
    }
    if (machine_function_get_block(context->current_function,
            successor_block_id) == nullptr
        || !machine_block_add_successor(context->module,
            context->current_block, successor_block_id)) {
        record_error(context, InstructionSelectionErrorKind::MachineIRFailure,
            "unable to add CFG successor");
        return false;
    }
    return true;
}

bool instruction_selection_add_stack_object(
    InstructionSelectionContext* context,
    std::uint64_t size,
    std::uint32_t alignment,
    MachineStackObjectKind kind,
    MachineFrameIndex* result
) {
    if (context == nullptr || context->current_function == nullptr) {
        record_error(context, InstructionSelectionErrorKind::NoActiveFunction,
            "cannot create a stack object without an active function");
        return false;
    }
    if (!machine_function_add_stack_object(context->module,
            context->current_function, size, alignment, kind, result)) {
        record_error(context, InstructionSelectionErrorKind::MachineIRFailure,
            "unable to create Machine IR stack object");
        return false;
    }
    return true;
}

bool instruction_selection_bind_value(
    InstructionSelectionContext* context,
    const Expr* expression,
    std::uint32_t virtual_register_id
) {
    if (context == nullptr || context->current_function == nullptr
        || expression == nullptr) {
        record_error(context, InstructionSelectionErrorKind::InvalidArgument,
            "invalid expression-value binding arguments");
        return false;
    }
    if (machine_function_get_virtual_register(context->current_function,
            virtual_register_id) == nullptr) {
        record_error(context, InstructionSelectionErrorKind::InvalidValue,
            "expression binding references an unknown virtual register");
        return false;
    }
    for (std::size_t i = 0; i < context->value_count; ++i) {
        if (context->values[i].expression == expression) {
            record_error(context, InstructionSelectionErrorKind::DuplicateValue,
                "expression already has a selected value");
            return false;
        }
    }
    if (!grow_values(context)) {
        return false;
    }
    context->values[context->value_count].expression = expression;
    context->values[context->value_count].virtual_register_id = virtual_register_id;
    ++context->value_count;
    return true;
}

bool instruction_selection_get_value(
    const InstructionSelectionContext* context,
    const Expr* expression,
    std::uint32_t* result_id
) {
    if (context == nullptr || expression == nullptr || result_id == nullptr) {
        return false;
    }
    for (std::size_t i = 0; i < context->value_count; ++i) {
        if (context->values[i].expression == expression) {
            *result_id = context->values[i].virtual_register_id;
            return true;
        }
    }
    return false;
}

bool instruction_selection_end_function(
    InstructionSelectionContext* context
) {
    if (context == nullptr || context->current_function == nullptr) {
        record_error(context, InstructionSelectionErrorKind::NoActiveFunction,
            "no active function to finish");
        return false;
    }
    context->current_function = nullptr;
    context->current_block = nullptr;
    context->value_count = 0U;
    return true;
}

const InstructionSelectionError* instruction_selection_error(
    const InstructionSelectionContext* context
) {
    if (context == nullptr) {
        return nullptr;
    }
    return context->error.kind == InstructionSelectionErrorKind::None
        ? nullptr : &context->error;
}
