#include "instruction_selection_memory.hpp"

#include "arena.hpp"
#include "ast.hpp"
#include "sema_declarations.hpp"
#include "sema_expressions.hpp"
#include "sema_resolution.hpp"
#include "sema_structs.hpp"
#include "sema_symbols.hpp"
#include "sema_types.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>

namespace {

void set_error(
    InstructionSelectionMemoryContext* context,
    InstructionSelectionMemoryErrorKind kind,
    SourceLocation location,
    std::string_view message
) {
    if (context == nullptr
        || context->error.kind != InstructionSelectionMemoryErrorKind::None) return;
    context->error.kind = kind;
    context->error.location = location;
    context->error.message = message;
}

bool grow_bindings(InstructionSelectionMemoryContext* context) {
    if (context->binding_count < context->binding_capacity) return true;
    const std::size_t capacity = context->binding_capacity == 0U
        ? 8U : context->binding_capacity * 2U;
    if (capacity < context->binding_capacity
        || capacity > (std::numeric_limits<std::size_t>::max)()
            / sizeof(InstructionSelectionMemoryBinding)) {
        set_error(context, InstructionSelectionMemoryErrorKind::AllocationFailure,
            SourceLocation{}, "memory binding table capacity overflow");
        return false;
    }
    void* memory = nullptr;
    if (!arena_allocate_array(context->arena, capacity,
            sizeof(InstructionSelectionMemoryBinding),
            alignof(InstructionSelectionMemoryBinding), &memory)) {
        set_error(context, InstructionSelectionMemoryErrorKind::AllocationFailure,
            SourceLocation{}, "unable to grow memory binding table");
        return false;
    }
    auto* entries = static_cast<InstructionSelectionMemoryBinding*>(memory);
    for (std::size_t i = 0U; i < context->binding_count; ++i) {
        entries[i] = context->bindings[i];
    }
    context->bindings = entries;
    context->binding_capacity = capacity;
    return true;
}

const InstructionSelectionMemoryBinding* find_binding(
    const InstructionSelectionMemoryContext* context,
    const SemSymbol* symbol
) {
    if (context == nullptr || symbol == nullptr) return nullptr;
    for (std::size_t i = 0U; i < context->binding_count; ++i) {
        if (context->bindings[i].symbol == symbol) return &context->bindings[i];
    }
    return nullptr;
}

bool type_layout(
    InstructionSelectionMemoryContext* context,
    SemType* type,
    std::uint64_t* size,
    std::uint32_t* alignment,
    SourceLocation location
) {
    if (type == nullptr || size == nullptr || alignment == nullptr) {
        set_error(context, InstructionSelectionMemoryErrorKind::InvalidType,
            location, "cannot determine storage layout for an untyped object");
        return false;
    }
    if (type->kind == SemTypeKind::Pointer) {
        *size = 8U;
        *alignment = 8U;
        return true;
    }
    if (type->kind == SemTypeKind::Struct) {
        SemStructContext* structures = context->expressions->semantic
            ->declarations->structures;
        std::size_t struct_size = 0U;
        std::size_t struct_alignment = 0U;
        SemStructError error{};
        if (structures == nullptr
            || !sema_struct_get_layout(structures, type, &struct_size,
                &struct_alignment, &error)
            || struct_size == 0U
            || struct_size > (std::numeric_limits<std::uint64_t>::max)()
            || struct_alignment > (std::numeric_limits<std::uint32_t>::max)()) {
            set_error(context, InstructionSelectionMemoryErrorKind::LayoutFailure,
                location, "unable to obtain structure storage layout");
            return false;
        }
        *size = static_cast<std::uint64_t>(struct_size);
        *alignment = static_cast<std::uint32_t>(struct_alignment);
        return true;
    }
    if (type->kind != SemTypeKind::Primitive) {
        set_error(context, InstructionSelectionMemoryErrorKind::InvalidType,
            location, "function values cannot have object storage");
        return false;
    }
    switch (type->data.primitive) {
        case PrimitiveType::I8:
        case PrimitiveType::U8:
        case PrimitiveType::Bool: *size = 1U; *alignment = 1U; return true;
        case PrimitiveType::I16:
        case PrimitiveType::U16: *size = 2U; *alignment = 2U; return true;
        case PrimitiveType::I32:
        case PrimitiveType::U32: *size = 4U; *alignment = 4U; return true;
        case PrimitiveType::I64:
        case PrimitiveType::U64: *size = 8U; *alignment = 8U; return true;
        case PrimitiveType::Void: break;
    }
    set_error(context, InstructionSelectionMemoryErrorKind::InvalidType,
        location, "void values cannot have object storage");
    return false;
}

bool emit_lea(
    InstructionSelectionMemoryContext* context,
    MachineOperand base,
    std::int64_t offset,
    SourceLocation location,
    std::uint32_t* result
) {
    if (!instruction_selection_create_register(context->expressions->selection,
            MachineType::Ptr, result)) {
        set_error(context, InstructionSelectionMemoryErrorKind::MachineIRFailure,
            location, "unable to create address virtual register");
        return false;
    }
    const MachineOperand operands[] = {
        machine_operand_vreg(*result), base, machine_operand_immediate(offset)
    };
    if (!instruction_selection_emit(context->expressions->selection,
            MachineOpcode::LEA, operands, 3U)) {
        set_error(context, InstructionSelectionMemoryErrorKind::MachineIRFailure,
            location, "Machine IR rejected address materialization");
        return false;
    }
    return true;
}

bool select_lvalue_address(
    InstructionSelectionMemoryContext* context,
    const Expr* expression,
    std::uint32_t* result
);

bool select_field_address(
    InstructionSelectionMemoryContext* context,
    const Expr* expression,
    std::uint32_t* result
) {
    const Expr* object = expression->data.field_access.object;
    SemType* object_type = sema_expression_type(
        context->expressions->semantic, object);
    if (object_type == nullptr || object_type->kind != SemTypeKind::Struct) {
        set_error(context, InstructionSelectionMemoryErrorKind::InvalidType,
            expression->location, "field access base is not a structure value");
        return false;
    }
    const SemStructField* field = sema_struct_lookup_field(
        context->expressions->semantic->declarations->structures,
        object_type, expression->data.field_access.field_name);
    if (field == nullptr
        || field->offset > static_cast<std::size_t>(
            (std::numeric_limits<std::int64_t>::max)())) {
        set_error(context, InstructionSelectionMemoryErrorKind::LayoutFailure,
            expression->location, "structure field has no valid layout offset");
        return false;
    }
    std::uint32_t object_address = 0U;
    if (!select_lvalue_address(context, object, &object_address)) return false;
    return emit_lea(context,
        machine_operand_vreg(object_address),
        static_cast<std::int64_t>(field->offset), expression->location, result);
}

bool select_lvalue_address(
    InstructionSelectionMemoryContext* context,
    const Expr* expression,
    std::uint32_t* result
) {
    if (context == nullptr || expression == nullptr || result == nullptr) {
        set_error(context, InstructionSelectionMemoryErrorKind::InvalidArgument,
            expression == nullptr ? SourceLocation{} : expression->location,
            "invalid lvalue address request");
        return false;
    }
    if (expression->kind == ExprKind::Identifier) {
        SemSymbol* symbol = sema_resolved_identifier(
            context->expressions->semantic->resolution, expression);
        const InstructionSelectionMemoryBinding* binding = find_binding(context, symbol);
        if (binding == nullptr) {
            if (symbol != nullptr && symbol->kind == SemSymbolKind::Function) {
                return emit_lea(context, machine_operand_symbol(symbol->name),
                    0, expression->location, result);
            }
            set_error(context, InstructionSelectionMemoryErrorKind::MissingStorage,
                expression->location, "identifier has no memory-storage binding");
            return false;
        }
        const MachineOperand base = binding->is_global
            ? machine_operand_symbol(binding->global_name)
            : machine_operand_frame_index(binding->frame_index.id);
        return emit_lea(context, base, 0, expression->location, result);
    }
    if (expression->kind == ExprKind::Unary
        && expression->data.unary.op == TokenKind::Star) {
        return instruction_selection_select_expression(
            context->expressions, expression->data.unary.operand, result);
    }
    if (expression->kind == ExprKind::FieldAccess) {
        return select_field_address(context, expression, result);
    }
    set_error(context, InstructionSelectionMemoryErrorKind::InvalidLvalue,
        expression->location, "expression cannot be used as a memory lvalue");
    return false;
}

MachineOpcode load_opcode(MachineType type) {
    switch (type) {
        case MachineType::I8: return MachineOpcode::LDRSB;
        case MachineType::U8:
        case MachineType::Bool: return MachineOpcode::LDRB;
        case MachineType::I16: return MachineOpcode::LDRSH;
        case MachineType::U16: return MachineOpcode::LDRH;
        case MachineType::I32:
        case MachineType::U32:
        case MachineType::I64:
        case MachineType::U64:
        case MachineType::Ptr: return MachineOpcode::LDR;
        case MachineType::Void: return MachineOpcode::RET;
    }
    return MachineOpcode::RET;
}

MachineOpcode store_opcode(MachineType type) {
    switch (type) {
        case MachineType::I8:
        case MachineType::U8:
        case MachineType::Bool: return MachineOpcode::STRB;
        case MachineType::I16:
        case MachineType::U16: return MachineOpcode::STRH;
        case MachineType::I32:
        case MachineType::U32:
        case MachineType::I64:
        case MachineType::U64:
        case MachineType::Ptr: return MachineOpcode::STR;
        case MachineType::Void: return MachineOpcode::RET;
    }
    return MachineOpcode::RET;
}

bool load_from_address(
    InstructionSelectionMemoryContext* context,
    const Expr* expression,
    std::uint32_t address,
    std::int64_t offset,
    std::uint32_t* result
) {
    SemType* semantic_type = sema_expression_type(
        context->expressions->semantic, expression);
    MachineType type = MachineType::Void;
    if (semantic_type == nullptr || !machine_type_from_semantic(semantic_type, &type)
        || type == MachineType::Void || semantic_type->kind == SemTypeKind::Struct
        || semantic_type->kind == SemTypeKind::Function) {
        set_error(context, InstructionSelectionMemoryErrorKind::UnsupportedAggregate,
            expression->location,
            "aggregate and function values cannot be loaded into scalar virtual registers");
        return false;
    }
    if (!instruction_selection_create_register(context->expressions->selection,
            type, result)) {
        set_error(context, InstructionSelectionMemoryErrorKind::MachineIRFailure,
            expression->location, "unable to create load result register");
        return false;
    }
    const MachineOperand operands[] = {
        machine_operand_vreg(*result),
        machine_operand_memory(machine_register_vreg(address),
            MachineMemoryOffsetKind::Immediate, offset, MachineRegisterOperand{},
            MachineAddressingMode::Offset)
    };
    if (!instruction_selection_emit(context->expressions->selection,
            load_opcode(type), operands, 2U)) {
        set_error(context, InstructionSelectionMemoryErrorKind::MachineIRFailure,
            expression->location, "Machine IR rejected a selected load");
        return false;
    }
    return true;
}

bool store_to_address(
    InstructionSelectionMemoryContext* context,
    const Expr* target,
    std::uint32_t address,
    std::uint32_t value
) {
    SemType* semantic_type = sema_expression_type(
        context->expressions->semantic, target);
    MachineType type = MachineType::Void;
    if (semantic_type == nullptr || !machine_type_from_semantic(semantic_type, &type)
        || type == MachineType::Void || semantic_type->kind == SemTypeKind::Struct
        || semantic_type->kind == SemTypeKind::Function) {
        set_error(context, InstructionSelectionMemoryErrorKind::UnsupportedAggregate,
            target->location, "aggregate assignment requires aggregate-copy lowering");
        return false;
    }
    const MachineOperand operands[] = {
        machine_operand_vreg(value),
        machine_operand_memory(machine_register_vreg(address),
            MachineMemoryOffsetKind::None, 0, MachineRegisterOperand{},
            MachineAddressingMode::Offset)
    };
    if (!instruction_selection_emit(context->expressions->selection,
            store_opcode(type), operands, 2U)) {
        set_error(context, InstructionSelectionMemoryErrorKind::MachineIRFailure,
            target->location, "Machine IR rejected a selected store");
        return false;
    }
    return true;
}

} // namespace

