#include "sema_control_flow.hpp"
#include "sema_expressions.hpp"

#include "arena.hpp"
#include "lexer.hpp"
#include "parser.hpp"

#include <cstdio>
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

enum class Mutation {
    None,
    GlobalConstMissingInitializer,
    LocalConstMissingInitializer,
    ForConstMissingInitializer
};

static bool analyze(
    std::string_view source,
    Mutation mutation,
    Arena* arena
) {
    Lexer lexer{};
    lexer.source = source;
    LexerError lexer_error{};
    if (!tokenize(&lexer, &lexer_error)) return false;

    Parser parser{};
    Program program{};
    if (!parser_init(&parser, lexer.tokens.data(), lexer.tokens.size(), arena)
        || !parse_program(&parser, &program)) return false;

    if (mutation == Mutation::GlobalConstMissingInitializer) {
        if (program.declaration_count == 0
            || program.declarations[0]->kind != DeclKind::Variable) return false;
        program.declarations[0]->data.variable.variable_kind = VariableKind::Const;
        program.declarations[0]->data.variable.initializer = nullptr;
    } else if (mutation == Mutation::LocalConstMissingInitializer) {
        if (program.declaration_count == 0
            || program.declarations[0]->kind != DeclKind::Function) return false;
        Stmt* body = program.declarations[0]->data.function.body;
        if (body == nullptr || body->kind != StmtKind::Block
            || body->data.block.statement_count == 0
            || body->data.block.statements[0]->kind
                != StmtKind::VariableDeclaration) return false;
        VariableDeclData& variable =
            body->data.block.statements[0]->data.variable_declaration;
        variable.variable_kind = VariableKind::Const;
        variable.initializer = nullptr;
    } else if (mutation == Mutation::ForConstMissingInitializer) {
        if (program.declaration_count == 0
            || program.declarations[0]->kind != DeclKind::Function) return false;
        Stmt* body = program.declarations[0]->data.function.body;
        if (body == nullptr || body->kind != StmtKind::Block
            || body->data.block.statement_count == 0
            || body->data.block.statements[0]->kind != StmtKind::ForCStyle) {
            return false;
        }
        ForInitializer& initializer =
            body->data.block.statements[0]->data.c_style_for.initializer;
        if (initializer.kind != ForInitializerKind::VariableDeclaration) {
            return false;
        }
        initializer.data.variable.variable_kind = VariableKind::Const;
        initializer.data.variable.initializer = nullptr;
    }

    SemTypeContext types{};
    SemStructContext structures{};
    SemSymbolTable symbols{};
    SemDeclarationContext declarations{};
    SemResolutionContext resolution{};
    SemExpressionContext expressions{};

    if (!sema_type_context_init(&types, arena)
        || !sema_struct_context_init(&structures, &types)
        || !sema_symbols_init(&symbols, arena)
        || !sema_declarations_init(&declarations, arena, &types,
            &structures, &symbols)) return false;

    SemDeclarationError declaration_error{};
    if (!sema_register_program(&declarations, &program, &declaration_error)
        || !sema_resolution_init(&resolution, arena, &declarations)) return false;

    SemResolutionError resolution_error{};
    if (!sema_resolve_program(&resolution, &program, &resolution_error)
        || !sema_expression_context_init(&expressions, arena,
            &declarations, &resolution)) return false;

    SemExpressionError expression_error{};
    if (!sema_type_program_expressions(&expressions, &program,
            &expression_error)) return false;

    SemControlFlowError control_flow_error{};
    return sema_validate_control_flow(&declarations, &program,
        &control_flow_error);
}

static bool run_case(
    std::string_view source,
    bool expected_success,
    Mutation mutation = Mutation::None
) {
    Arena arena{};
    if (!arena_init(&arena)) return false;
    const bool actual = analyze(source, mutation, &arena);
    arena_destroy(&arena);
    return actual == expected_success;
}

int main() {
    check(run_case("fn main() -> i32 { break; return 0; }", false),
        "break outside a loop is rejected");
    check(run_case("fn main() -> i32 { continue; return 0; }", false),
        "continue outside a loop is rejected");
    check(run_case("fn main() -> i32 { for true { break; } return 0; }", true),
        "break inside a condition-based loop is accepted");
    check(run_case("fn main() -> i32 { for ; ; { continue; } return 0; }", true),
        "continue inside a C-style loop is accepted");
    check(run_case("fn main() -> i32 { for true { for true { break; } continue; } return 0; }", true),
        "nested loops maintain independent loop context");
    check(run_case("fn main() -> i32 { if (true) { break; } return 0; }", false),
        "break inside a conditional but outside a loop is rejected");
    check(run_case("fn main() -> i32 { if (true) { continue; } return 0; }", false),
        "continue inside a conditional but outside a loop is rejected");
    check(run_case("fn choose(value: bool) -> i32 { if (value) { return 1; } else { return 2; } }", true),
        "non-void function returns from both if branches");
    check(run_case("fn choose(value: bool) -> i32 { if (value) { return 1; } }", false),
        "non-void function rejects an if without an else return");
    check(run_case("fn choose(value: bool) -> i32 { if (value) { return 1; } return 2; }", true),
        "return after a conditional completes all reachable paths");
    check(run_case("fn main() -> i32 { for true { return 1; } }", false),
        "return inside a loop does not guarantee function return");
    check(run_case("fn main() -> i32 { return 1; }", true),
        "non-void function with direct return is accepted");
    check(run_case("fn main() -> void { return; }", true),
        "void function may return without a value");
    check(run_case("fn main() -> void { let x: i32 = 1; }", true),
        "void function may fall through");
    check(run_case("let value: i32;", false,
            Mutation::GlobalConstMissingInitializer),
        "global const declaration requires an initializer");
    check(run_case("fn main() -> i32 { let value: i32; return 0; }", false,
            Mutation::LocalConstMissingInitializer),
        "local const declaration requires an initializer");
    check(run_case("fn main() -> i32 { for let i: i32 = 0; i < 1; i = i + 1 { } return 0; }",
            false, Mutation::ForConstMissingInitializer),
        "C-style loop const declaration requires an initializer");

    std::printf("\n%d/%d tests passed\n", total - failed, total);
    return failed == 0 ? 0 : 1;
}
