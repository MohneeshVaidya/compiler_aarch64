#ifndef SEMA_VERIFY_HPP
#define SEMA_VERIFY_HPP

#include "sema_expressions.hpp"

#include <cstdint>
#include <string_view>

enum class SemVerificationErrorKind : std::uint8_t {
    None,
    InvalidArgument,
    MalformedAst,
    MissingExpressionType,
    MissingIdentifierResolution,
    InvalidIdentifierSymbol,
    MissingLocalSymbol,
    InvalidLocalSymbol,
    MissingFunctionRegistration,
    InvalidFunctionRegistration,
    MissingGlobalRegistration,
    InvalidGlobalRegistration,
    MissingTypeRegistration,
    InvalidTypeRegistration,
    InconsistentSemanticType
};

struct SemVerificationError {
    SemVerificationErrorKind kind;
    SourceLocation location;
    std::string_view message;
};

/*
 * Read-only final consistency pass. It does not repair or mutate the AST or
 * any semantic side table. All earlier semantic stages must have succeeded.
 */
[[nodiscard]] bool sema_verify_program(
    const Program* program,
    const SemDeclarationContext* declarations,
    const SemResolutionContext* resolution,
    const SemExpressionContext* expressions,
    SemVerificationError* error
);

#endif
