#ifndef SEMA_DECLARATIONS_HPP
#define SEMA_DECLARATIONS_HPP

#include "ast.hpp"
#include "sema_aliases.hpp"
#include "sema_structs.hpp"
#include "sema_symbols.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

struct Arena;

struct SemRegisteredParameter {
    std::string_view name;
    SemType* type;
    SourceLocation location;
};

struct SemRegisteredFunction {
    const Decl* declaration;
    SemSymbol* symbol;
    SemRegisteredParameter* parameters;
    std::size_t parameter_count;
    SemType* return_type;
};

struct SemRegisteredGlobal {
    const Decl* declaration;
    SemSymbol* symbol;
};

struct SemDeclarationContext {
    Arena* arena;
    SemTypeContext* types;
    SemStructContext* structures;
    SemSymbolTable* symbols;
    SemRegisteredFunction* functions;
    std::size_t function_count;
    std::size_t function_capacity;
    SemRegisteredGlobal* globals;
    std::size_t global_count;
    std::size_t global_capacity;
};

enum class SemDeclarationErrorKind : std::uint8_t {
    None,
    InvalidArgument,
    DuplicateDeclaration,
    InvalidType,
    InvalidParameter,
    AllocationFailure,
    UnsupportedDeclaration
};

struct SemDeclarationError {
    SemDeclarationErrorKind kind;
    SourceLocation location;
    std::string_view message;
};

[[nodiscard]] bool sema_declarations_init(
    SemDeclarationContext* context,
    Arena* arena,
    SemTypeContext* types,
    SemStructContext* structures,
    SemSymbolTable* symbols
);

[[nodiscard]] bool sema_register_program(
    SemDeclarationContext* context,
    const Program* program,
    SemDeclarationError* error
);

[[nodiscard]] const SemRegisteredFunction* sema_registered_function(
    const SemDeclarationContext* context,
    const Decl* declaration
);

[[nodiscard]] const SemRegisteredGlobal* sema_registered_global(
    const SemDeclarationContext* context,
    const Decl* declaration
);

#endif
