#include "sema_symbols.hpp"
#include "arena.hpp"

#include <cstdio>
#include <cstdlib>
#include <string_view>

static int total = 0;
static int failed = 0;

static void check(bool condition, std::string_view label) {
    ++total;
    if (condition) {
        std::printf("[PASS] %.*s\n", static_cast<int>(label.size()), label.data());
    } else {
        ++failed;
        std::printf("[FAIL] %.*s\n", static_cast<int>(label.size()), label.data());
    }
}

int main() {
    Arena arena{};
    check(arena_init(&arena), "initialize arena");

    SemSymbolTable table{};
    check(sema_symbols_init(&table, &arena), "initialize symbol table");
    check(sema_scope_global(&table) != nullptr, "global scope exists");
    check(table.current_scope == table.global_scope, "current scope starts global");

    SemType* i32 = nullptr;
    SemType* i64 = nullptr;
    check(sema_type_make_primitive(&arena, PrimitiveType::I32, &i32),
        "construct i32 type");
    check(sema_type_make_primitive(&arena, PrimitiveType::I64, &i64),
        "construct i64 type");

    SemSymbol* global = nullptr;
    check(sema_symbol_declare(&table, "count", SemSymbolKind::GlobalVariable,
        i32, true, SourceLocation{}, nullptr, nullptr, &global, nullptr),
        "declare global variable");
    check(global != nullptr && global->mutable_value, "global mutability retained");
    check(sema_symbol_lookup(&table, "count") == global, "lookup global symbol");
    check(sema_symbol_lookup_current(&table, "count") == global,
        "current-scope lookup finds global");

    SemSymbol* duplicate = nullptr;
    SemSymbolError error{};
    check(!sema_symbol_declare(&table, "count", SemSymbolKind::GlobalVariable,
        i64, false, SourceLocation{}, nullptr, nullptr, &duplicate, &error),
        "reject duplicate in same scope");
    check(error.kind == SemSymbolErrorKind::DuplicateDeclaration,
        "duplicate declaration reports error");
    check(duplicate == nullptr, "failed declaration clears output");

    check(sema_scope_enter(&table, nullptr), "enter child scope");
    check(table.current_scope->parent == table.global_scope,
        "child scope links to parent");
    check(table.current_scope->depth == 1, "child scope depth is one");
    check(sema_symbol_lookup(&table, "count") == global,
        "child scope can see global");
    check(sema_symbol_lookup_current(&table, "count") == nullptr,
        "current lookup excludes parent");

    SemSymbol* local = nullptr;
    check(sema_symbol_declare(&table, "local", SemSymbolKind::LocalVariable,
        i32, true, SourceLocation{}, nullptr, nullptr, &local, nullptr),
        "declare local variable");
    check(sema_symbol_lookup(&table, "local") == local, "lookup local variable");

    SemSymbol* shadow = nullptr;
    check(sema_symbol_declare(&table, "count", SemSymbolKind::LocalVariable,
        i64, false, SourceLocation{}, nullptr, nullptr, &shadow, nullptr),
        "allow shadowing in nested scope");
    check(sema_symbol_lookup(&table, "count") == shadow,
        "nearest declaration wins");
    check(sema_symbol_lookup_current(&table, "count") == shadow,
        "current lookup finds shadow");

    check(sema_scope_enter(&table, nullptr), "enter nested scope");
    check(sema_symbol_lookup(&table, "local") == local,
        "nested scope sees enclosing local");
    check(sema_scope_leave(&table, nullptr), "leave nested scope");
    check(sema_symbol_lookup(&table, "count") == shadow,
        "leaving nested scope restores outer shadow");

    check(sema_scope_leave(&table, nullptr), "leave first child scope");
    check(table.current_scope == table.global_scope, "global scope restored");
    check(sema_symbol_lookup(&table, "count") == global,
        "leaving scope hides local shadow");
    check(sema_symbol_lookup(&table, "local") == nullptr,
        "leaving scope hides local declaration");

    SemSymbol* function = nullptr;
    SemType* function_type = nullptr;
    check(sema_type_make_function(&arena, nullptr, 0, i32, &function_type),
        "construct function type");
    check(sema_symbol_declare(&table, "compute", SemSymbolKind::Function,
        function_type, false, SourceLocation{}, nullptr, nullptr, &function, nullptr),
        "declare function symbol");
    check(function->kind == SemSymbolKind::Function, "function kind retained");

    SemSymbol* parameter = nullptr;
    check(sema_scope_enter(&table, nullptr), "enter function scope");
    check(sema_symbol_declare(&table, "arg", SemSymbolKind::Parameter,
        i32, true, SourceLocation{}, nullptr, nullptr, &parameter, nullptr),
        "declare parameter");
    check(parameter->kind == SemSymbolKind::Parameter, "parameter kind retained");
    check(sema_symbol_lookup(&table, "arg") == parameter, "lookup parameter");
    check(sema_scope_leave(&table, nullptr), "leave function scope");
    check(sema_symbol_lookup(&table, "arg") == nullptr,
        "parameter disappears after function scope");

    check(!sema_scope_leave(&table, &error)
        && error.kind == SemSymbolErrorKind::NoEnclosingScope,
        "cannot leave global scope");

    check(sema_symbol_lookup(nullptr, "x") == nullptr,
        "null table lookup is safe");
    check(sema_symbol_lookup(&table, "") == nullptr,
        "empty name lookup returns null");
    check(!sema_symbols_init(nullptr, &arena), "null table initialization rejected");
    check(!sema_symbols_init(&table, nullptr), "null arena initialization rejected");

    arena_destroy(&arena);
    std::printf("\n%d/%d tests passed.\n", total - failed, total);
    return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