bool instruction_selection_memory_init(
    InstructionSelectionMemoryContext* context,
    Arena* arena,
    InstructionSelectionExpressionContext* expressions
) {
    if (context == nullptr || arena == nullptr || expressions == nullptr
        || expressions->arena != arena || expressions->selection == nullptr
        || expressions->semantic == nullptr || expressions->selection->arena != arena) {
        return false;
    }
    context->arena = arena;
    context->expressions = expressions;
    context->bindings = nullptr;
    context->binding_count = 0U;
    context->binding_capacity = 0U;
    context->error.kind = InstructionSelectionMemoryErrorKind::None;
    context->error.location = SourceLocation{};
    context->error.message = {};
    expressions->memory = context;
    return true;
}

bool instruction_selection_memory_bind_stack_symbol(
    InstructionSelectionMemoryContext* context,
    const SemSymbol* symbol,
    bool has_initial_value,
    std::uint32_t initial_virtual_register_id,
    MachineFrameIndex* result
) {
    if (context == nullptr || symbol == nullptr || result == nullptr
        || context->expressions->selection->current_function == nullptr
        || symbol->kind == SemSymbolKind::GlobalVariable
        || symbol->kind == SemSymbolKind::Function) {
        set_error(context, InstructionSelectionMemoryErrorKind::InvalidArgument,
            symbol == nullptr ? SourceLocation{} : symbol->location,
            "invalid stack-symbol binding request");
        return false;
    }
    if (find_binding(context, symbol) != nullptr) {
        set_error(context, InstructionSelectionMemoryErrorKind::InvalidArgument,
            symbol->location, "semantic symbol already has a memory binding");
        return false;
    }
    std::uint64_t size = 0U;
    std::uint32_t alignment = 0U;
    if (!type_layout(context, symbol->type, &size, &alignment, symbol->location)) {
        return false;
    }
    if (!grow_bindings(context)
        || !instruction_selection_add_stack_object(context->expressions->selection,
            size, alignment, symbol->type->kind == SemTypeKind::Struct
                ? MachineStackObjectKind::Structure : MachineStackObjectKind::Local,
            result)) {
        set_error(context, InstructionSelectionMemoryErrorKind::MachineIRFailure,
            symbol->location, "unable to allocate stack storage for semantic symbol");
        return false;
    }
    InstructionSelectionMemoryBinding binding{};
    binding.symbol = symbol;
    binding.is_global = false;
    binding.frame_index = *result;
    binding.global_name = {};
    context->bindings[context->binding_count++] = binding;
    if (has_initial_value) {
        MachineVirtualRegister* initial = machine_function_get_virtual_register(
            context->expressions->selection->current_function,
            initial_virtual_register_id);
        MachineType type = MachineType::Void;
        if (initial == nullptr || !machine_type_from_semantic(symbol->type, &type)
            || initial->type != type || symbol->type->kind == SemTypeKind::Struct) {
            set_error(context, InstructionSelectionMemoryErrorKind::InvalidType,
                symbol->location, "initial value does not match scalar stack object type");
            return false;
        }
        const MachineOperand operands[] = {
            machine_operand_vreg(initial_virtual_register_id),
            machine_operand_memory_frame_index(result->id,
                MachineMemoryOffsetKind::None, 0, MachineRegisterOperand{},
                MachineAddressingMode::Offset)
        };
        if (!instruction_selection_emit(context->expressions->selection,
                store_opcode(type), operands, 2U)) {
            set_error(context, InstructionSelectionMemoryErrorKind::MachineIRFailure,
                symbol->location, "unable to initialize stack object");
            return false;
        }
    }
    return true;
}

