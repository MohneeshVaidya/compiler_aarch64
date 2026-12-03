#ifndef INSTRUCTION_SELECTION_EXPR_HPP
#define INSTRUCTION_SELECTION_EXPR_HPP

#include "instruction_selection.hpp"
#include "sema_expressions.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

struct SemSymbol;
struct InstructionSelectionMemoryContext;

struct InstructionSelectionSymbolValue {
    const SemSymbol* symbol;
    std::uint32_t virtual_register_id;
};

enum class InstructionSelectionExpressionErrorKind : std::uint8_t {
    None,
    InvalidArgument,
    NoSemanticType,
    MissingSymbolValue,
    InvalidLiteral,
    UnsupportedExpression,
    UnsupportedCast,
    InvalidSizeofType,
    MachineIRFailure,
    AllocationFailure
};

struct InstructionSelectionExpressionError {
    InstructionSelectionExpressionErrorKind kind;
    SourceLocation location;
    std::string_view message;
};

struct InstructionSelectionExpressionContext {
    Arena* arena;
    InstructionSelectionContext* selection;
    SemExpressionContext* semantic;
    InstructionSelectionSymbolValue* symbols;
    std::size_t symbol_count;
    std::size_t symbol_capacity;
    InstructionSelectionExpressionError error;
    InstructionSelectionMemoryContext* memory;
};

[[nodiscard]] bool instruction_selection_expression_init(
    InstructionSelectionExpressionContext* context,
    Arena* arena,
    InstructionSelectionContext* selection,
    SemExpressionContext* semantic
);

[[nodiscard]] bool instruction_selection_expression_bind_symbol(
    InstructionSelectionExpressionContext* context,
    const SemSymbol* symbol,
    std::uint32_t virtual_register_id
);

[[nodiscard]] bool instruction_selection_select_expression(
    InstructionSelectionExpressionContext* context,
    const Expr* expression,
    std::uint32_t* result_virtual_register_id
);

[[nodiscard]] const InstructionSelectionExpressionError*
instruction_selection_expression_error(
    const InstructionSelectionExpressionContext* context
);

#endif
