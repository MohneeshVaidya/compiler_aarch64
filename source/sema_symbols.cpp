#include "sema_symbols.hpp"

#include "arena.hpp"

#include <cstdint>
#include <limits>
#include <string_view>

static void set_symbol_error(
    SemSymbolError* error,
    SemSymbolErrorKind kind,
    SourceLocation location,
    std::string_view message
) {
    if (error == nullptr) {
        return;
    }
    error->kind = kind;
    error->location = location;
    error->message = message;
}

static bool allocate_scope(
    SemSymbolTable* table,
    SemScope* parent,
    SemScope** result
) {
    if (result == nullptr) {
        return false;
    }
    *result = nullptr;
    if (table == nullptr || table->arena == nullptr
        || table->next_scope_id == std::numeric_limits<std::uint32_t>::max()) {
        return false;
    }
    void* memory = nullptr;
    if (!arena_allocate(table->arena, sizeof(SemScope), alignof(SemScope), &memory)
        || memory == nullptr) {
        return false;
    }
    auto* scope = static_cast<SemScope*>(memory);
    *scope = SemScope{
        parent,
        nullptr,
        table->next_scope_id++,
        parent == nullptr ? 0 : parent->depth + 1
    };
    *result = scope;
    return true;
}

bool sema_symbols_init(SemSymbolTable* table, Arena* arena) {
    if (table == nullptr) {
        return false;
    }
    *table = SemSymbolTable{};
    if (arena == nullptr) {
        return false;
    }
    table->arena = arena;
    if (!allocate_scope(table, nullptr, &table->global_scope)) {
        *table = SemSymbolTable{};
        return false;
    }
    table->current_scope = table->global_scope;
    table->next_symbol_id = 1;
    return true;
}

bool sema_scope_enter(SemSymbolTable* table, SemSymbolError* error) {
    if (table == nullptr || table->arena == nullptr || table->current_scope == nullptr) {
        set_symbol_error(error, SemSymbolErrorKind::InvalidArgument,
            SourceLocation{}, "invalid symbol table for scope entry");
        return false;
    }
    SemScope* scope = nullptr;
    if (!allocate_scope(table, table->current_scope, &scope)) {
        set_symbol_error(error, SemSymbolErrorKind::AllocationFailure,
            SourceLocation{}, "could not allocate lexical scope");
        return false;
    }
    table->current_scope = scope;
    return true;
}

bool sema_scope_leave(SemSymbolTable* table, SemSymbolError* error) {
    if (table == nullptr || table->current_scope == nullptr) {
        set_symbol_error(error, SemSymbolErrorKind::InvalidArgument,
            SourceLocation{}, "invalid symbol table for scope exit");
        return false;
    }
    if (table->current_scope == table->global_scope
        || table->current_scope->parent == nullptr) {
        set_symbol_error(error, SemSymbolErrorKind::NoEnclosingScope,
            SourceLocation{}, "cannot leave the global scope");
        return false;
    }
    table->current_scope = table->current_scope->parent;
    return true;
}

SemSymbol* sema_symbol_lookup_current(
    const SemSymbolTable* table,
    std::string_view name
) {
    if (table == nullptr || table->current_scope == nullptr || name.empty()) {
        return nullptr;
    }
    for (SemSymbol* symbol = table->current_scope->first_symbol;
         symbol != nullptr; symbol = symbol->next_in_scope) {
        if (symbol->name == name) {
            return symbol;
        }
    }
    return nullptr;
}

SemSymbol* sema_symbol_lookup(
    const SemSymbolTable* table,
    std::string_view name
) {
    if (table == nullptr || table->current_scope == nullptr || name.empty()) {
        return nullptr;
    }
    for (SemScope* scope = table->current_scope;
         scope != nullptr; scope = scope->parent) {
        for (SemSymbol* symbol = scope->first_symbol;
             symbol != nullptr; symbol = symbol->next_in_scope) {
            if (symbol->name == name) {
                return symbol;
            }
        }
    }
    return nullptr;
}

bool sema_symbol_declare(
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
) {
    if (result != nullptr) {
        *result = nullptr;
    }
    if (table == nullptr || table->arena == nullptr || table->current_scope == nullptr
        || name.empty() || type == nullptr || result == nullptr) {
        set_symbol_error(error, SemSymbolErrorKind::InvalidArgument,
            location, "invalid symbol declaration arguments");
        return false;
    }
    if (sema_symbol_lookup_current(table, name) != nullptr) {
        set_symbol_error(error, SemSymbolErrorKind::DuplicateDeclaration,
            location, "name is already declared in this scope");
        return false;
    }
    if (table->next_symbol_id == std::numeric_limits<std::uint32_t>::max()) {
        set_symbol_error(error, SemSymbolErrorKind::AllocationFailure,
            location, "symbol identifier space exhausted");
        return false;
    }
    void* memory = nullptr;
    if (!arena_allocate(table->arena, sizeof(SemSymbol), alignof(SemSymbol), &memory)
        || memory == nullptr) {
        set_symbol_error(error, SemSymbolErrorKind::AllocationFailure,
            location, "could not allocate symbol");
        return false;
    }
    auto* symbol = static_cast<SemSymbol*>(memory);
    *symbol = SemSymbol{
        name,
        kind,
        type,
        mutable_value,
        table->next_symbol_id++,
        location,
        declaration,
        statement,
        table->current_scope->first_symbol
    };
    table->current_scope->first_symbol = symbol;
    *result = symbol;
    return true;
}

SemScope* sema_scope_global(const SemSymbolTable* table) {
    return table == nullptr ? nullptr : table->global_scope;
}
