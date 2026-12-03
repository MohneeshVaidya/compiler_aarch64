#include "sema_resolution.hpp"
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

static bool make_i32(Arena* arena, TypeNode** result) {
    return make_primitive_type(arena, SourceLocation{}, PrimitiveType::I32, result);
}

static bool make_id(Arena* arena, std::string_view name, Expr** result) {
    return make_identifier_expr(arena, SourceLocation{}, name, result);
}

static bool make_local(
    Arena* arena,
    std::string_view name,
    TypeNode* type,
    Expr* initializer,
    Stmt** result
) {
    VariableDeclData data{};
    if (!make_variable_decl_data(VariableKind::Let, name, type,
            initializer, &data)) {
        return false;
    }
    return make_variable_decl_stmt(arena, SourceLocation{}, &data, result);
}

static bool setup_context(
    Arena* arena,
    SemTypeContext* types,
    SemStructContext* structures,
    SemSymbolTable* symbols,
    SemDeclarationContext* declarations,
    SemResolutionContext* resolution
) {
    return sema_type_context_init(types, arena)
        && sema_struct_context_init(structures, types)
        && sema_symbols_init(symbols, arena)
        && sema_declarations_init(declarations, arena, types, structures, symbols)
        && sema_resolution_init(resolution, arena, declarations);
}

int main() {
    Arena arena{};
    check(arena_init(&arena), "initialize arena");

    TypeNode* i32 = nullptr;
    check(make_i32(&arena, &i32), "construct i32 syntax");

    Decl* global_decl = nullptr;
    VariableDeclData global_data{};
    check(make_variable_decl_data(VariableKind::Let, "global_value",
        i32, nullptr, &global_data), "construct global variable data");
    check(make_variable_decl(&arena, SourceLocation{}, &global_data,
        &global_decl), "construct global declaration");

    Parameter parameter{};
    check(make_parameter("input", i32, SourceLocation{}, &parameter),
        "construct function parameter");

    Expr* input_initializer = nullptr;
    Expr* global_reference = nullptr;
    Expr* result_reference = nullptr;
    check(make_id(&arena, "input", &input_initializer),
        "construct parameter identifier");
    check(make_id(&arena, "global_value", &global_reference),
        "construct global identifier");
    check(make_id(&arena, "result", &result_reference),
        "construct local identifier");

    Stmt* local_decl = nullptr;
    check(make_local(&arena, "result", i32, input_initializer, &local_decl),
        "construct local declaration");

    Stmt* global_expr_stmt = nullptr;
    check(make_expression_stmt(&arena, SourceLocation{}, global_reference,
        &global_expr_stmt), "construct global reference statement");
    Stmt* return_stmt = nullptr;
    check(make_return_stmt(&arena, SourceLocation{}, result_reference,
        &return_stmt), "construct return statement");

    Stmt* body_statements[3]{local_decl, global_expr_stmt, return_stmt};
    Stmt* body = nullptr;
    check(make_block_stmt(&arena, SourceLocation{}, body_statements, 3, &body),
        "construct function body");

    Decl* function_decl = nullptr;
    check(make_function_decl(&arena, SourceLocation{}, "calculate",
        &parameter, 1, i32, body, &function_decl),
        "construct function declaration");

    Decl* declarations_array[2]{global_decl, function_decl};
    Program program{declarations_array, 2};

    SemTypeContext types{};
    SemStructContext structures{};
    SemSymbolTable symbols{};
    SemDeclarationContext declarations{};
    SemResolutionContext resolution{};
    check(setup_context(&arena, &types, &structures, &symbols,
        &declarations, &resolution), "initialize semantic contexts");
    check(sema_register_program(&declarations, &program, nullptr),
        "register declarations before resolution");

    SemResolutionError error{};
    check(sema_resolve_program(&resolution, &program, &error),
        "resolve function body identifiers");

    SemSymbol* input_symbol = sema_resolved_identifier(&resolution, input_initializer);
    SemSymbol* global_symbol = sema_resolved_identifier(&resolution, global_reference);
    SemSymbol* result_symbol = sema_resolved_identifier(&resolution, result_reference);
    check(input_symbol != nullptr && input_symbol->kind == SemSymbolKind::Parameter,
        "parameter identifier resolves to parameter symbol");
    check(global_symbol != nullptr
        && global_symbol->kind == SemSymbolKind::GlobalVariable,
        "global identifier resolves to global symbol");
    check(result_symbol != nullptr
        && result_symbol->kind == SemSymbolKind::LocalVariable,
        "return identifier resolves to local symbol");
    check(sema_resolved_local(&resolution, local_decl) != nullptr,
        "local declaration binding is recorded");
    check(sema_resolved_local(&resolution, local_decl) == result_symbol,
        "local declaration and identifier share symbol");

    arena_destroy(&arena);

    Arena bad_arena{};
    check(arena_init(&bad_arena), "initialize undeclared-test arena");
    TypeNode* bad_i32 = nullptr;
    check(make_i32(&bad_arena, &bad_i32), "construct undeclared-test type");
    Expr* missing = nullptr;
    check(make_id(&bad_arena, "missing_name", &missing),
        "construct undeclared identifier");
    Stmt* missing_return = nullptr;
    check(make_return_stmt(&bad_arena, SourceLocation{}, missing, &missing_return),
        "construct undeclared return");
    Stmt* missing_body = nullptr;
    Stmt* missing_statements[1]{missing_return};
    check(make_block_stmt(&bad_arena, SourceLocation{}, missing_statements, 1,
        &missing_body), "construct undeclared function body");
    Decl* missing_function = nullptr;
    check(make_function_decl(&bad_arena, SourceLocation{}, "bad_function",
        nullptr, 0, bad_i32, missing_body, &missing_function),
        "construct undeclared function");
    Decl* missing_decls[1]{missing_function};
    Program missing_program{missing_decls, 1};

    SemTypeContext bad_types{};
    SemStructContext bad_structures{};
    SemSymbolTable bad_symbols{};
    SemDeclarationContext bad_declarations{};
    SemResolutionContext bad_resolution{};
    check(setup_context(&bad_arena, &bad_types, &bad_structures,
        &bad_symbols, &bad_declarations, &bad_resolution),
        "initialize undeclared-test contexts");
    check(sema_register_program(&bad_declarations, &missing_program, nullptr),
        "register undeclared-test function");
    check(!sema_resolve_program(&bad_resolution, &missing_program, &error)
        && error.kind == SemResolutionErrorKind::UndeclaredIdentifier,
        "reject undeclared identifier");

    arena_destroy(&bad_arena);
    std::printf("\n%d/%d tests passed.\n", total - failed, total);
    return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
