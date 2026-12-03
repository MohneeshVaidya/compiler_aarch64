#ifndef SEMA_RESOLUTION_HPP
#define SEMA_RESOLUTION_HPP

#include "sema_declarations.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

struct SemResolvedIdentifier {
    const Expr* expression;
    SemSymbol* symbol;
};

struct SemResolvedLocal {
    const Stmt* statement;
    SemSymbol* symbol;
};

struct SemResolutionContext {
    Arena* arena;
    SemDeclarationContext* declarations;
    const Program* program;
    SemResolvedIdentifier* identifiers;
    std::size_t identifier_count;
    std::size_t identifier_capacity;
    SemResolvedLocal* locals;
    std::size_t local_count;
    std::size_t local_capacity;
};

enum class SemResolutionErrorKind : std::uint8_t {
    None,
    InvalidArgument,
    UndeclaredIdentifier,
    UseBeforeDeclaration,
    DuplicateDeclaration,
    InvalidType,
    ScopeFailure,
    AllocationFailure
};

struct SemResolutionError {
    SemResolutionErrorKind kind;
    SourceLocation location;
    std::string_view message;
};

[[nodiscard]] bool sema_resolution_init(
    SemResolutionContext* context,
    Arena* arena,
    SemDeclarationContext* declarations
);

[[nodiscard]] bool sema_resolve_program(
    SemResolutionContext* context,
    const Program* program,
    SemResolutionError* error
);

[[nodiscard]] SemSymbol* sema_resolved_identifier(
    const SemResolutionContext* context,
    const Expr* expression
);

[[nodiscard]] SemSymbol* sema_resolved_local(
    const SemResolutionContext* context,
    const Stmt* statement
);

#endif
