#ifndef SEMA_SYMBOLS_HPP
#define SEMA_SYMBOLS_HPP

#include "sema_types.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

struct Arena;
struct Decl;
struct Stmt;

enum class SemSymbolKind : std::uint8_t {
    GlobalVariable,
    LocalVariable,
    Parameter,
    Function
};

struct SemScope;

struct SemSymbol {
    std::string_view name;
    SemSymbolKind kind;
    SemType* type;
    bool mutable_value;
    std::uint32_t id;
    SourceLocation location;
    const Decl* declaration;
    const Stmt* statement;
    SemSymbol* next_in_scope;
};

struct SemScope {
    SemScope* parent;
    SemSymbol* first_symbol;
    std::uint32_t id;
    std::size_t depth;
};

struct SemSymbolTable {
    Arena* arena;
    SemScope* global_scope;
    SemScope* current_scope;
    std::uint32_t next_symbol_id;
    std::uint32_t next_scope_id;
};

enum class SemSymbolErrorKind : std::uint8_t {
    None,
    InvalidArgument,
    DuplicateDeclaration,
    NoEnclosingScope,
    AllocationFailure
};

struct SemSymbolError {
    SemSymbolErrorKind kind;
    SourceLocation location;
    std::string_view message;
};

[[nodiscard]] bool sema_symbols_init(
    SemSymbolTable* table,
    Arena* arena
);

[[nodiscard]] bool sema_scope_enter(
    SemSymbolTable* table,
    SemSymbolError* error
);

[[nodiscard]] bool sema_scope_leave(
    SemSymbolTable* table,
    SemSymbolError* error
);

[[nodiscard]] bool sema_symbol_declare(
    SemSymbolTable* table,
    std::string_view name,
    SemSymbolKind kind,
    SemType* type,
    bool mutable_value,
    SourceLocation location,
    const Decl* declaration,
    const Stmt* statement,
    SemSymbol** result,
    SemSymbolError* error
);

[[nodiscard]] SemSymbol* sema_symbol_lookup_current(
    const SemSymbolTable* table,
    std::string_view name
);

[[nodiscard]] SemSymbol* sema_symbol_lookup(
    const SemSymbolTable* table,
    std::string_view name
);

[[nodiscard]] SemScope* sema_scope_global(
    const SemSymbolTable* table
);

#endif
