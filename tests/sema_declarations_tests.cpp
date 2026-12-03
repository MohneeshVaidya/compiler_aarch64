#include "sema_declarations.hpp"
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

static bool primitive(Arena* arena, PrimitiveType kind, TypeNode** result) {
    return make_primitive_type(arena, SourceLocation{}, kind, result);
}

static bool named(Arena* arena, std::string_view name, TypeNode** result) {
    return make_named_type(arena, SourceLocation{}, name, result);
}

static bool make_function(
    Arena* arena,
    std::string_view name,
    Parameter* parameters,
    std::size_t parameter_count,
    TypeNode* return_type,
    Decl** result
) {
    Stmt* body = nullptr;

    if (!make_block_stmt(
        arena,
        SourceLocation{},
        nullptr,
        0,
        &body
    )) {
        return false;
    }

    return make_function_decl(
        arena,
        SourceLocation{},
        name,
        parameters,
        parameter_count,
        return_type,
        body,
        result
    );
}

int main() {
    Arena arena{};
    check(arena_init(&arena), "initialize arena");

    SemTypeContext types{};
    check(sema_type_context_init(&types, &arena), "initialize type context");

    SemStructContext structures{};
    check(sema_struct_context_init(&structures, &types),
        "initialize structure context");

    SemSymbolTable symbols{};
    check(sema_symbols_init(&symbols, &arena), "initialize symbol table");

    SemDeclarationContext declarations{};
    check(sema_declarations_init(&declarations, &arena, &types,
        &structures, &symbols), "initialize declaration context");

    TypeNode* i32 = nullptr;
    TypeNode* i64 = nullptr;
    TypeNode* alias_name = nullptr;
    check(primitive(&arena, PrimitiveType::I32, &i32), "construct i32 syntax");
    check(primitive(&arena, PrimitiveType::I64, &i64), "construct i64 syntax");
    check(named(&arena, "Word", &alias_name), "construct Word named syntax");

    Decl* alias_decl = nullptr;
    check(make_type_alias_decl(&arena, SourceLocation{}, "Word", i64,
        &alias_decl), "construct Word alias declaration");

    Decl* global_decl = nullptr;
    VariableDeclData global_data{};
    check(make_variable_decl_data(VariableKind::Let, "global_count",
        alias_name, nullptr, &global_data), "construct global variable data");
    check(make_variable_decl(&arena, SourceLocation{}, &global_data,
        &global_decl), "construct global variable declaration");

    Parameter params[2]{};
    check(make_parameter("left", i32, SourceLocation{}, &params[0]),
        "construct first parameter");
    check(make_parameter("right", i32, SourceLocation{}, &params[1]),
        "construct second parameter");
    Decl* first_function = nullptr;
    Decl* second_function = nullptr;
    check(make_function(&arena, "first", params, 2, i32, &first_function),
        "construct first function declaration");
    check(make_function(&arena, "second", nullptr, 0, i32, &second_function),
        "construct second function declaration");

    Decl* program_declarations[4]{
        alias_decl, global_decl, first_function, second_function
    };
    Program program{program_declarations, 4};
    check(sema_register_program(&declarations, &program, nullptr),
        "register mixed top-level declarations");

    SemSymbol* global_symbol = sema_symbol_lookup(&symbols, "global_count");
    check(global_symbol != nullptr, "global variable symbol registered");
    check(global_symbol != nullptr
        && global_symbol->kind == SemSymbolKind::GlobalVariable,
        "global variable symbol kind retained");
    check(global_symbol != nullptr && !global_symbol->mutable_value == false,
        "let global is mutable");
    check(global_symbol != nullptr
        && global_symbol->type != nullptr
        && global_symbol->type->kind == SemTypeKind::Primitive
        && global_symbol->type->data.primitive == PrimitiveType::I64,
        "global variable type resolves through alias");

    SemSymbol* first_symbol = sema_symbol_lookup(&symbols, "first");
    SemSymbol* second_symbol = sema_symbol_lookup(&symbols, "second");
    check(first_symbol != nullptr && second_symbol != nullptr,
        "all function names registered");
    check(first_symbol != nullptr && first_symbol->kind == SemSymbolKind::Function,
        "function symbol kind retained");
    check(first_symbol != nullptr && first_symbol->type->kind == SemTypeKind::Function,
        "function symbol has function type");
    check(first_symbol != nullptr
        && first_symbol->type->data.function.parameter_count == 2,
        "function parameter count recorded");
    check(first_symbol != nullptr
        && first_symbol->type->data.function.return_type->data.primitive
            == PrimitiveType::I32,
        "function return type recorded");

    const SemRegisteredFunction* registered_first =
        sema_registered_function(&declarations, first_function);
    check(registered_first != nullptr, "function registration metadata lookup");
    check(registered_first != nullptr && registered_first->parameter_count == 2,
        "registered parameter metadata count");
    check(registered_first != nullptr
        && registered_first->parameters[0].name == "left"
        && registered_first->parameters[1].name == "right",
        "registered parameter names retained");
    check(registered_first != nullptr
        && registered_first->parameters[0].type->data.primitive == PrimitiveType::I32,
        "registered parameter types retained");
    check(sema_registered_global(&declarations, global_decl) != nullptr,
        "global registration metadata lookup");

    SemType* alias_type = nullptr;
    check(sema_type_resolve(&types, alias_name, &alias_type, nullptr),
        "resolve registered alias");
    check(alias_type == global_symbol->type,
        "global type shares resolved alias semantic type");

    Arena bad_arena{};
    check(arena_init(&bad_arena), "initialize duplicate-test arena");
    SemTypeContext bad_types{};
    SemStructContext bad_structures{};
    SemSymbolTable bad_symbols{};
    SemDeclarationContext bad_context{};
    check(sema_type_context_init(&bad_types, &bad_arena), "initialize duplicate type context");
    check(sema_struct_context_init(&bad_structures, &bad_types), "initialize duplicate structure context");
    check(sema_symbols_init(&bad_symbols, &bad_arena), "initialize duplicate symbol table");
    check(sema_declarations_init(&bad_context, &bad_arena, &bad_types,
        &bad_structures, &bad_symbols), "initialize duplicate declaration context");

    Decl* duplicate_global = nullptr;
    VariableDeclData duplicate_data{};
    check(make_variable_decl_data(VariableKind::Const, "same", i32,
        nullptr, &duplicate_data), "construct duplicate global data");
    check(make_variable_decl(&arena, SourceLocation{}, &duplicate_data,
        &duplicate_global), "construct duplicate global declaration");
    Decl* duplicate_global2 = nullptr;
    check(make_variable_decl(&arena, SourceLocation{}, &duplicate_data,
        &duplicate_global2), "construct second duplicate global declaration");
    Decl* duplicate_program_decls[2]{duplicate_global, duplicate_global2};
    Program duplicate_program{duplicate_program_decls, 2};
    SemDeclarationError error{};
    check(!sema_register_program(&bad_context, &duplicate_program, &error)
        && error.kind == SemDeclarationErrorKind::DuplicateDeclaration,
        "reject duplicate global variables");

    SemDeclarationContext null_context{};

    check(!sema_declarations_init(
        nullptr, &arena, &types, &structures, &symbols),
        "reject null declaration context");

    check(!sema_declarations_init(
        &null_context, nullptr, &types, &structures, &symbols),
        "reject null arena");

    check(!sema_declarations_init(
        &null_context, &arena, nullptr, &structures, &symbols),
        "reject null type context");

    arena_destroy(&bad_arena);
    arena_destroy(&arena);
    std::printf("\n%d/%d tests passed.\n", total - failed, total);
    return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
