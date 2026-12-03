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

static bool analyze(
    std::string_view source,
    SemExpressionError* expression_error,
    Program* program,
    SemExpressionContext* expression_context,
    Arena* arena
) {
    Lexer lexer{};
    lexer.source = source;
    LexerError lexer_error{};
    if (!tokenize(&lexer, &lexer_error)) return false;

    Parser parser{};
    if (!parser_init(&parser, lexer.tokens.data(), lexer.tokens.size(), arena)
        || !parse_program(&parser, program)) return false;

    SemTypeContext types{};
    SemStructContext structures{};
    SemSymbolTable symbols{};
    SemDeclarationContext declarations{};
    SemResolutionContext resolution{};
    if (!sema_type_context_init(&types, arena)
        || !sema_struct_context_init(&structures, &types)
        || !sema_symbols_init(&symbols, arena)
        || !sema_declarations_init(&declarations, arena, &types,
            &structures, &symbols)) return false;

    SemDeclarationError declaration_error{};
    if (!sema_register_program(&declarations, program, &declaration_error)
        || !sema_resolution_init(&resolution, arena, &declarations)) return false;
    SemResolutionError resolution_error{};
    if (!sema_resolve_program(&resolution, program, &resolution_error)
        || !sema_expression_context_init(expression_context, arena,
            &declarations, &resolution)) return false;

    return sema_type_program_expressions(expression_context, program,
        expression_error);
}

static bool run_case(std::string_view source, bool expected_success) {
    Arena arena{};
    if (!arena_init(&arena)) return false;
    Program program{};
    SemExpressionContext context{};
    SemExpressionError error{};
    const bool actual = analyze(source, &error, &program, &context, &arena);
    arena_destroy(&arena);
    return actual == expected_success;
}

int main() {
    check(run_case("fn main() -> i32 { let x: i64 = 1 + 2; return 0; }", true),
        "contextual integer literals inherit initializer type");
    check(run_case("fn main() -> i32 { let x: i32 = 1 + 2; return 0; }", true),
        "i32 arithmetic accepts matching operands");
    check(run_case("fn main() -> i32 { let x: i32 = 1; let y: i64 = 2; let z: i32 = x + y; return 0; }", false),
        "arithmetic rejects mixed resolved integer types");
    check(run_case("fn main() -> i32 { let x: bool = true && false; if (x) { return 1; } return 0; }", true),
        "logical operators and conditions require bool");
    check(run_case("fn main() -> i32 { let x: i32 = true + 1; return 0; }", false),
        "arithmetic rejects boolean operands");
    check(run_case("fn main() -> i32 { let value: i64 = 1; let result: i64 = value + 2; return 0; }", true),
        "integer literal adopts the type of a typed arithmetic operand");
    check(run_case("fn main() -> i32 { let value: i64 = 1; let result: bool = value < 2; return 0; }", true),
        "comparison result remains bool while literal adopts operand type");
    check(run_case("fn main() -> i32 { let x: i8 = 127; return 0; }", true),
        "contextual integer literal accepts signed maximum");
    check(run_case("fn main() -> i32 { let x: i8 = 128; return 0; }", false),
        "contextual integer literal rejects signed overflow");
    check(run_case("fn main() -> i32 { let x: u8 = 255; return 0; }", true),
        "contextual integer literal accepts unsigned maximum");
    check(run_case("fn main() -> i32 { let x: u8 = 256; return 0; }", false),
        "contextual integer literal rejects unsigned overflow");
    check(run_case("fn main() -> i32 { let x: i32 = -2147483648; return 0; }", true),
        "unary minus accepts signed minimum literal");
    check(run_case("fn main() -> i32 { let x: i32 = 2147483648; return 0; }", false),
        "positive signed overflow literal is rejected");
    check(run_case("fn main() -> i32 { let x: i32 = 1; x = 2; return x; }", true),
        "assignment to mutable local is accepted");
    check(run_case("fn main() -> i32 { const x: i32 = 1; x = 2; return x; }", false),
        "assignment to immutable local is rejected");
    check(run_case("fn add(a: i64, b: i64) -> i64 { return a + b; } fn main() -> i32 { let x: i64 = add(1, 2); return 0; }", true),
        "call arguments receive parameter contextual types");
    check(run_case("fn add(a: i32) -> i32 { return a; } fn main() -> i32 { return add(1, 2); }", false),
        "call rejects incorrect argument count");
    check(run_case("fn main() -> i32 { let x: i32 = 1; let y: i64 = (i64)x; return 0; }", true),
        "explicit integer cast is accepted");
    check(run_case("fn main() -> i32 { let x: bool = (bool)1; return 0; }", false),
        "integer-to-boolean cast is rejected");
    check(run_case("fn main() -> i32 { let x: u64 = sizeof(i32); return 0; }", true),
        "sizeof expression has u64 type");
    check(run_case("fn main() -> i32 { let x: u64 = sizeof(void); return 0; }", false),
        "sizeof void is rejected");
    check(run_case("fn main() -> i32 { let x: i32 = nullptr; return 0; }", false),
        "nullptr remains deferred pending conversion rules");

    std::printf("\n%d/%d tests passed\n", total - failed, total);
    return failed == 0 ? 0 : 1;
}
