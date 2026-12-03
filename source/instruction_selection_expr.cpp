#include "instruction_selection_expr.hpp"
#include "instruction_selection_calls.hpp"
#include "instruction_selection_calls.hpp"
#include "instruction_selection_memory.hpp"

#include "arena.hpp"
#include "ast.hpp"
#include "sema_declarations.hpp"
#include "sema_resolution.hpp"
#include "sema_structs.hpp"
#include "sema_symbols.hpp"
#include "sema_types.hpp"

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string_view>

namespace {

void set_error(
    InstructionSelectionExpressionContext* context,
    InstructionSelectionExpressionErrorKind kind,
    SourceLocation location,
    std::string_view message
) {
    if (context == nullptr
        || context->error.kind != InstructionSelectionExpressionErrorKind::None) {
        return;
    }
    context->error.kind = kind;
    context->error.location = location;
    context->error.message = message;
}

bool grow_symbols(InstructionSelectionExpressionContext* context) {
    if (context->symbol_count < context->symbol_capacity) {
        return true;
    }
    const std::size_t new_capacity = context->symbol_capacity == 0U
        ? 8U : context->symbol_capacity * 2U;
    if (new_capacity < context->symbol_capacity
        || new_capacity > (std::numeric_limits<std::size_t>::max)()
            / sizeof(InstructionSelectionSymbolValue)) {
        set_error(context, InstructionSelectionExpressionErrorKind::AllocationFailure,
            SourceLocation{}, "symbol-value table capacity overflow");
        return false;
    }
    void* memory = nullptr;
    if (!arena_allocate_array(context->arena, new_capacity,
            sizeof(InstructionSelectionSymbolValue),
            alignof(InstructionSelectionSymbolValue), &memory)) {
        set_error(context, InstructionSelectionExpressionErrorKind::AllocationFailure,
            SourceLocation{}, "unable to grow symbol-value table");
        return false;
    }
    auto* entries = static_cast<InstructionSelectionSymbolValue*>(memory);
    for (std::size_t i = 0U; i < context->symbol_count; ++i) {
        entries[i] = context->symbols[i];
    }
    context->symbols = entries;
    context->symbol_capacity = new_capacity;
    return true;
}

bool create_register(
    InstructionSelectionExpressionContext* context,
    MachineType type,
    std::uint32_t* result
) {
    if (!instruction_selection_create_register(context->selection, type, result)) {
        set_error(context, InstructionSelectionExpressionErrorKind::MachineIRFailure,
            SourceLocation{}, "unable to create expression virtual register");
        return false;
    }
    return true;
}

bool emit(
    InstructionSelectionExpressionContext* context,
    MachineOpcode opcode,
    const MachineOperand* operands,
    std::uint8_t operand_count,
    SourceLocation location
) {
    if (!instruction_selection_emit(context->selection, opcode, operands,
            operand_count)) {
        set_error(context, InstructionSelectionExpressionErrorKind::MachineIRFailure,
            location, "Machine IR rejected a selected expression instruction");
        return false;
    }
    return true;
}

bool emit_condition_instruction(
    InstructionSelectionExpressionContext* context,
    MachineOpcode opcode,
    MachineCondition condition,
    const MachineOperand* operands,
    std::uint8_t operand_count,
    SourceLocation location
) {
    if (context->selection->current_block == nullptr) {
        set_error(context, InstructionSelectionExpressionErrorKind::MachineIRFailure,
            location, "no active block for condition instruction");
        return false;
    }
    const MachineInstruction instruction = [&]() {
        MachineInstruction value = machine_instruction(opcode, operands, operand_count);
        value.condition = condition;
        return value;
    }();
    if (!machine_block_append_instruction(context->selection->module,
            context->selection->current_block, &instruction)) {
        set_error(context, InstructionSelectionExpressionErrorKind::MachineIRFailure,
            location, "Machine IR rejected a condition instruction");
        return false;
    }
    return true;
}

bool emit_constant_bits(
    InstructionSelectionExpressionContext* context,
    MachineType type,
    std::uint64_t bits,
    SourceLocation location,
    std::uint32_t* result
) {
    if (!create_register(context, type, result)) {
        return false;
    }
    const MachineOperand first[] = {
        machine_operand_vreg(*result),
        machine_operand_immediate(static_cast<std::int64_t>(bits & UINT64_C(0xffff)))
    };
    if (!emit(context, MachineOpcode::MOVZ, first, 2U, location)) {
        return false;
    }
    const std::uint8_t width = machine_type_width(type);
    for (std::uint8_t shift = 16U; shift < width; shift = static_cast<std::uint8_t>(shift + 16U)) {
        const std::uint64_t chunk = (bits >> shift) & UINT64_C(0xffff);
        if (chunk == 0U) {
            continue;
        }
        const MachineOperand next[] = {
            machine_operand_vreg(*result),
            machine_operand_immediate(static_cast<std::int64_t>(chunk)),
            machine_operand_immediate(static_cast<std::int64_t>(shift))
        };
        if (!emit(context, MachineOpcode::MOVK, next, 3U, location)) {
            return false;
        }
    }
    return true;
}

bool parse_integer(std::string_view text, std::uint64_t* result) {
    if (text.empty() || result == nullptr) {
        return false;
    }
    std::uint64_t value = 0U;
    const char* const first = text.data();
    const char* const last = first + text.size();
    const auto parsed = std::from_chars(first, last, value, 10);
    if (parsed.ec != std::errc{} || parsed.ptr != last) {
        return false;
    }
    *result = value;
    return true;
}

bool select_expression_internal(
    InstructionSelectionExpressionContext* context,
    const Expr* expression,
    std::uint32_t* result
);

bool select_integer_literal(
    InstructionSelectionExpressionContext* context,
    const Expr* expression,
    bool negative,
    std::uint32_t* result
) {
    SemType* semantic_type = sema_expression_type(context->semantic, expression);
    MachineType machine_type = MachineType::Void;
    if (semantic_type == nullptr
        || !machine_type_from_semantic(semantic_type, &machine_type)
        || !machine_type_is_integer(machine_type)) {
        set_error(context, InstructionSelectionExpressionErrorKind::NoSemanticType,
            expression->location, "integer literal has no integer semantic type");
        return false;
    }
    std::uint64_t magnitude = 0U;
    if (!parse_integer(expression->data.integer_literal.text, &magnitude)) {
        set_error(context, InstructionSelectionExpressionErrorKind::InvalidLiteral,
            expression->location, "integer literal cannot be parsed as an unsigned magnitude");
        return false;
    }
    const std::uint8_t width = machine_type_width(machine_type);
    std::uint64_t bits = negative ? UINT64_C(0) - magnitude : magnitude;
    if (width < 64U) {
        const std::uint64_t mask = (UINT64_C(1) << width) - UINT64_C(1);
        bits &= mask;
    }
    return emit_constant_bits(context, machine_type, bits,
        expression->location, result);
}

bool select_logical_not(
    InstructionSelectionExpressionContext* context,
    const Expr* expression,
    std::uint32_t input,
    std::uint32_t* result
) {
    MachineBasicBlock* true_block = nullptr;
    MachineBasicBlock* false_block = nullptr;
    MachineBasicBlock* merge_block = nullptr;
    if (!instruction_selection_create_block(context->selection, "not.true", &true_block)
        || !instruction_selection_create_block(context->selection, "not.false", &false_block)
        || !instruction_selection_create_block(context->selection, "not.merge", &merge_block)) {
        set_error(context, InstructionSelectionExpressionErrorKind::MachineIRFailure,
            expression->location, "unable to create logical-not basic blocks");
        return false;
    }
    MachineFrameIndex frame_index{};
    if (!instruction_selection_add_stack_object(context->selection, 4U, 4U,
            MachineStackObjectKind::Temporary, &frame_index)) {
        set_error(context, InstructionSelectionExpressionErrorKind::MachineIRFailure,
            expression->location, "unable to allocate logical-not result temporary");
        return false;
    }
    const MachineOperand branch[] = {
        machine_operand_vreg(input), machine_operand_block(true_block->id)
    };
    if (!instruction_selection_terminate(context->selection, MachineOpcode::CBZ,
            branch, 2U)
        || !instruction_selection_add_successor(context->selection, true_block->id)
        || !instruction_selection_add_successor(context->selection, false_block->id)) {
        set_error(context, InstructionSelectionExpressionErrorKind::MachineIRFailure,
            expression->location, "unable to emit logical-not branch");
        return false;
    }
    if (!instruction_selection_set_insert_point(context->selection, true_block)) {
        set_error(context, InstructionSelectionExpressionErrorKind::MachineIRFailure,
            expression->location, "unable to select logical-not true block");
        return false;
    }
    std::uint32_t true_value = 0U;
    if (!emit_constant_bits(context, MachineType::Bool, 1U,
            expression->location, &true_value)) return false;
    const MachineOperand true_store[] = {
        machine_operand_vreg(true_value),
        machine_operand_memory_frame_index(frame_index.id,
            MachineMemoryOffsetKind::None, 0, MachineRegisterOperand{},
            MachineAddressingMode::Offset)
    };
    const MachineOperand true_branch[] = {machine_operand_block(merge_block->id)};
    if (!emit(context, MachineOpcode::STR, true_store, 2U, expression->location)
        || !instruction_selection_terminate(context->selection, MachineOpcode::B,
            true_branch, 1U)
        || !instruction_selection_add_successor(context->selection, merge_block->id)) {
        return false;
    }
    if (!instruction_selection_set_insert_point(context->selection, false_block)) {
        set_error(context, InstructionSelectionExpressionErrorKind::MachineIRFailure,
            expression->location, "unable to select logical-not false block");
        return false;
    }
    std::uint32_t false_value = 0U;
    if (!emit_constant_bits(context, MachineType::Bool, 0U,
            expression->location, &false_value)) return false;
    const MachineOperand false_store[] = {
        machine_operand_vreg(false_value),
        machine_operand_memory_frame_index(frame_index.id,
            MachineMemoryOffsetKind::None, 0, MachineRegisterOperand{},
            MachineAddressingMode::Offset)
    };
    const MachineOperand false_branch[] = {machine_operand_block(merge_block->id)};
    if (!emit(context, MachineOpcode::STR, false_store, 2U, expression->location)
        || !instruction_selection_terminate(context->selection, MachineOpcode::B,
            false_branch, 1U)
        || !instruction_selection_add_successor(context->selection, merge_block->id)) {
        return false;
    }
    if (!instruction_selection_set_insert_point(context->selection, merge_block)
        || !create_register(context, MachineType::Bool, result)) {
        set_error(context, InstructionSelectionExpressionErrorKind::MachineIRFailure,
            expression->location, "unable to select logical-not merge block");
        return false;
    }
    const MachineOperand load[] = {
        machine_operand_vreg(*result),
        machine_operand_memory_frame_index(frame_index.id,
            MachineMemoryOffsetKind::None, 0, MachineRegisterOperand{},
            MachineAddressingMode::Offset)
    };
    return emit(context, MachineOpcode::LDR, load, 2U, expression->location);
}

bool select_logical_binary(
    InstructionSelectionExpressionContext* context,
    const Expr* expression,
    std::uint32_t* result
) {
    std::uint32_t left = 0U;
    if (!select_expression_internal(context, expression->data.binary.left, &left)) {
        return false;
    }
    MachineBasicBlock* short_block = nullptr;
    MachineBasicBlock* right_block = nullptr;
    MachineBasicBlock* merge_block = nullptr;
    if (!instruction_selection_create_block(context->selection, "logic.short", &short_block)
        || !instruction_selection_create_block(context->selection, "logic.rhs", &right_block)
        || !instruction_selection_create_block(context->selection, "logic.merge", &merge_block)) {
        set_error(context, InstructionSelectionExpressionErrorKind::MachineIRFailure,
            expression->location, "unable to create short-circuit basic blocks");
        return false;
    }
    MachineFrameIndex frame_index{};
    if (!instruction_selection_add_stack_object(context->selection, 4U, 4U,
            MachineStackObjectKind::Temporary, &frame_index)) {
        set_error(context, InstructionSelectionExpressionErrorKind::MachineIRFailure,
            expression->location, "unable to allocate short-circuit result temporary");
        return false;
    }
    const bool is_and = expression->data.binary.op == TokenKind::LogicalAnd;
    const MachineOperand branch_operands[] = {
        machine_operand_vreg(left), machine_operand_block(short_block->id)
    };
    if (!instruction_selection_terminate(context->selection,
            is_and ? MachineOpcode::CBZ : MachineOpcode::CBNZ,
            branch_operands, 2U)
        || !instruction_selection_add_successor(context->selection, short_block->id)
        || !instruction_selection_add_successor(context->selection, right_block->id)) {
        set_error(context, InstructionSelectionExpressionErrorKind::MachineIRFailure,
            expression->location, "unable to emit short-circuit branch");
        return false;
    }

    if (!instruction_selection_set_insert_point(context->selection, short_block)) {
        set_error(context, InstructionSelectionExpressionErrorKind::MachineIRFailure,
            expression->location, "unable to select short-circuit block");
        return false;
    }
    std::uint32_t short_value = 0U;
    if (!emit_constant_bits(context, MachineType::Bool,
            is_and ? 0U : 1U, expression->location, &short_value)) {
        return false;
    }
    const MachineOperand short_store[] = {
        machine_operand_vreg(short_value),
        machine_operand_memory_frame_index(frame_index.id,
            MachineMemoryOffsetKind::None, 0, MachineRegisterOperand{},
            MachineAddressingMode::Offset)
    };
    const MachineOperand short_branch[] = {machine_operand_block(merge_block->id)};
    if (!emit(context, MachineOpcode::STR, short_store, 2U, expression->location)
        || !instruction_selection_terminate(context->selection, MachineOpcode::B,
            short_branch, 1U)
        || !instruction_selection_add_successor(context->selection, merge_block->id)) {
        return false;
    }

    if (!instruction_selection_set_insert_point(context->selection, right_block)) {
        set_error(context, InstructionSelectionExpressionErrorKind::MachineIRFailure,
            expression->location, "unable to select logical RHS block");
        return false;
    }
    std::uint32_t right = 0U;
    if (!select_expression_internal(context, expression->data.binary.right, &right)) {
        return false;
    }
    const MachineOperand right_store[] = {
        machine_operand_vreg(right),
        machine_operand_memory_frame_index(frame_index.id,
            MachineMemoryOffsetKind::None, 0, MachineRegisterOperand{},
            MachineAddressingMode::Offset)
    };
    const MachineOperand right_branch[] = {machine_operand_block(merge_block->id)};
    if (!emit(context, MachineOpcode::STR, right_store, 2U, expression->location)
        || !instruction_selection_terminate(context->selection, MachineOpcode::B,
            right_branch, 1U)
        || !instruction_selection_add_successor(context->selection, merge_block->id)) {
        return false;
    }

    if (!instruction_selection_set_insert_point(context->selection, merge_block)
        || !create_register(context, MachineType::Bool, result)) {
        set_error(context, InstructionSelectionExpressionErrorKind::MachineIRFailure,
            expression->location, "unable to select logical merge block");
        return false;
    }
    const MachineOperand load[] = {
        machine_operand_vreg(*result),
        machine_operand_memory_frame_index(frame_index.id,
            MachineMemoryOffsetKind::None, 0, MachineRegisterOperand{},
            MachineAddressingMode::Offset)
    };
    return emit(context, MachineOpcode::LDR, load, 2U, expression->location);
}

MachineCondition comparison_condition(TokenKind op, bool is_signed) {
    switch (op) {
        case TokenKind::EqualEqual: return MachineCondition::EQ;
        case TokenKind::BangEqual: return MachineCondition::NE;
        case TokenKind::Less: return is_signed ? MachineCondition::LT : MachineCondition::LO;
        case TokenKind::LessEqual: return is_signed ? MachineCondition::LE : MachineCondition::LS;
        case TokenKind::Greater: return is_signed ? MachineCondition::GT : MachineCondition::HI;
        case TokenKind::GreaterEqual: return is_signed ? MachineCondition::GE : MachineCondition::HS;
        default: return MachineCondition::EQ;
    }
}

bool select_binary(
    InstructionSelectionExpressionContext* context,
    const Expr* expression,
    std::uint32_t* result
) {
    const TokenKind op = expression->data.binary.op;
    if (op == TokenKind::LogicalAnd || op == TokenKind::LogicalOr) {
        return select_logical_binary(context, expression, result);
    }
    std::uint32_t left = 0U;
    std::uint32_t right = 0U;
    if (!select_expression_internal(context, expression->data.binary.left, &left)
        || !select_expression_internal(context, expression->data.binary.right, &right)) {
        return false;
    }
    SemType* result_semantic_type = sema_expression_type(context->semantic, expression);
    SemType* left_semantic_type = sema_expression_type(
        context->semantic, expression->data.binary.left);
    MachineType result_type = MachineType::Void;
    MachineType left_type = MachineType::Void;
    if (result_semantic_type == nullptr || left_semantic_type == nullptr
        || !machine_type_from_semantic(result_semantic_type, &result_type)
        || !machine_type_from_semantic(left_semantic_type, &left_type)) {
        set_error(context, InstructionSelectionExpressionErrorKind::NoSemanticType,
            expression->location, "binary expression is missing semantic type information");
        return false;
    }
    if (op == TokenKind::EqualEqual || op == TokenKind::BangEqual
        || op == TokenKind::Less || op == TokenKind::LessEqual
        || op == TokenKind::Greater || op == TokenKind::GreaterEqual) {
        if (!create_register(context, MachineType::Bool, result)) {
            return false;
        }
        const MachineOperand compare[] = {
            machine_operand_vreg(left), machine_operand_vreg(right)
        };
        if (!emit(context, MachineOpcode::CMP, compare, 2U, expression->location)) {
            return false;
        }
        const MachineOperand set[] = {machine_operand_vreg(*result)};
        return emit_condition_instruction(context, MachineOpcode::CSET,
            comparison_condition(op, machine_type_is_signed(left_type)),
            set, 1U, expression->location);
    }
    if (!create_register(context, result_type, result)) {
        return false;
    }
    MachineOpcode opcode = MachineOpcode::ADD;
    switch (op) {
        case TokenKind::Plus: opcode = MachineOpcode::ADD; break;
        case TokenKind::Minus: opcode = MachineOpcode::SUB; break;
        case TokenKind::Star: opcode = MachineOpcode::MUL; break;
        case TokenKind::Slash:
            opcode = machine_type_is_signed(left_type)
                ? MachineOpcode::SDIV : MachineOpcode::UDIV;
            break;
        case TokenKind::Percent: {
            std::uint32_t quotient = 0U;
            if (!create_register(context, result_type, &quotient)) return false;
            const MachineOperand divide[] = {
                machine_operand_vreg(quotient), machine_operand_vreg(left),
                machine_operand_vreg(right)
            };
            if (!emit(context, machine_type_is_signed(left_type)
                    ? MachineOpcode::SDIV : MachineOpcode::UDIV,
                    divide, 3U, expression->location)) return false;
            const MachineOperand remainder[] = {
                machine_operand_vreg(*result), machine_operand_vreg(quotient),
                machine_operand_vreg(right), machine_operand_vreg(left)
            };
            return emit(context, MachineOpcode::MSUB, remainder, 4U,
                expression->location);
        }
        case TokenKind::Ampersand: opcode = MachineOpcode::AND; break;
        case TokenKind::Pipe: opcode = MachineOpcode::ORR; break;
        case TokenKind::Caret: opcode = MachineOpcode::EOR; break;
        case TokenKind::ShiftLeft: opcode = MachineOpcode::LSL; break;
        case TokenKind::ShiftRight:
            opcode = machine_type_is_signed(left_type)
                ? MachineOpcode::ASR : MachineOpcode::LSR;
            break;
        default:
            set_error(context, InstructionSelectionExpressionErrorKind::UnsupportedExpression,
                expression->location, "binary operator has no expression-selection rule");
            return false;
    }
    const MachineOperand operands[] = {
        machine_operand_vreg(*result), machine_operand_vreg(left),
        machine_operand_vreg(right)
    };
    return emit(context, opcode, operands, 3U, expression->location);
}

bool select_sizeof(
    InstructionSelectionExpressionContext* context,
    const Expr* expression,
    std::uint32_t* result
) {
    SemType* measured = nullptr;
    SemTypeError type_error{};
    if (context->semantic->declarations == nullptr
        || !sema_type_resolve(context->semantic->declarations->types,
            expression->data.sizeof_expr.type, &measured, &type_error)
        || measured == nullptr) {
        set_error(context, InstructionSelectionExpressionErrorKind::InvalidSizeofType,
            expression->location, "sizeof type could not be resolved");
        return false;
    }
    std::size_t size = 0U;
    if (measured->kind == SemTypeKind::Pointer) {
        size = 8U;
    } else if (measured->kind == SemTypeKind::Primitive) {
        switch (measured->data.primitive) {
            case PrimitiveType::I8:
            case PrimitiveType::U8:
            case PrimitiveType::Bool: size = 1U; break;
            case PrimitiveType::I16:
            case PrimitiveType::U16: size = 2U; break;
            case PrimitiveType::I32:
            case PrimitiveType::U32: size = 4U; break;
            case PrimitiveType::I64:
            case PrimitiveType::U64: size = 8U; break;
            case PrimitiveType::Void:
                set_error(context, InstructionSelectionExpressionErrorKind::InvalidSizeofType,
                    expression->location, "sizeof(void) is invalid");
                return false;
        }
    } else if (measured->kind == SemTypeKind::Struct) {
        const SemStructLayout* layout = sema_struct_lookup(
            context->semantic->declarations->structures, measured);
        if (layout == nullptr || !layout->defined) {
            set_error(context, InstructionSelectionExpressionErrorKind::InvalidSizeofType,
                expression->location, "sizeof structure has no completed layout");
            return false;
        }
        size = layout->size;
    } else {
        set_error(context, InstructionSelectionExpressionErrorKind::InvalidSizeofType,
            expression->location, "sizeof function type is unsupported");
        return false;
    }
    return emit_constant_bits(context, MachineType::U64,
        static_cast<std::uint64_t>(size), expression->location, result);
}

bool select_expression_internal(
    InstructionSelectionExpressionContext* context,
    const Expr* expression,
    std::uint32_t* result
) {
    if (context == nullptr || expression == nullptr || result == nullptr) {
        set_error(context, InstructionSelectionExpressionErrorKind::InvalidArgument,
            expression == nullptr ? SourceLocation{} : expression->location,
            "invalid expression-selection arguments");
        return false;
    }
    if (instruction_selection_get_value(context->selection, expression, result)) {
        return true;
    }
    SemType* semantic_type = sema_expression_type(context->semantic, expression);
    if (semantic_type == nullptr) {
        set_error(context, InstructionSelectionExpressionErrorKind::NoSemanticType,
            expression->location, "expression has no semantic type annotation");
        return false;
    }
    MachineType machine_type = MachineType::Void;
    if (!machine_type_from_semantic(semantic_type, &machine_type)
        || (machine_type == MachineType::Void && expression->kind != ExprKind::Call)) {
        set_error(context, InstructionSelectionExpressionErrorKind::UnsupportedExpression,
            expression->location, "expression type cannot be represented by a scalar virtual register");
        return false;
    }
    switch (expression->kind) {
        case ExprKind::IntegerLiteral:
            if (!select_integer_literal(context, expression, false, result)) return false;
            break;
        case ExprKind::BooleanLiteral:
            if (!emit_constant_bits(context, MachineType::Bool,
                    expression->data.boolean_literal.value ? 1U : 0U,
                    expression->location, result)) return false;
            break;
        case ExprKind::Identifier: {
            SemSymbol* symbol = sema_resolved_identifier(
                context->semantic->resolution, expression);
            if (symbol == nullptr) {
                set_error(context, InstructionSelectionExpressionErrorKind::MissingSymbolValue,
                    expression->location, "identifier has no resolved semantic symbol");
                return false;
            }
            if (context->memory != nullptr
                && instruction_selection_memory_has_symbol_binding(context->memory, symbol)) {
                if (!instruction_selection_memory_select_expression(
                        context->memory, expression, result)) return false;
                break;
            }
            bool found = false;
            for (std::size_t i = 0U; i < context->symbol_count; ++i) {
                if (context->symbols[i].symbol == symbol) {
                    *result = context->symbols[i].virtual_register_id;
                    found = true;
                    break;
                }
            }
            if (!found && context->memory != nullptr) {
                if (!instruction_selection_memory_select_expression(
                        context->memory, expression, result)) return false;
                break;
            }
            if (!found) {
                set_error(context, InstructionSelectionExpressionErrorKind::MissingSymbolValue,
                    expression->location, "identifier symbol has no selected value or memory binding");
                return false;
            }
            break;
        }
        case ExprKind::Unary: {
            const TokenKind op = expression->data.unary.op;
            const Expr* operand = expression->data.unary.operand;
            if ((op == TokenKind::Ampersand || op == TokenKind::Star)
                && context->memory != nullptr) {
                if (!instruction_selection_memory_select_expression(
                        context->memory, expression, result)) return false;
                break;
            }
            if (op == TokenKind::Minus && operand != nullptr
                && operand->kind == ExprKind::IntegerLiteral) {
                if (!select_integer_literal(context, operand, true, result)) return false;
                break;
            }
            std::uint32_t operand_register = 0U;
            if (!select_expression_internal(context, operand, &operand_register)) return false;
            if (op == TokenKind::Plus) {
                *result = operand_register;
                break;
            }
            if (op == TokenKind::Minus || op == TokenKind::Tilde) {
                if (!create_register(context, machine_type, result)) return false;
                const MachineOperand operands[] = {
                    machine_operand_vreg(*result), machine_operand_vreg(operand_register)
                };
                if (!emit(context, op == TokenKind::Minus
                        ? MachineOpcode::NEG : MachineOpcode::MVN,
                        operands, 2U, expression->location)) return false;
                break;
            }
            if (op == TokenKind::Bang) {
                if (!select_logical_not(context, expression, operand_register, result)) {
                    return false;
                }
                break;
            }
            set_error(context, InstructionSelectionExpressionErrorKind::UnsupportedExpression,
                expression->location, "address-of and dereference are selected in the memory stage");
            return false;
        }
        case ExprKind::Binary:
            if (!select_binary(context, expression, result)) return false;
            break;
        case ExprKind::Cast: {
            std::uint32_t operand_register = 0U;
            if (!select_expression_internal(context, expression->data.cast.operand,
                    &operand_register)) return false;
            SemType* operand_type = sema_expression_type(
                context->semantic, expression->data.cast.operand);
            MachineType operand_machine_type = MachineType::Void;
            if (operand_type == nullptr
                || !machine_type_from_semantic(operand_type, &operand_machine_type)) {
                set_error(context, InstructionSelectionExpressionErrorKind::NoSemanticType,
                    expression->location, "cast operand has no machine representation");
                return false;
            }
            if (operand_machine_type != machine_type) {
                set_error(context, InstructionSelectionExpressionErrorKind::UnsupportedCast,
                    expression->location,
                    "integer casts requiring width or signedness conversion need extension/truncation opcodes");
                return false;
            }
            *result = operand_register;
            break;
        }
        case ExprKind::Sizeof:
            if (!select_sizeof(context, expression, result)) return false;
            break;
        case ExprKind::Assignment:
        case ExprKind::FieldAccess:
            if (context->memory != nullptr) {
                if (!instruction_selection_memory_select_expression(
                        context->memory, expression, result)) return false;
                break;
            }
            set_error(context, InstructionSelectionExpressionErrorKind::UnsupportedExpression,
                expression->location,
                "memory expression selection context has not been attached");
            return false;
        case ExprKind::Call:
            if (!instruction_selection_select_call(context, expression, result)) {
                return false;
            }
            break;
        case ExprKind::NullptrLiteral:
            set_error(context, InstructionSelectionExpressionErrorKind::UnsupportedExpression,
                expression->location,
                "nullptr materialization remains deferred");
            return false;
    }
    if (machine_type != MachineType::Void
        && !instruction_selection_bind_value(context->selection, expression, *result)) {
        set_error(context, InstructionSelectionExpressionErrorKind::MachineIRFailure,
            expression->location, "unable to bind selected expression value");
        return false;
    }
    return true;
}

} // namespace

