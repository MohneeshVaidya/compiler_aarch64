#ifndef SEMA_EXPRESSIONS_HPP
#define SEMA_EXPRESSIONS_HPP

#include "sema_resolution.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

struct SemExpressionTypeEntry {
    const Expr* expression;
    SemType* type;
};

struct SemExpressionContext {
    Arena* arena;
    SemDeclarationContext* declarations;
    SemResolutionContext* resolution;
    SemExpressionTypeEntry* entries;
    std::size_t entry_count;
    std::size_t entry_capacity;
};

enum class SemExpressionErrorKind : std::uint8_t {
    None,
    InvalidArgument,
    InvalidIntegerLiteral,
    IntegerLiteralOutOfRange,
    InvalidOperandType,
    TypeMismatch,
    NotCallable,
    ArgumentCountMismatch,
    UnknownField,
    NotAssignable,
    ImmutableAssignment,
    InvalidCast,
    InvalidSizeofType,
    AllocationFailure,
    UnsupportedExpression
};

struct SemExpressionError {
    SemExpressionErrorKind kind;
    SourceLocation location;
    std::string_view message;
};

[[nodiscard]] bool sema_expression_context_init(
    SemExpressionContext* context,
    Arena* arena,
    SemDeclarationContext* declarations,
    SemResolutionContext* resolution
);

[[nodiscard]] bool sema_type_program_expressions(
    SemExpressionContext* context,
    const Program* program,
    SemExpressionError* error
);

[[nodiscard]] SemType* sema_expression_type(
    const SemExpressionContext* context,
    const Expr* expression
);

#endif