bool instruction_selection_memory_has_symbol_binding(
    const InstructionSelectionMemoryContext* context,
    const SemSymbol* symbol
) {
    return find_binding(context, symbol) != nullptr;
}

bool instruction_selection_memory_bind_global_symbol(
    InstructionSelectionMemoryContext* context,
    const SemSymbol* symbol,
    std::string_view global_name
) {
    if (context == nullptr || symbol == nullptr || global_name.empty()
        || symbol->kind != SemSymbolKind::GlobalVariable) {
        set_error(context, InstructionSelectionMemoryErrorKind::InvalidArgument,
            symbol == nullptr ? SourceLocation{} : symbol->location,
            "invalid global-symbol memory binding");
        return false;
    }
    if (find_binding(context, symbol) != nullptr || !grow_bindings(context)) {
        set_error(context, InstructionSelectionMemoryErrorKind::InvalidArgument,
            symbol->location, "global symbol already has a memory binding");
        return false;
    }
    InstructionSelectionMemoryBinding binding{};
    binding.symbol = symbol;
    binding.is_global = true;
    binding.frame_index = MachineFrameIndex{};
    binding.global_name = global_name;
    context->bindings[context->binding_count++] = binding;
    return true;
}

bool instruction_selection_memory_select_expression(
    InstructionSelectionMemoryContext* context,
    const Expr* expression,
    std::uint32_t* result_virtual_register_id
) {
    if (context == nullptr || expression == nullptr || result_virtual_register_id == nullptr) {
        set_error(context, InstructionSelectionMemoryErrorKind::InvalidArgument,
            expression == nullptr ? SourceLocation{} : expression->location,
            "invalid memory-expression selection arguments");
        return false;
    }
    if (expression->kind == ExprKind::Identifier) {
        SemSymbol* symbol = sema_resolved_identifier(
            context->expressions->semantic->resolution, expression);
        if (symbol == nullptr || find_binding(context, symbol) == nullptr) {
            set_error(context, InstructionSelectionMemoryErrorKind::MissingStorage,
                expression->location, "identifier has no selected value or memory binding");
            return false;
        }
        std::uint32_t address = 0U;
        if (!select_lvalue_address(context, expression, &address)) return false;
        return load_from_address(context, expression, address, 0,
            result_virtual_register_id);
    }
    if (expression->kind == ExprKind::Unary
        && expression->data.unary.op == TokenKind::Ampersand) {
        return select_lvalue_address(context, expression->data.unary.operand,
            result_virtual_register_id);
    }
    if (expression->kind == ExprKind::Unary
        && expression->data.unary.op == TokenKind::Star) {
        std::uint32_t address = 0U;
        if (!instruction_selection_select_expression(context->expressions,
                expression->data.unary.operand, &address)) return false;
        return load_from_address(context, expression, address, 0,
            result_virtual_register_id);
    }
    if (expression->kind == ExprKind::FieldAccess) {
        std::uint32_t address = 0U;
        if (!select_field_address(context, expression, &address)) return false;
        return load_from_address(context, expression, address, 0,
            result_virtual_register_id);
    }
    if (expression->kind == ExprKind::Assignment) {
        std::uint32_t address = 0U;
        std::uint32_t value = 0U;
        if (!select_lvalue_address(context, expression->data.assignment.target,
                &address)
            || !instruction_selection_select_expression(context->expressions,
                expression->data.assignment.value, &value)
            || !store_to_address(context, expression->data.assignment.target,
                address, value)) return false;
        *result_virtual_register_id = value;
        return true;
    }
    set_error(context, InstructionSelectionMemoryErrorKind::InvalidArgument,
        expression->location, "expression is not handled by memory selection");
    return false;
}

const InstructionSelectionMemoryError* instruction_selection_memory_error(
    const InstructionSelectionMemoryContext* context
) {
    if (context == nullptr
        || context->error.kind == InstructionSelectionMemoryErrorKind::None) return nullptr;
    return &context->error;
}