bool instruction_selection_expression_init(
    InstructionSelectionExpressionContext* context,
    Arena* arena,
    InstructionSelectionContext* selection,
    SemExpressionContext* semantic
) {
    if (context == nullptr || arena == nullptr || selection == nullptr
        || semantic == nullptr || selection->arena != arena
        || semantic->arena != arena || semantic->resolution == nullptr) {
        return false;
    }
    context->arena = arena;
    context->selection = selection;
    context->semantic = semantic;
    context->symbols = nullptr;
    context->symbol_count = 0U;
    context->symbol_capacity = 0U;
    context->error.kind = InstructionSelectionExpressionErrorKind::None;
    context->error.location = SourceLocation{};
    context->error.message = {};
    context->memory = nullptr;
    return true;
}

bool instruction_selection_expression_bind_symbol(
    InstructionSelectionExpressionContext* context,
    const SemSymbol* symbol,
    std::uint32_t virtual_register_id
) {
    if (context == nullptr || symbol == nullptr || context->selection == nullptr
        || context->selection->current_function == nullptr) {
        set_error(context, InstructionSelectionExpressionErrorKind::InvalidArgument,
            SourceLocation{}, "invalid symbol-value binding");
        return false;
    }
    MachineVirtualRegister* value_register = machine_function_get_virtual_register(
        context->selection->current_function, virtual_register_id);
    MachineType symbol_type = MachineType::Void;
    if (value_register == nullptr || symbol->type == nullptr
        || !machine_type_from_semantic(symbol->type, &symbol_type)
        || value_register->type != symbol_type) {
        set_error(context, InstructionSelectionExpressionErrorKind::InvalidArgument,
            symbol->location, "symbol type does not match its selected virtual register");
        return false;
    }
    for (std::size_t i = 0U; i < context->symbol_count; ++i) {
        if (context->symbols[i].symbol == symbol) {
            set_error(context, InstructionSelectionExpressionErrorKind::InvalidArgument,
                symbol->location, "semantic symbol already has a selected value");
            return false;
        }
    }
    if (!grow_symbols(context)) return false;
    context->symbols[context->symbol_count].symbol = symbol;
    context->symbols[context->symbol_count].virtual_register_id = virtual_register_id;
    ++context->symbol_count;
    return true;
}

bool instruction_selection_select_expression(
    InstructionSelectionExpressionContext* context,
    const Expr* expression,
    std::uint32_t* result_virtual_register_id
) {
    return select_expression_internal(context, expression,
        result_virtual_register_id);
}

const InstructionSelectionExpressionError*
instruction_selection_expression_error(
    const InstructionSelectionExpressionContext* context
) {
    if (context == nullptr
        || context->error.kind == InstructionSelectionExpressionErrorKind::None) {
        return nullptr;
    }
    return &context->error;
}
