#include "instruction_selection_calls.hpp"

#include "ast.hpp"
#include "arena.hpp"
#include "sema_resolution.hpp"
#include "sema_symbols.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>

namespace {

void set_call_error(
    InstructionSelectionExpressionContext* context,
    SourceLocation location,
    std::string_view message
) {
    if (context != nullptr
        && context->error.kind == InstructionSelectionExpressionErrorKind::None) {
        context->error.kind = InstructionSelectionExpressionErrorKind::UnsupportedExpression;
        context->error.location = location;
        context->error.message = message;
    }
}

const SemType* function_type_from_callee(const SemType* type) {
    if (type == nullptr) return nullptr;
    if (type->kind == SemTypeKind::Function) return type;
    if (type->kind == SemTypeKind::Pointer
        && type->data.pointer.pointee != nullptr
        && type->data.pointer.pointee->kind == SemTypeKind::Function) {
        return type->data.pointer.pointee;
    }
    return nullptr;
}

MachineFunction* find_machine_function(
    const MachineModule* module,
    std::string_view name
) {
    if (module == nullptr) return nullptr;
    for (std::size_t i = 0U; i < module->function_count; ++i) {
        if (module->functions[i]->name == name) return module->functions[i];
    }
    return nullptr;
}

} // namespace

bool instruction_selection_select_call(
    InstructionSelectionExpressionContext* context,
    const Expr* expression,
    std::uint32_t* result_virtual_register_id
) {
    if (context == nullptr || expression == nullptr
        || expression->kind != ExprKind::Call
        || result_virtual_register_id == nullptr
        || context->selection == nullptr
        || context->selection->current_function == nullptr
        || context->selection->current_block == nullptr) {
        set_call_error(context, expression == nullptr ? SourceLocation{}
            : expression->location, "invalid function-call selection context");
        return false;
    }

    const CallExprData& call_expression = expression->data.call;
    if (call_expression.callee == nullptr
        || (call_expression.argument_count != 0U
            && call_expression.arguments == nullptr)) {
        set_call_error(context, expression->location,
            "function call has an invalid callee or argument array");
        return false;
    }

    SemType* callee_semantic_type = sema_expression_type(
        context->semantic, call_expression.callee);
    const SemType* function_type = function_type_from_callee(callee_semantic_type);
    if (function_type == nullptr) {
        set_call_error(context, expression->location,
            "callee does not have a function or function-pointer type");
        return false;
    }

    const SemFunctionTypeData& signature = function_type->data.function;
    if (signature.parameter_count != call_expression.argument_count
        || (signature.parameter_count != 0U && signature.parameter_types == nullptr)) {
        set_call_error(context, expression->location,
            "call argument count does not match the function signature");
        return false;
    }

    SemSymbol* direct_symbol = nullptr;
    if (call_expression.callee->kind == ExprKind::Identifier) {
        direct_symbol = sema_resolved_identifier(
            context->semantic->resolution, call_expression.callee);
    }
    const bool is_direct = direct_symbol != nullptr
        && direct_symbol->kind == SemSymbolKind::Function;

    MachineFunction* direct_callee = nullptr;
    if (is_direct) {
        direct_callee = find_machine_function(
            context->selection->module, direct_symbol->name);
        if (direct_callee == nullptr
            || direct_callee->parameter_count != signature.parameter_count) {
            set_call_error(context, expression->location,
                "direct callee has no matching Machine IR function declaration");
            return false;
        }
    }

    std::uint32_t callee_register = 0U;
    if (!is_direct
        && !instruction_selection_select_expression(
            context, call_expression.callee, &callee_register)) {
        return false;
    }
    if (!is_direct) {
        MachineVirtualRegister* callee_value =
            machine_function_get_virtual_register(
                context->selection->current_function, callee_register);
        if (callee_value == nullptr || callee_value->type != MachineType::Ptr) {
            set_call_error(context, expression->location,
                "indirect call target did not lower to a pointer register");
            return false;
        }
    }

    MachineType* parameter_types = nullptr;
    if (signature.parameter_count != 0U) {
        void* memory = nullptr;
        if (!arena_allocate_array(context->arena, signature.parameter_count,
                sizeof(MachineType), alignof(MachineType), &memory)) {
            set_call_error(context, expression->location,
                "unable to allocate call signature metadata");
            return false;
        }
        parameter_types = static_cast<MachineType*>(memory);
    }
    for (std::size_t i = 0U; i < signature.parameter_count; ++i) {
        if (!machine_type_from_semantic(signature.parameter_types[i],
                &parameter_types[i])
            || parameter_types[i] == MachineType::Void) {
            set_call_error(context, expression->location,
                "function parameter has no scalar Machine IR representation");
            return false;
        }
        if (direct_callee != nullptr
            && direct_callee->parameters[i].type != parameter_types[i]) {
            set_call_error(context, expression->location,
                "direct call parameter type differs from declared Machine IR signature");
            return false;
        }
    }

    MachineType return_type = MachineType::Void;
    if (!machine_type_from_semantic(signature.return_type, &return_type)) {
        set_call_error(context, expression->location,
            "function return type has no Machine IR representation");
        return false;
    }
    SemType* expression_type = sema_expression_type(context->semantic, expression);
    MachineType expression_machine_type = MachineType::Void;
    if (expression_type == nullptr
        || !machine_type_from_semantic(expression_type, &expression_machine_type)
        || expression_machine_type != return_type) {
        set_call_error(context, expression->location,
            "call expression type differs from its function return type");
        return false;
    }

    std::uint32_t* argument_registers = nullptr;
    if (signature.parameter_count != 0U) {
        void* memory = nullptr;
        if (!arena_allocate_array(context->arena, signature.parameter_count,
                sizeof(std::uint32_t), alignof(std::uint32_t), &memory)) {
            set_call_error(context, expression->location,
                "unable to allocate selected call argument array");
            return false;
        }
        argument_registers = static_cast<std::uint32_t*>(memory);
    }
    for (std::size_t i = 0U; i < signature.parameter_count; ++i) {
        if (!instruction_selection_select_expression(context,
                call_expression.arguments[i], &argument_registers[i])) {
            return false;
        }
        MachineVirtualRegister* argument =
            machine_function_get_virtual_register(
                context->selection->current_function, argument_registers[i]);
        if (argument == nullptr || argument->type != parameter_types[i]) {
            set_call_error(context, call_expression.arguments[i]->location,
                "selected argument type does not match function parameter type");
            return false;
        }
    }

    MachineCallInfo* call_info = nullptr;
    if (!machine_call_info_init(context->selection->module, return_type,
            parameter_types, signature.parameter_count, !is_direct, &call_info)) {
        set_call_error(context, expression->location,
            "unable to create Machine IR call metadata");
        return false;
    }
    for (std::size_t i = 0U; i < signature.parameter_count; ++i) {
        if (!machine_call_info_set_argument(
                call_info, i, argument_registers[i])) {
            set_call_error(context, expression->location,
                "unable to record Machine IR call argument");
            return false;
        }
    }

    std::uint32_t result_id = 0U;
    if (return_type != MachineType::Void) {
        if (!instruction_selection_create_register(
                context->selection, return_type, &result_id)
            || !machine_call_info_set_result(call_info, result_id)) {
            set_call_error(context, expression->location,
                "unable to create Machine IR call result register");
            return false;
        }
    }

    MachineOperand operands[1]{};
    if (is_direct) operands[0] = machine_operand_symbol(direct_symbol->name);
    else operands[0] = machine_operand_vreg(callee_register);
    MachineInstruction instruction = machine_instruction(
        is_direct ? MachineOpcode::BL : MachineOpcode::BLR, operands, 1U);
    instruction.call_info = call_info;
    if (!machine_block_append_instruction(context->selection->module,
            context->selection->current_block, &instruction)) {
        set_call_error(context, expression->location,
            "unable to append Machine IR call instruction");
        return false;
    }

    *result_virtual_register_id = result_id;
    return true;
}
