
#include "parser.hpp"
#include "arena.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <string_view>
#include <vector>

// ============================================================
// Test utilities
// ============================================================

struct TokenSpec {
    TokenKind kind;
    std::string_view text;
};

static std::vector<Token> make_tokens(
    std::initializer_list<TokenSpec> specifications
) {
    std::vector<Token> tokens;

    std::size_t offset = 0;

    for (const TokenSpec& specification : specifications) {
        SourceLocation location{
            1,
            static_cast<std::uint32_t>(offset + 1),
            static_cast<std::uint32_t>(offset)
        };

        tokens.push_back(Token{
            specification.kind,
            specification.text,
            location
        });

        offset += specification.text.size() + 1;
    }

    SourceLocation eof_location{
        1,
        static_cast<std::uint32_t>(offset + 1),
        static_cast<std::uint32_t>(offset)
    };

    tokens.push_back(Token{
        TokenKind::EndOfFile,
        {},
        eof_location
    });

    return tokens;
}

static bool run_parse(
    const std::vector<Token>& tokens,
    Arena* arena,
    Parser* parser,
    Program* program
) {
    if (!arena_init(arena)) {
        return false;
    }

    if (!parser_init(
        parser,
        tokens.data(),
                     tokens.size(),
                     arena
    )) {
        arena_destroy(arena);
        return false;
    }

    return parse_program(parser, program);
}

// ============================================================
// Test reporting
// ============================================================

static int tests_run = 0;
static int tests_passed = 0;

static void report_test(
    const char* name,
    bool passed
) {
    ++tests_run;

    if (passed) {
        ++tests_passed;
        std::printf("[PASS] %s\n", name);
    } else {
        std::printf("[FAIL] %s\n", name);
    }
}

// ============================================================
// 1. Empty program
// ============================================================

static void test_empty_program() {
    std::vector<Token> tokens = make_tokens({});

    Arena arena{};
    Parser parser{};
    Program program{};

    const bool parsed = run_parse(
        tokens,
        &arena,
        &parser,
        &program
    );

    const bool passed =
    parsed &&
    !parser.has_error &&
    program.declaration_count == 0;

    report_test("empty program", passed);

    arena_destroy(&arena);
}

// ============================================================
// 2. Primitive type alias
// ============================================================

static void test_primitive_type_alias() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwType, "type"},
        {TokenKind::Identifier, "Number"},
        {TokenKind::Equal, "="},
        {TokenKind::KwI32, "i32"},
        {TokenKind::Semicolon, ";"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};

    const bool parsed = run_parse(
        tokens,
        &arena,
        &parser,
        &program
    );

    bool passed =
    parsed &&
    !parser.has_error &&
    program.declaration_count == 1;

    if (passed) {
        Decl* declaration = program.declarations[0];

        passed =
        declaration->kind == DeclKind::TypeAlias &&
        declaration->data.type_alias.name == "Number" &&
        declaration->data.type_alias.target_type->kind ==
        TypeKind::Primitive &&
        declaration->data.type_alias.target_type->data.primitive ==
        PrimitiveType::I32;
    }

    report_test("primitive type alias", passed);

    arena_destroy(&arena);
}

// ============================================================
// 3. Pointer type alias
// ============================================================

static void test_pointer_type_alias() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwType, "type"},
        {TokenKind::Identifier, "NumberPtr"},
        {TokenKind::Equal, "="},
        {TokenKind::Star, "*"},
        {TokenKind::KwI32, "i32"},
        {TokenKind::Semicolon, ";"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};

    const bool parsed = run_parse(
        tokens,
        &arena,
        &parser,
        &program
    );

    bool passed =
    parsed &&
    !parser.has_error &&
    program.declaration_count == 1;

    if (passed) {
        TypeNode* type =
        program.declarations[0]->data.type_alias.target_type;

        passed =
        type->kind == TypeKind::Pointer &&
        type->data.pointer.pointee->kind == TypeKind::Primitive &&
        type->data.pointer.pointee->data.primitive ==
        PrimitiveType::I32;
    }

    report_test("pointer type alias", passed);

    arena_destroy(&arena);
}

// ============================================================
// 4. Function type alias
// ============================================================

static void test_function_type_alias() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwType, "type"},
        {TokenKind::Identifier, "Add"},
        {TokenKind::Equal, "="},
        {TokenKind::KwFn, "fn"},
        {TokenKind::LeftParen, "("},
                                            {TokenKind::KwI32, "i32"},
                                            {TokenKind::Comma, ","},
                                            {TokenKind::KwI32, "i32"},
                                            {TokenKind::RightParen, ")"},
                                            {TokenKind::Arrow, "->"},
                                            {TokenKind::KwI32, "i32"},
                                            {TokenKind::Semicolon, ";"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};

    const bool parsed = run_parse(
        tokens,
        &arena,
        &parser,
        &program
    );

    bool passed =
    parsed &&
    !parser.has_error &&
    program.declaration_count == 1;

    if (passed) {
        TypeNode* type =
        program.declarations[0]->data.type_alias.target_type;

        passed =
        type->kind == TypeKind::Function &&
        type->data.function.parameter_count == 2 &&
        type->data.function.return_type->kind ==
        TypeKind::Primitive &&
        type->data.function.return_type->data.primitive ==
        PrimitiveType::I32;
    }

    report_test("function type alias", passed);

    arena_destroy(&arena);
}

// ============================================================
// 5. Alias chaining
// ============================================================

static void test_alias_chaining() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwType, "type"},
        {TokenKind::Identifier, "A"},
        {TokenKind::Equal, "="},
        {TokenKind::KwI32, "i32"},
        {TokenKind::Semicolon, ";"},

        {TokenKind::KwType, "type"},
        {TokenKind::Identifier, "B"},
        {TokenKind::Equal, "="},
        {TokenKind::Identifier, "A"},
        {TokenKind::Semicolon, ";"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};

    const bool parsed = run_parse(
        tokens,
        &arena,
        &parser,
        &program
    );

    bool passed =
    parsed &&
    !parser.has_error &&
    program.declaration_count == 2;

    if (passed) {
        Decl* first = program.declarations[0];
        Decl* second = program.declarations[1];

        TypeNode* second_type =
        second->data.type_alias.target_type;

        passed =
        first->kind == DeclKind::TypeAlias &&
        second->kind == DeclKind::TypeAlias &&
        first->data.type_alias.name == "A" &&
        second->data.type_alias.name == "B" &&
        second_type->kind == TypeKind::Named &&
        second_type->data.named.name == "A";
    }

    report_test("alias chaining", passed);

    arena_destroy(&arena);
}

// ============================================================
// 6. Simple structure
// ============================================================

static void test_simple_struct() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwType, "type"},
        {TokenKind::Identifier, "Vec2"},
        {TokenKind::Equal, "="},
        {TokenKind::KwStruct, "struct"},
        {TokenKind::LeftBrace, "{"},

        {TokenKind::Identifier, "x"},
        {TokenKind::Colon, ":"},
        {TokenKind::KwI32, "i32"},
        {TokenKind::Semicolon, ";"},

        {TokenKind::Identifier, "y"},
        {TokenKind::Colon, ":"},
        {TokenKind::KwI32, "i32"},
        {TokenKind::Semicolon, ";"},

        {TokenKind::RightBrace, "}"},
        {TokenKind::Semicolon, ";"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};

    const bool parsed = run_parse(
        tokens,
        &arena,
        &parser,
        &program
    );

    bool passed =
    parsed &&
    !parser.has_error &&
    program.declaration_count == 1;

    if (passed) {
        Decl* declaration = program.declarations[0];

        passed =
        declaration->kind == DeclKind::Struct &&
        declaration->data.structure.name == "Vec2" &&
        declaration->data.structure.field_count == 2;

        if (passed) {
            FieldDecl* fields =
            declaration->data.structure.fields;

            passed =
            fields[0].name == "x" &&
            fields[1].name == "y" &&
            fields[0].type->kind == TypeKind::Primitive &&
            fields[1].type->kind == TypeKind::Primitive;
        }
    }

    report_test("simple structure", passed);

    arena_destroy(&arena);
}

// ============================================================
// 7. Structure containing a pointer to itself
// ============================================================

static void test_self_pointer_struct() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwType, "type"},
        {TokenKind::Identifier, "Node"},
        {TokenKind::Equal, "="},
        {TokenKind::KwStruct, "struct"},
        {TokenKind::LeftBrace, "{"},

        {TokenKind::Identifier, "next"},
        {TokenKind::Colon, ":"},
        {TokenKind::Star, "*"},
        {TokenKind::Identifier, "Node"},
        {TokenKind::Semicolon, ";"},

        {TokenKind::RightBrace, "}"},
        {TokenKind::Semicolon, ";"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};

    const bool parsed = run_parse(
        tokens,
        &arena,
        &parser,
        &program
    );

    bool passed =
    parsed &&
    !parser.has_error &&
    program.declaration_count == 1;

    if (passed) {
        Decl* declaration = program.declarations[0];

        passed =
        declaration->kind == DeclKind::Struct &&
        declaration->data.structure.field_count == 1;

        if (passed) {
            FieldDecl* field =
            &declaration->data.structure.fields[0];

            passed =
            field->name == "next" &&
            field->type->kind == TypeKind::Pointer &&
            field->type->data.pointer.pointee->kind ==
            TypeKind::Named &&
            field->type->data.pointer.pointee->data.named.name ==
            "Node";
        }
    }

    report_test("self-pointer structure", passed);

    arena_destroy(&arena);
}

// ============================================================
// 8. Unknown type rejection
// ============================================================

static void test_unknown_type_rejection() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwType, "type"},
        {TokenKind::Identifier, "A"},
        {TokenKind::Equal, "="},
        {TokenKind::Identifier, "Unknown"},
        {TokenKind::Semicolon, ";"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};

    const bool parsed = run_parse(
        tokens,
        &arena,
        &parser,
        &program
    );

    const bool passed =
    !parsed &&
    parser.has_error;

    report_test("unknown type rejection", passed);

    arena_destroy(&arena);
}

// ============================================================
// 9. Duplicate type rejection
// ============================================================

static void test_duplicate_type_rejection() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwType, "type"},
        {TokenKind::Identifier, "A"},
        {TokenKind::Equal, "="},
        {TokenKind::KwI32, "i32"},
        {TokenKind::Semicolon, ";"},

        {TokenKind::KwType, "type"},
        {TokenKind::Identifier, "A"},
        {TokenKind::Equal, "="},
        {TokenKind::KwU64, "u64"},
        {TokenKind::Semicolon, ";"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};

    const bool parsed = run_parse(
        tokens,
        &arena,
        &parser,
        &program
    );

    const bool passed =
    !parsed &&
    parser.has_error;

    report_test("duplicate type rejection", passed);

    arena_destroy(&arena);
}

// ============================================================
// 10. Missing semicolon rejection
// ============================================================

static void test_missing_semicolon_rejection() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwType, "type"},
        {TokenKind::Identifier, "A"},
        {TokenKind::Equal, "="},
        {TokenKind::KwI32, "i32"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};

    const bool parsed = run_parse(
        tokens,
        &arena,
        &parser,
        &program
    );

    const bool passed =
    !parsed &&
    parser.has_error;

    report_test("missing semicolon rejection", passed);

    arena_destroy(&arena);
}



// ============================================================
// Additional parser tests: declarations, expressions, statements
// ============================================================

// 11. Global mutable variable with initializer.
static void test_global_variable() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwLet, "let"},
        {TokenKind::Identifier, "count"},
        {TokenKind::Colon, ":"},
        {TokenKind::KwI32, "i32"},
        {TokenKind::Equal, "="},
        {TokenKind::IntegerLiteral, "42"},
        {TokenKind::Semicolon, ";"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};

    const bool parsed = run_parse(tokens, &arena, &parser, &program);
    bool passed = parsed && !parser.has_error
    && program.declaration_count == 1;

    if (passed) {
        Decl* declaration = program.declarations[0];
        passed = declaration->kind == DeclKind::Variable
        && declaration->data.variable.variable_kind == VariableKind::Let
        && declaration->data.variable.name == "count"
        && declaration->data.variable.type->kind == TypeKind::Primitive
        && declaration->data.variable.type->data.primitive == PrimitiveType::I32
        && declaration->data.variable.initializer != nullptr
        && declaration->data.variable.initializer->kind == ExprKind::IntegerLiteral;
    }

    report_test("global variable declaration", passed);
    arena_destroy(&arena);
}

// 12. Global constant with initializer.
static void test_global_constant() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwConst, "const"},
        {TokenKind::Identifier, "limit"},
        {TokenKind::Colon, ":"},
        {TokenKind::KwU64, "u64"},
        {TokenKind::Equal, "="},
        {TokenKind::IntegerLiteral, "100"},
        {TokenKind::Semicolon, ";"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};

    const bool parsed = run_parse(tokens, &arena, &parser, &program);
    bool passed = parsed && !parser.has_error
    && program.declaration_count == 1;

    if (passed) {
        Decl* declaration = program.declarations[0];
        passed = declaration->kind == DeclKind::Variable
        && declaration->data.variable.variable_kind == VariableKind::Const
        && declaration->data.variable.name == "limit"
        && declaration->data.variable.initializer != nullptr;
    }

    report_test("global constant declaration", passed);
    arena_destroy(&arena);
}

// 13. Function declaration, parameters, and return statement.
static void test_function_declaration() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwFn, "fn"},
        {TokenKind::Identifier, "add"},
        {TokenKind::LeftParen, "("},
                                            {TokenKind::Identifier, "a"},
                                            {TokenKind::Colon, ":"},
                                            {TokenKind::KwI32, "i32"},
                                            {TokenKind::Comma, ","},
                                            {TokenKind::Identifier, "b"},
                                            {TokenKind::Colon, ":"},
                                            {TokenKind::KwI32, "i32"},
                                            {TokenKind::RightParen, ")"},
                                            {TokenKind::Arrow, "->"},
                                            {TokenKind::KwI32, "i32"},
                                            {TokenKind::LeftBrace, "{"},
                                            {TokenKind::KwReturn, "return"},
                                            {TokenKind::Identifier, "a"},
                                            {TokenKind::Plus, "+"},
                                            {TokenKind::Identifier, "b"},
                                            {TokenKind::Semicolon, ";"},
                                            {TokenKind::RightBrace, "}"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};

    const bool parsed = run_parse(tokens, &arena, &parser, &program);
    bool passed = parsed && !parser.has_error
    && program.declaration_count == 1;

    if (passed) {
        Decl* declaration = program.declarations[0];
        passed = declaration->kind == DeclKind::Function
        && declaration->data.function.name == "add"
        && declaration->data.function.parameter_count == 2
        && declaration->data.function.parameters[0].name == "a"
        && declaration->data.function.parameters[1].name == "b"
        && declaration->data.function.return_type->kind == TypeKind::Primitive
        && declaration->data.function.return_type->data.primitive == PrimitiveType::I32
        && declaration->data.function.body != nullptr
        && declaration->data.function.body->kind == StmtKind::Block;

        if (passed) {
            Stmt* body = declaration->data.function.body;
            passed = body->data.block.statement_count == 1;

            if (passed) {
                Stmt* return_statement = body->data.block.statements[0];
                passed = return_statement->kind == StmtKind::Return
                && return_statement->data.return_statement.value != nullptr
                && return_statement->data.return_statement.value->kind == ExprKind::Binary;
            }
        }
    }

    report_test("function declaration and return", passed);
    arena_destroy(&arena);
}

// 14. Binary operator precedence: multiplication binds tighter than addition.
static void test_binary_precedence() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwFn, "fn"},
        {TokenKind::Identifier, "calculate"},
        {TokenKind::LeftParen, "("},
                                            {TokenKind::RightParen, ")"},
                                            {TokenKind::Arrow, "->"},
                                            {TokenKind::KwI32, "i32"},
                                            {TokenKind::LeftBrace, "{"},
                                            {TokenKind::KwReturn, "return"},
                                            {TokenKind::Identifier, "a"},
                                            {TokenKind::Plus, "+"},
                                            {TokenKind::Identifier, "b"},
                                            {TokenKind::Star, "*"},
                                            {TokenKind::Identifier, "c"},
                                            {TokenKind::Semicolon, ";"},
                                            {TokenKind::RightBrace, "}"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};

    const bool parsed = run_parse(tokens, &arena, &parser, &program);
    bool passed = parsed && !parser.has_error
    && program.declaration_count == 1;

    if (passed) {
        Stmt* body = program.declarations[0]->data.function.body;
        Stmt* return_statement = body->data.block.statements[0];

        Expr* expression = return_statement->data.return_statement.value;
        passed = expression->kind == ExprKind::Binary
        && expression->data.binary.op == TokenKind::Plus
        && expression->data.binary.left->kind == ExprKind::Identifier
        && expression->data.binary.right->kind == ExprKind::Binary
        && expression->data.binary.right->data.binary.op == TokenKind::Star;
    }

    report_test("binary operator precedence", passed);
    arena_destroy(&arena);
}

// 15. Assignment is right-associative.
static void test_assignment_right_associativity() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwFn, "fn"},
        {TokenKind::Identifier, "assign"},
        {TokenKind::LeftParen, "("},
                                            {TokenKind::RightParen, ")"},
                                            {TokenKind::Arrow, "->"},
                                            {TokenKind::KwVoid, "void"},
                                            {TokenKind::LeftBrace, "{"},
                                            {TokenKind::Identifier, "a"},
                                            {TokenKind::Equal, "="},
                                            {TokenKind::Identifier, "b"},
                                            {TokenKind::Equal, "="},
                                            {TokenKind::Identifier, "c"},
                                            {TokenKind::Semicolon, ";"},
                                            {TokenKind::RightBrace, "}"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};

    const bool parsed = run_parse(tokens, &arena, &parser, &program);
    bool passed = parsed && !parser.has_error
    && program.declaration_count == 1;

    if (passed) {
        Stmt* body = program.declarations[0]->data.function.body;
        Stmt* expression_statement = body->data.block.statements[0];
        Expr* expression = expression_statement->data.expression.expression;

        passed = expression_statement->kind == StmtKind::Expression
        && expression->kind == ExprKind::Assignment
        && expression->data.assignment.target->kind == ExprKind::Identifier
        && expression->data.assignment.value->kind == ExprKind::Assignment
        && expression->data.assignment.value->data.assignment.target->kind
        == ExprKind::Identifier;
    }

    report_test("assignment right-associativity", passed);
    arena_destroy(&arena);
}

// 16. Cast and sizeof expression construction.
static void test_cast_and_sizeof() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwFn, "fn"},
        {TokenKind::Identifier, "size_value"},
        {TokenKind::LeftParen, "("},
                                            {TokenKind::RightParen, ")"},
                                            {TokenKind::Arrow, "->"},
                                            {TokenKind::KwI64, "i64"},
                                            {TokenKind::LeftBrace, "{"},
                                            {TokenKind::KwReturn, "return"},
                                            {TokenKind::LeftParen, "("},
                                            {TokenKind::KwI64, "i64"},
                                            {TokenKind::RightParen, ")"},
                                            {TokenKind::KwSizeof, "sizeof"},
                                            {TokenKind::LeftParen, "("},
                                            {TokenKind::KwI32, "i32"},
                                            {TokenKind::RightParen, ")"},
                                            {TokenKind::Semicolon, ";"},
                                            {TokenKind::RightBrace, "}"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};

    const bool parsed = run_parse(tokens, &arena, &parser, &program);
    bool passed = parsed && !parser.has_error
    && program.declaration_count == 1;

    if (passed) {
        Stmt* body = program.declarations[0]->data.function.body;
        Stmt* return_statement = body->data.block.statements[0];
        Expr* expression = return_statement->data.return_statement.value;

        passed = expression->kind == ExprKind::Cast
        && expression->data.cast.target_type->kind == TypeKind::Primitive
        && expression->data.cast.target_type->data.primitive == PrimitiveType::I64
        && expression->data.cast.operand->kind == ExprKind::Sizeof
        && expression->data.cast.operand->data.sizeof_expr.type->kind
        == TypeKind::Primitive
        && expression->data.cast.operand->data.sizeof_expr.type->data.primitive
        == PrimitiveType::I32;
    }

    report_test("cast and sizeof expressions", passed);
    arena_destroy(&arena);
}

// 17. Conditional statement with an else branch.
static void test_if_else_statement() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwFn, "fn"},
        {TokenKind::Identifier, "choose"},
        {TokenKind::LeftParen, "("},
                                            {TokenKind::RightParen, ")"},
                                            {TokenKind::Arrow, "->"},
                                            {TokenKind::KwVoid, "void"},
                                            {TokenKind::LeftBrace, "{"},
                                            {TokenKind::KwIf, "if"},
                                            {TokenKind::KwTrue, "true"},
                                            {TokenKind::LeftBrace, "{"},
                                            {TokenKind::KwReturn, "return"},
                                            {TokenKind::Semicolon, ";"},
                                            {TokenKind::RightBrace, "}"},
                                            {TokenKind::KwElse, "else"},
                                            {TokenKind::LeftBrace, "{"},
                                            {TokenKind::KwReturn, "return"},
                                            {TokenKind::Semicolon, ";"},
                                            {TokenKind::RightBrace, "}"},
                                            {TokenKind::RightBrace, "}"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};

    const bool parsed = run_parse(tokens, &arena, &parser, &program);
    bool passed = parsed && !parser.has_error
    && program.declaration_count == 1;

    if (passed) {
        Stmt* body = program.declarations[0]->data.function.body;
        Stmt* conditional = body->data.block.statements[0];

        passed = conditional->kind == StmtKind::If
        && conditional->data.if_statement.condition->kind == ExprKind::BooleanLiteral
        && conditional->data.if_statement.then_branch->kind == StmtKind::Block
        && conditional->data.if_statement.else_branch != nullptr
        && conditional->data.if_statement.else_branch->kind == StmtKind::Block;
    }

    report_test("if/else statement", passed);
    arena_destroy(&arena);
}

// 18. C-style for loop with break and continue.
static void test_c_style_for_loop() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwFn, "fn"},
        {TokenKind::Identifier, "iterate"},
        {TokenKind::LeftParen, "("},
                                            {TokenKind::RightParen, ")"},
                                            {TokenKind::Arrow, "->"},
                                            {TokenKind::KwVoid, "void"},
                                            {TokenKind::LeftBrace, "{"},
                                            {TokenKind::KwFor, "for"},
                                            {TokenKind::KwLet, "let"},
                                            {TokenKind::Identifier, "i"},
                                            {TokenKind::Colon, ":"},
                                            {TokenKind::KwI32, "i32"},
                                            {TokenKind::Equal, "="},
                                            {TokenKind::IntegerLiteral, "0"},
                                            {TokenKind::Semicolon, ";"},
                                            {TokenKind::Identifier, "i"},
                                            {TokenKind::Less, "<"},
                                            {TokenKind::IntegerLiteral, "10"},
                                            {TokenKind::Semicolon, ";"},
                                            {TokenKind::Identifier, "i"},
                                            {TokenKind::Equal, "="},
                                            {TokenKind::Identifier, "i"},
                                            {TokenKind::Plus, "+"},
                                            {TokenKind::IntegerLiteral, "1"},
                                            {TokenKind::LeftBrace, "{"},
                                            {TokenKind::KwIf, "if"},
                                            {TokenKind::KwTrue, "true"},
                                            {TokenKind::LeftBrace, "{"},
                                            {TokenKind::KwContinue, "continue"},
                                            {TokenKind::Semicolon, ";"},
                                            {TokenKind::RightBrace, "}"},
                                            {TokenKind::KwBreak, "break"},
                                            {TokenKind::Semicolon, ";"},
                                            {TokenKind::RightBrace, "}"},
                                            {TokenKind::RightBrace, "}"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};

    const bool parsed = run_parse(tokens, &arena, &parser, &program);
    bool passed = parsed && !parser.has_error
    && program.declaration_count == 1;

    if (passed) {
        Stmt* body = program.declarations[0]->data.function.body;
        Stmt* loop = body->data.block.statements[0];

        passed = loop->kind == StmtKind::ForCStyle
        && loop->data.c_style_for.initializer.kind
        == ForInitializerKind::VariableDeclaration
        && loop->data.c_style_for.condition != nullptr
        && loop->data.c_style_for.update != nullptr
        && loop->data.c_style_for.body->kind == StmtKind::Block;
    }

    report_test("C-style for loop with loop control", passed);
    arena_destroy(&arena);
}

// 19. Condition-based for loop.
static void test_condition_for_loop() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwFn, "fn"},
        {TokenKind::Identifier, "wait"},
        {TokenKind::LeftParen, "("},
                                            {TokenKind::RightParen, ")"},
                                            {TokenKind::Arrow, "->"},
                                            {TokenKind::KwVoid, "void"},
                                            {TokenKind::LeftBrace, "{"},
                                            {TokenKind::KwFor, "for"},
                                            {TokenKind::KwTrue, "true"},
                                            {TokenKind::LeftBrace, "{"},
                                            {TokenKind::KwBreak, "break"},
                                            {TokenKind::Semicolon, ";"},
                                            {TokenKind::RightBrace, "}"},
                                            {TokenKind::RightBrace, "}"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};

    const bool parsed = run_parse(tokens, &arena, &parser, &program);
    bool passed = parsed && !parser.has_error
    && program.declaration_count == 1;

    if (passed) {
        Stmt* body = program.declarations[0]->data.function.body;
        Stmt* loop = body->data.block.statements[0];

        passed = loop->kind == StmtKind::ForCondition
        && loop->data.condition_for.condition->kind == ExprKind::BooleanLiteral
        && loop->data.condition_for.body->kind == StmtKind::Block;
    }

    report_test("condition-based for loop", passed);
    arena_destroy(&arena);
}

// 20. Missing function-body closing brace is rejected.
static void test_missing_function_brace_rejection() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwFn, "fn"},
        {TokenKind::Identifier, "broken"},
        {TokenKind::LeftParen, "("},
                                            {TokenKind::RightParen, ")"},
                                            {TokenKind::Arrow, "->"},
                                            {TokenKind::KwVoid, "void"},
                                            {TokenKind::LeftBrace, "{"},
                                            {TokenKind::KwReturn, "return"},
                                            {TokenKind::Semicolon, ";"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};

    const bool parsed = run_parse(tokens, &arena, &parser, &program);
    const bool passed = !parsed && parser.has_error;

    report_test("missing function brace rejection", passed);
    arena_destroy(&arena);
}

// 21. Missing expression in initializer is rejected.
static void test_missing_initializer_expression_rejection() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwLet, "let"},
        {TokenKind::Identifier, "value"},
        {TokenKind::Colon, ":"},
        {TokenKind::KwI32, "i32"},
        {TokenKind::Equal, "="},
        {TokenKind::Semicolon, ";"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};

    const bool parsed = run_parse(tokens, &arena, &parser, &program);
    const bool passed = !parsed && parser.has_error;

    report_test("missing initializer expression rejection", passed);
    arena_destroy(&arena);
}



// ============================================================
// Stage 9A: expression parser hardening
// ============================================================

// Logical AND binds more tightly than logical OR.
static void test_logical_operator_precedence() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwFn, "fn"}, {TokenKind::Identifier, "logic"},
        {TokenKind::LeftParen, "("}, {TokenKind::RightParen, ")"},
                                            {TokenKind::Arrow, "->"}, {TokenKind::KwBool, "bool"},
                                            {TokenKind::LeftBrace, "{"}, {TokenKind::KwReturn, "return"},
                                            {TokenKind::Identifier, "a"}, {TokenKind::LogicalOr, "||"},
                                            {TokenKind::Identifier, "b"}, {TokenKind::LogicalAnd, "&&"},
                                            {TokenKind::Identifier, "c"}, {TokenKind::Semicolon, ";"},
                                            {TokenKind::RightBrace, "}"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};
    const bool parsed = run_parse(tokens, &arena, &parser, &program);
    bool passed = parsed && !parser.has_error && program.declaration_count == 1;

    if (passed) {
        Expr* expression = program.declarations[0]->data.function.body
        ->data.block.statements[0]->data.return_statement.value;
        passed = expression->kind == ExprKind::Binary
        && expression->data.binary.op == TokenKind::LogicalOr
        && expression->data.binary.right->kind == ExprKind::Binary
        && expression->data.binary.right->data.binary.op == TokenKind::LogicalAnd;
    }

    report_test("logical operator precedence", passed);
    arena_destroy(&arena);
}

// Bitwise AND binds more tightly than XOR, which binds more tightly than OR.
static void test_bitwise_operator_precedence() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwFn, "fn"}, {TokenKind::Identifier, "bits"},
        {TokenKind::LeftParen, "("}, {TokenKind::RightParen, ")"},
                                            {TokenKind::Arrow, "->"}, {TokenKind::KwI32, "i32"},
                                            {TokenKind::LeftBrace, "{"}, {TokenKind::KwReturn, "return"},
                                            {TokenKind::Identifier, "a"}, {TokenKind::Pipe, "|"},
                                            {TokenKind::Identifier, "b"}, {TokenKind::Caret, "^"},
                                            {TokenKind::Identifier, "c"}, {TokenKind::Ampersand, "&"},
                                            {TokenKind::Identifier, "d"}, {TokenKind::Semicolon, ";"},
                                            {TokenKind::RightBrace, "}"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};
    const bool parsed = run_parse(tokens, &arena, &parser, &program);
    bool passed = parsed && !parser.has_error && program.declaration_count == 1;

    if (passed) {
        Expr* expression = program.declarations[0]->data.function.body
        ->data.block.statements[0]->data.return_statement.value;
        Expr* xor_expression = expression->data.binary.right;
        Expr* and_expression = xor_expression->data.binary.right;

        passed = expression->kind == ExprKind::Binary
        && expression->data.binary.op == TokenKind::Pipe
        && xor_expression->kind == ExprKind::Binary
        && xor_expression->data.binary.op == TokenKind::Caret
        && and_expression->kind == ExprKind::Binary
        && and_expression->data.binary.op == TokenKind::Ampersand;
    }

    report_test("bitwise operator precedence", passed);
    arena_destroy(&arena);
}

// Additive operators bind more tightly than shifts; shifts bind more tightly
// than relational operators.
static void test_relational_shift_additive_precedence() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwFn, "fn"}, {TokenKind::Identifier, "ordering"},
        {TokenKind::LeftParen, "("}, {TokenKind::RightParen, ")"},
                                            {TokenKind::Arrow, "->"}, {TokenKind::KwBool, "bool"},
                                            {TokenKind::LeftBrace, "{"}, {TokenKind::KwReturn, "return"},
                                            {TokenKind::Identifier, "a"}, {TokenKind::Less, "<"},
                                            {TokenKind::Identifier, "b"}, {TokenKind::ShiftLeft, "<<"},
                                            {TokenKind::Identifier, "c"}, {TokenKind::Plus, "+"},
                                            {TokenKind::Identifier, "d"}, {TokenKind::Semicolon, ";"},
                                            {TokenKind::RightBrace, "}"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};
    const bool parsed = run_parse(tokens, &arena, &parser, &program);
    bool passed = parsed && !parser.has_error && program.declaration_count == 1;

    if (passed) {
        Expr* expression = program.declarations[0]->data.function.body
        ->data.block.statements[0]->data.return_statement.value;
        Expr* shift_expression = expression->data.binary.right;

        passed = expression->kind == ExprKind::Binary
        && expression->data.binary.op == TokenKind::Less
        && shift_expression->kind == ExprKind::Binary
        && shift_expression->data.binary.op == TokenKind::ShiftLeft
        && shift_expression->data.binary.right->kind == ExprKind::Binary
        && shift_expression->data.binary.right->data.binary.op == TokenKind::Plus;
    }

    report_test("relational, shift and additive precedence", passed);
    arena_destroy(&arena);
}

// Multiplication binds more tightly than addition, and division binds at
// the same level as multiplication.
static void test_multiplicative_precedence() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwFn, "fn"}, {TokenKind::Identifier, "arithmetic"},
        {TokenKind::LeftParen, "("}, {TokenKind::RightParen, ")"},
                                            {TokenKind::Arrow, "->"}, {TokenKind::KwI32, "i32"},
                                            {TokenKind::LeftBrace, "{"}, {TokenKind::KwReturn, "return"},
                                            {TokenKind::Identifier, "a"}, {TokenKind::Plus, "+"},
                                            {TokenKind::Identifier, "b"}, {TokenKind::Star, "*"},
                                            {TokenKind::Identifier, "c"}, {TokenKind::Slash, "/"},
                                            {TokenKind::Identifier, "d"}, {TokenKind::Semicolon, ";"},
                                            {TokenKind::RightBrace, "}"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};
    const bool parsed = run_parse(tokens, &arena, &parser, &program);
    bool passed = parsed && !parser.has_error && program.declaration_count == 1;

    if (passed) {
        Expr* expression = program.declarations[0]->data.function.body
        ->data.block.statements[0]->data.return_statement.value;
        Expr* division = expression->data.binary.right;

        passed = expression->kind == ExprKind::Binary
        && expression->data.binary.op == TokenKind::Plus
        && division->kind == ExprKind::Binary
        && division->data.binary.op == TokenKind::Slash
        && division->data.binary.left->kind == ExprKind::Binary
        && division->data.binary.left->data.binary.op == TokenKind::Star
        && division->data.binary.right->kind == ExprKind::Identifier;
    }

    report_test("multiplicative precedence", passed);
    arena_destroy(&arena);
}

// Operators at one binary precedence level associate left-to-right.
static void test_binary_left_associativity() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwFn, "fn"}, {TokenKind::Identifier, "subtract"},
        {TokenKind::LeftParen, "("}, {TokenKind::RightParen, ")"},
                                            {TokenKind::Arrow, "->"}, {TokenKind::KwI32, "i32"},
                                            {TokenKind::LeftBrace, "{"}, {TokenKind::KwReturn, "return"},
                                            {TokenKind::Identifier, "a"}, {TokenKind::Minus, "-"},
                                            {TokenKind::Identifier, "b"}, {TokenKind::Minus, "-"},
                                            {TokenKind::Identifier, "c"}, {TokenKind::Semicolon, ";"},
                                            {TokenKind::RightBrace, "}"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};
    const bool parsed = run_parse(tokens, &arena, &parser, &program);
    bool passed = parsed && !parser.has_error && program.declaration_count == 1;

    if (passed) {
        Expr* expression = program.declarations[0]->data.function.body
        ->data.block.statements[0]->data.return_statement.value;

        passed = expression->kind == ExprKind::Binary
        && expression->data.binary.op == TokenKind::Minus
        && expression->data.binary.left->kind == ExprKind::Binary
        && expression->data.binary.left->data.binary.op == TokenKind::Minus
        && expression->data.binary.right->kind == ExprKind::Identifier;
    }

    report_test("binary left associativity", passed);
    arena_destroy(&arena);
}

// Postfix field access binds more tightly than unary dereference:
// *ptr.field must become *(ptr.field).
static void test_unary_postfix_precedence() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwFn, "fn"}, {TokenKind::Identifier, "dereference"},
        {TokenKind::LeftParen, "("}, {TokenKind::RightParen, ")"},
                                            {TokenKind::Arrow, "->"}, {TokenKind::KwI32, "i32"},
                                            {TokenKind::LeftBrace, "{"}, {TokenKind::KwReturn, "return"},
                                            {TokenKind::Star, "*"}, {TokenKind::Identifier, "ptr"},
                                            {TokenKind::Dot, "."}, {TokenKind::Identifier, "field"},
                                            {TokenKind::Semicolon, ";"}, {TokenKind::RightBrace, "}"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};
    const bool parsed = run_parse(tokens, &arena, &parser, &program);
    bool passed = parsed && !parser.has_error && program.declaration_count == 1;

    if (passed) {
        Expr* expression = program.declarations[0]->data.function.body
        ->data.block.statements[0]->data.return_statement.value;

        passed = expression->kind == ExprKind::Unary
        && expression->data.unary.op == TokenKind::Star
        && expression->data.unary.operand->kind == ExprKind::FieldAccess
        && expression->data.unary.operand->data.field_access.field_name == "field";
    }

    report_test("unary and postfix precedence", passed);
    arena_destroy(&arena);
}

// Calls and field accesses may be chained as postfix suffixes.
static void test_chained_calls_and_field_access() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwFn, "fn"}, {TokenKind::Identifier, "chain"},
        {TokenKind::LeftParen, "("}, {TokenKind::RightParen, ")"},
                                            {TokenKind::Arrow, "->"}, {TokenKind::KwI32, "i32"},
                                            {TokenKind::LeftBrace, "{"}, {TokenKind::KwReturn, "return"},
                                            {TokenKind::Identifier, "factory"}, {TokenKind::LeftParen, "("},
                                            {TokenKind::RightParen, ")"}, {TokenKind::Dot, "."},
                                            {TokenKind::Identifier, "field"}, {TokenKind::LeftParen, "("},
                                            {TokenKind::Identifier, "argument"}, {TokenKind::RightParen, ")"},
                                            {TokenKind::Dot, "."}, {TokenKind::Identifier, "value"},
                                            {TokenKind::Semicolon, ";"}, {TokenKind::RightBrace, "}"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};
    const bool parsed = run_parse(tokens, &arena, &parser, &program);
    bool passed = parsed && !parser.has_error && program.declaration_count == 1;

    if (passed) {
        Expr* expression = program.declarations[0]->data.function.body
        ->data.block.statements[0]->data.return_statement.value;

        passed = expression->kind == ExprKind::FieldAccess
        && expression->data.field_access.field_name == "value"
        && expression->data.field_access.object->kind == ExprKind::Call
        && expression->data.field_access.object->data.call.callee->kind
        == ExprKind::FieldAccess
        && expression->data.field_access.object->data.call.callee
        ->data.field_access.field_name == "field"
        && expression->data.field_access.object->data.call.callee
        ->data.field_access.object->kind == ExprKind::Call;
    }

    report_test("chained calls and field access", passed);
    arena_destroy(&arena);
}


// ============================================================
// Stage 9B: type ambiguity, control-flow edges, and storage growth
// ============================================================

// A previously declared alias is recognized as a cast type and sizeof type.
static void test_named_type_cast_and_sizeof() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwType, "type"},
        {TokenKind::Identifier, "Count"},
        {TokenKind::Equal, "="},
        {TokenKind::KwI64, "i64"},
        {TokenKind::Semicolon, ";"},
        {TokenKind::KwFn, "fn"},
        {TokenKind::Identifier, "convert"},
        {TokenKind::LeftParen, "("},
                                            {TokenKind::Identifier, "value"},
                                            {TokenKind::Colon, ":"},
                                            {TokenKind::KwI32, "i32"},
                                            {TokenKind::RightParen, ")"},
                                            {TokenKind::Arrow, "->"},
                                            {TokenKind::Identifier, "Count"},
                                            {TokenKind::LeftBrace, "{"},
                                            {TokenKind::KwReturn, "return"},
                                            {TokenKind::LeftParen, "("},
                                            {TokenKind::Identifier, "Count"},
                                            {TokenKind::RightParen, ")"},
                                            {TokenKind::Identifier, "value"},
                                            {TokenKind::Plus, "+"},
                                            {TokenKind::KwSizeof, "sizeof"},
                                            {TokenKind::LeftParen, "("},
                                            {TokenKind::Identifier, "Count"},
                                            {TokenKind::RightParen, ")"},
                                            {TokenKind::Semicolon, ";"},
                                            {TokenKind::RightBrace, "}"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};
    const bool parsed = run_parse(tokens, &arena, &parser, &program);
    bool passed = parsed && !parser.has_error && program.declaration_count == 2;

    if (passed) {
        Expr* expression = program.declarations[1]->data.function.body
        ->data.block.statements[0]->data.return_statement.value;
        passed = expression->kind == ExprKind::Binary
        && expression->data.binary.left->kind == ExprKind::Cast
        && expression->data.binary.left->data.cast.target_type->kind == TypeKind::Named
        && expression->data.binary.left->data.cast.target_type->data.named.name == "Count"
        && expression->data.binary.right->kind == ExprKind::Sizeof
        && expression->data.binary.right->data.sizeof_expr.type->kind == TypeKind::Named;
    }

    report_test("named type cast and sizeof", passed);
    arena_destroy(&arena);
}

// Pointer and function types are both valid cast target types.
static void test_pointer_and_function_type_casts() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwType, "type"}, {TokenKind::Identifier, "Callback"},
        {TokenKind::Equal, "="}, {TokenKind::KwFn, "fn"},
        {TokenKind::LeftParen, "("}, {TokenKind::KwI32, "i32"},
                                            {TokenKind::RightParen, ")"}, {TokenKind::Arrow, "->"},
                                            {TokenKind::KwI32, "i32"}, {TokenKind::Semicolon, ";"},
                                            {TokenKind::KwFn, "fn"}, {TokenKind::Identifier, "casts"},
                                            {TokenKind::LeftParen, "("}, {TokenKind::Identifier, "ptr"},
                                            {TokenKind::Colon, ":"}, {TokenKind::Star, "*"},
                                            {TokenKind::KwI32, "i32"}, {TokenKind::Comma, ","},
                                            {TokenKind::Identifier, "callback"}, {TokenKind::Colon, ":"},
                                            {TokenKind::Identifier, "Callback"}, {TokenKind::RightParen, ")"},
                                            {TokenKind::Arrow, "->"}, {TokenKind::KwVoid, "void"},
                                            {TokenKind::LeftBrace, "{"},
                                            {TokenKind::KwLet, "let"}, {TokenKind::Identifier, "p"},
                                            {TokenKind::Colon, ":"}, {TokenKind::Star, "*"},
                                            {TokenKind::KwI32, "i32"}, {TokenKind::Equal, "="},
                                            {TokenKind::LeftParen, "("}, {TokenKind::Star, "*"},
                                            {TokenKind::KwI32, "i32"}, {TokenKind::RightParen, ")"},
                                            {TokenKind::Identifier, "ptr"}, {TokenKind::Semicolon, ";"},
                                            {TokenKind::KwLet, "let"}, {TokenKind::Identifier, "f"},
                                            {TokenKind::Colon, ":"}, {TokenKind::Identifier, "Callback"},
                                            {TokenKind::Equal, "="}, {TokenKind::LeftParen, "("},
                                            {TokenKind::KwFn, "fn"}, {TokenKind::LeftParen, "("},
                                            {TokenKind::KwI32, "i32"}, {TokenKind::RightParen, ")"},
                                            {TokenKind::Arrow, "->"}, {TokenKind::KwI32, "i32"},
                                            {TokenKind::RightParen, ")"}, {TokenKind::Identifier, "callback"},
                                            {TokenKind::Semicolon, ";"},
                                            {TokenKind::KwReturn, "return"}, {TokenKind::Semicolon, ";"},
                                            {TokenKind::RightBrace, "}"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};
    const bool parsed = run_parse(tokens, &arena, &parser, &program);
    bool passed = parsed && !parser.has_error && program.declaration_count == 2;

    if (passed) {
        Stmt* body = program.declarations[1]->data.function.body;
        Expr* pointer_cast = body->data.block.statements[0]
        ->data.variable_declaration.initializer;
        Expr* function_cast = body->data.block.statements[1]
        ->data.variable_declaration.initializer;
        passed = pointer_cast->kind == ExprKind::Cast
        && pointer_cast->data.cast.target_type->kind == TypeKind::Pointer
        && function_cast->kind == ExprKind::Cast
        && function_cast->data.cast.target_type->kind == TypeKind::Function;
    }

    report_test("pointer and function type casts", passed);
    arena_destroy(&arena);
}

// An identifier that is not a known type remains an ordinary expression name.
static void test_identifier_not_misclassified_as_type() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwFn, "fn"}, {TokenKind::Identifier, "identity"},
        {TokenKind::LeftParen, "("}, {TokenKind::Identifier, "value"},
                                            {TokenKind::Colon, ":"}, {TokenKind::KwI32, "i32"},
                                            {TokenKind::RightParen, ")"}, {TokenKind::Arrow, "->"},
                                            {TokenKind::KwI32, "i32"}, {TokenKind::LeftBrace, "{"},
                                            {TokenKind::KwReturn, "return"}, {TokenKind::LeftParen, "("},
                                            {TokenKind::Identifier, "value"}, {TokenKind::Plus, "+"},
                                            {TokenKind::IntegerLiteral, "1"}, {TokenKind::RightParen, ")"},
                                            {TokenKind::Semicolon, ";"}, {TokenKind::RightBrace, "}"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};
    const bool parsed = run_parse(tokens, &arena, &parser, &program);
    bool passed = parsed && !parser.has_error && program.declaration_count == 1;

    if (passed) {
        Expr* expression = program.declarations[0]->data.function.body
        ->data.block.statements[0]->data.return_statement.value;
        passed = expression->kind == ExprKind::Binary
        && expression->data.binary.left->kind == ExprKind::Identifier;
    }

    report_test("ordinary identifier not misclassified as type", passed);
    arena_destroy(&arena);
}

// else-if is represented as an If statement in the preceding else branch.
static void test_else_if_chain() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwFn, "fn"}, {TokenKind::Identifier, "select"},
        {TokenKind::LeftParen, "("}, {TokenKind::RightParen, ")"},
                                            {TokenKind::Arrow, "->"}, {TokenKind::KwVoid, "void"},
                                            {TokenKind::LeftBrace, "{"},
                                            {TokenKind::KwIf, "if"}, {TokenKind::KwTrue, "true"},
                                            {TokenKind::LeftBrace, "{"}, {TokenKind::RightBrace, "}"},
                                            {TokenKind::KwElse, "else"}, {TokenKind::KwIf, "if"},
                                            {TokenKind::KwFalse, "false"}, {TokenKind::LeftBrace, "{"},
                                            {TokenKind::RightBrace, "}"}, {TokenKind::KwElse, "else"},
                                            {TokenKind::LeftBrace, "{"}, {TokenKind::RightBrace, "}"},
                                            {TokenKind::RightBrace, "}"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};
    const bool parsed = run_parse(tokens, &arena, &parser, &program);
    bool passed = parsed && !parser.has_error && program.declaration_count == 1;

    if (passed) {
        Stmt* conditional = program.declarations[0]->data.function.body
        ->data.block.statements[0];
        passed = conditional->kind == StmtKind::If
        && conditional->data.if_statement.else_branch != nullptr
        && conditional->data.if_statement.else_branch->kind == StmtKind::If
        && conditional->data.if_statement.else_branch
        ->data.if_statement.else_branch->kind == StmtKind::Block;
    }

    report_test("else-if chain", passed);
    arena_destroy(&arena);
}

// C-style for permits all three clauses to be omitted.
static void test_c_style_for_all_clauses_omitted() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwFn, "fn"}, {TokenKind::Identifier, "forever"},
        {TokenKind::LeftParen, "("}, {TokenKind::RightParen, ")"},
                                            {TokenKind::Arrow, "->"}, {TokenKind::KwVoid, "void"},
                                            {TokenKind::LeftBrace, "{"}, {TokenKind::KwFor, "for"},
                                            {TokenKind::Semicolon, ";"}, {TokenKind::Semicolon, ";"},
                                            {TokenKind::LeftBrace, "{"}, {TokenKind::KwBreak, "break"},
                                            {TokenKind::Semicolon, ";"}, {TokenKind::RightBrace, "}"},
                                            {TokenKind::RightBrace, "}"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};
    const bool parsed = run_parse(tokens, &arena, &parser, &program);
    bool passed = parsed && !parser.has_error && program.declaration_count == 1;

    if (passed) {
        Stmt* loop = program.declarations[0]->data.function.body
        ->data.block.statements[0];
        passed = loop->kind == StmtKind::ForCStyle
        && loop->data.c_style_for.initializer.kind == ForInitializerKind::None
        && loop->data.c_style_for.condition == nullptr
        && loop->data.c_style_for.update == nullptr;
    }

    report_test("C-style for with all clauses omitted", passed);
    arena_destroy(&arena);
}


// A C-style loop may omit its initializer and update while retaining a condition.
static void test_c_style_for_partial_optional_clauses() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwFn, "fn"}, {TokenKind::Identifier, "bounded"},
        {TokenKind::LeftParen, "("}, {TokenKind::RightParen, ")"},
                                            {TokenKind::Arrow, "->"}, {TokenKind::KwVoid, "void"},
                                            {TokenKind::LeftBrace, "{"}, {TokenKind::KwFor, "for"},
                                            {TokenKind::Semicolon, ";"}, {TokenKind::Identifier, "ready"},
                                            {TokenKind::Semicolon, ";"}, {TokenKind::LeftBrace, "{"},
                                            {TokenKind::KwBreak, "break"}, {TokenKind::Semicolon, ";"},
                                            {TokenKind::RightBrace, "}"}, {TokenKind::RightBrace, "}"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};
    const bool parsed = run_parse(tokens, &arena, &parser, &program);
    bool passed = parsed && !parser.has_error && program.declaration_count == 1;

    if (passed) {
        Stmt* loop = program.declarations[0]->data.function.body
        ->data.block.statements[0];
        passed = loop->kind == StmtKind::ForCStyle
        && loop->data.c_style_for.initializer.kind == ForInitializerKind::None
        && loop->data.c_style_for.condition != nullptr
        && loop->data.c_style_for.update == nullptr;
    }

    report_test("C-style for with partially omitted clauses", passed);
    arena_destroy(&arena);
}

// Type-name storage starts at eight entries and must grow for more aliases.
static void test_type_name_storage_growth() {
    std::vector<Token> tokens;
    for (std::size_t i = 0; i < 12; ++i) {
        tokens.push_back(Token{TokenKind::KwType, "type", SourceLocation{1, 1, 0}});
        const std::string_view names[] = {
            "T0", "T1", "T2", "T3", "T4", "T5",
            "T6", "T7", "T8", "T9", "T10", "T11"
        };
        tokens.push_back(Token{TokenKind::Identifier, names[i], SourceLocation{1, 1, 0}});
        tokens.push_back(Token{TokenKind::Equal, "=", SourceLocation{1, 1, 0}});
        if (i == 0) {
            tokens.push_back(Token{TokenKind::KwI32, "i32", SourceLocation{1, 1, 0}});
        } else {
            tokens.push_back(Token{TokenKind::Identifier, names[i - 1], SourceLocation{1, 1, 0}});
        }
        tokens.push_back(Token{TokenKind::Semicolon, ";", SourceLocation{1, 1, 0}});
    }
    tokens.push_back(Token{TokenKind::EndOfFile, {}, SourceLocation{1, 1, 0}});

    Arena arena{};
    Parser parser{};
    Program program{};
    const bool parsed = run_parse(tokens, &arena, &parser, &program);
    const bool passed = parsed && !parser.has_error
    && program.declaration_count == 12
    && parser.type_name_count == 12
    && parser.type_name_capacity >= 12;

    report_test("type-name storage growth", passed);
    arena_destroy(&arena);
}


// ============================================================
// Stage 9C: parser stress tests and failure invariants
// ============================================================

static void append_token(
    std::vector<Token>* tokens,
    TokenKind kind,
    std::string_view text
) {
    const std::size_t offset = tokens->empty()
    ? 0
    : static_cast<std::size_t>(tokens->back().location.offset) +
    tokens->back().text.size() + 1;

    tokens->push_back(Token{
        kind,
        text,
        SourceLocation{
            1,
            static_cast<std::uint32_t>(offset + 1),
                      static_cast<std::uint32_t>(offset)
        }
    });
}

static void append_eof(std::vector<Token>* tokens) {
    const std::size_t offset = tokens->empty()
    ? 0
    : static_cast<std::size_t>(tokens->back().location.offset) +
    tokens->back().text.size() + 1;

    tokens->push_back(Token{
        TokenKind::EndOfFile,
        {},
        SourceLocation{
            1,
            static_cast<std::uint32_t>(offset + 1),
                      static_cast<std::uint32_t>(offset)
        }
    });
}

static void test_statement_array_growth() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwFn, "fn"},
        {TokenKind::Identifier, "many"},
        {TokenKind::LeftParen, "("},
                                            {TokenKind::RightParen, ")"},
                                            {TokenKind::Arrow, "->"},
                                            {TokenKind::KwVoid, "void"},
                                            {TokenKind::LeftBrace, "{"}
    });

    tokens.pop_back(); // Replace the helper's EOF with the function body.
    for (std::size_t i = 0; i < 24; ++i) {
        append_token(&tokens, TokenKind::KwLet, "let");
        append_token(&tokens, TokenKind::Identifier, "value");
        append_token(&tokens, TokenKind::Colon, ":");
        append_token(&tokens, TokenKind::KwI32, "i32");
        append_token(&tokens, TokenKind::Equal, "=");
        append_token(&tokens, TokenKind::IntegerLiteral, "1");
        append_token(&tokens, TokenKind::Semicolon, ";");
    }
    append_token(&tokens, TokenKind::RightBrace, "}");
    append_eof(&tokens);

    Arena arena{};
    Parser parser{};
    Program program{};
    const bool parsed = run_parse(tokens, &arena, &parser, &program);
    bool passed = parsed && !parser.has_error && program.declaration_count == 1;

    if (passed) {
        const Stmt* body = program.declarations[0]->data.function.body;
        passed = body->kind == StmtKind::Block &&
        body->data.block.statement_count == 24;
    }

    report_test("statement array growth", passed);
    arena_destroy(&arena);
}

static void test_parameter_array_growth() {
    std::vector<Token> tokens;
    append_token(&tokens, TokenKind::KwFn, "fn");
    append_token(&tokens, TokenKind::Identifier, "many_parameters");
    append_token(&tokens, TokenKind::LeftParen, "(");
    for (std::size_t i = 0; i < 12; ++i) {
        if (i != 0) append_token(&tokens, TokenKind::Comma, ",");
        append_token(&tokens, TokenKind::Identifier, "p");
        append_token(&tokens, TokenKind::Colon, ":");
        append_token(&tokens, TokenKind::KwI32, "i32");
    }
    append_token(&tokens, TokenKind::RightParen, ")");
    append_token(&tokens, TokenKind::Arrow, "->");
    append_token(&tokens, TokenKind::KwVoid, "void");
    append_token(&tokens, TokenKind::LeftBrace, "{");
    append_token(&tokens, TokenKind::RightBrace, "}");
    append_eof(&tokens);

    Arena arena{};
    Parser parser{};
    Program program{};
    const bool parsed = run_parse(tokens, &arena, &parser, &program);
    const bool passed = parsed && !parser.has_error &&
    program.declaration_count == 1 &&
    program.declarations[0]->data.function.parameter_count == 12;

    report_test("function parameter array growth", passed);
    arena_destroy(&arena);
}

static void test_structure_field_array_growth() {
    std::vector<Token> tokens;
    append_token(&tokens, TokenKind::KwType, "type");
    append_token(&tokens, TokenKind::Identifier, "Large");
    append_token(&tokens, TokenKind::Equal, "=");
    append_token(&tokens, TokenKind::KwStruct, "struct");
    append_token(&tokens, TokenKind::LeftBrace, "{");
    for (std::size_t i = 0; i < 12; ++i) {
        append_token(&tokens, TokenKind::Identifier, "field");
        append_token(&tokens, TokenKind::Colon, ":");
        append_token(&tokens, TokenKind::KwI32, "i32");
        append_token(&tokens, TokenKind::Semicolon, ";");
    }
    append_token(&tokens, TokenKind::RightBrace, "}");
    append_token(&tokens, TokenKind::Semicolon, ";");
    append_eof(&tokens);

    Arena arena{};
    Parser parser{};
    Program program{};
    const bool parsed = run_parse(tokens, &arena, &parser, &program);
    const bool passed = parsed && !parser.has_error &&
    program.declaration_count == 1 &&
    program.declarations[0]->kind == DeclKind::Struct &&
    program.declarations[0]->data.structure.field_count == 12;

    report_test("structure field array growth", passed);
    arena_destroy(&arena);
}

static void test_declaration_array_growth() {
    std::vector<Token> tokens;
    for (std::size_t i = 0; i < 20; ++i) {
        append_token(&tokens, TokenKind::KwLet, "let");
        append_token(&tokens, TokenKind::Identifier, "global");
        append_token(&tokens, TokenKind::Colon, ":");
        append_token(&tokens, TokenKind::KwI32, "i32");
        append_token(&tokens, TokenKind::Equal, "=");
        append_token(&tokens, TokenKind::IntegerLiteral, "0");
        append_token(&tokens, TokenKind::Semicolon, ";");
    }
    append_eof(&tokens);

    Arena arena{};
    Parser parser{};
    Program program{};
    const bool parsed = run_parse(tokens, &arena, &parser, &program);
    const bool passed = parsed && !parser.has_error &&
    program.declaration_count == 20;

    report_test("top-level declaration array growth", passed);
    arena_destroy(&arena);
}

static void test_nested_block_parsing() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwFn, "fn"},
        {TokenKind::Identifier, "nested"},
        {TokenKind::LeftParen, "("},
                                            {TokenKind::RightParen, ")"},
                                            {TokenKind::Arrow, "->"},
                                            {TokenKind::KwVoid, "void"}
    });
    tokens.pop_back();
    for (std::size_t i = 0; i < 32; ++i) {
        append_token(&tokens, TokenKind::LeftBrace, "{");
    }
    for (std::size_t i = 0; i < 32; ++i) {
        append_token(&tokens, TokenKind::RightBrace, "}");
    }
    append_eof(&tokens);

    Arena arena{};
    Parser parser{};
    Program program{};
    const bool parsed = run_parse(tokens, &arena, &parser, &program);
    bool passed = parsed && !parser.has_error && program.declaration_count == 1;
    const Stmt* block = passed ? program.declarations[0]->data.function.body : nullptr;

    for (std::size_t i = 0; passed && i < 31; ++i) {
        passed = block != nullptr && block->kind == StmtKind::Block &&
        block->data.block.statement_count == 1;
        if (passed) block = block->data.block.statements[0];
    }
    if (passed) passed = block != nullptr && block->kind == StmtKind::Block &&
        block->data.block.statement_count == 0;

    report_test("32-level nested blocks", passed);
    arena_destroy(&arena);
}

static bool parse_malformed_function(
    std::initializer_list<TokenSpec> body_tokens,
    Parser* parser,
    Arena* arena
) {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwFn, "fn"},
        {TokenKind::Identifier, "bad"},
        {TokenKind::LeftParen, "("},
                                            {TokenKind::RightParen, ")"},
                                            {TokenKind::Arrow, "->"},
                                            {TokenKind::KwVoid, "void"},
                                            {TokenKind::LeftBrace, "{"}
    });
    tokens.pop_back();
    for (const TokenSpec& spec : body_tokens) {
        append_token(&tokens, spec.kind, spec.text);
    }
    append_token(&tokens, TokenKind::RightBrace, "}");
    append_eof(&tokens);

    Program program{};
    if (!arena_init(arena)) return false;
    if (!parser_init(parser, tokens.data(), tokens.size(), arena)) {
        arena_destroy(arena);
        return false;
    }
    return !parse_program(parser, &program) && parser->has_error &&
    !parser->error.message.empty();
}

static void test_missing_binary_operand_rejection() {
    Arena arena{};
    Parser parser{};
    const bool passed = parse_malformed_function({
        {TokenKind::KwLet, "let"},
        {TokenKind::Identifier, "x"},
        {TokenKind::Colon, ":"},
        {TokenKind::KwI32, "i32"},
        {TokenKind::Equal, "="},
        {TokenKind::IntegerLiteral, "1"},
        {TokenKind::Plus, "+"},
        {TokenKind::Semicolon, ";"}
    }, &parser, &arena);
    report_test("missing binary operand rejection", passed);
    arena_destroy(&arena);
}

static void test_missing_call_argument_rejection() {
    Arena arena{};
    Parser parser{};
    const bool passed = parse_malformed_function({
        {TokenKind::Identifier, "call"},
        {TokenKind::LeftParen, "("},
                                                 {TokenKind::Comma, ","},
                                                 {TokenKind::RightParen, ")"},
                                                 {TokenKind::Semicolon, ";"}
    }, &parser, &arena);
    report_test("missing call argument rejection", passed);
    arena_destroy(&arena);
}

static void test_missing_parenthesis_rejection() {
    Arena arena{};
    Parser parser{};
    const bool passed = parse_malformed_function({
        {TokenKind::Identifier, "call"},
        {TokenKind::LeftParen, "("},
                                                 {TokenKind::IntegerLiteral, "1"},
                                                 {TokenKind::Semicolon, ";"}
    }, &parser, &arena);
    report_test("missing closing parenthesis rejection", passed);
    arena_destroy(&arena);
}

static void test_first_error_preservation() {
    Arena arena{};
    Parser parser{};
    const bool failed = parse_malformed_function({
        {TokenKind::KwLet, "let"},
        {TokenKind::Identifier, "x"},
        {TokenKind::Colon, ":"},
        {TokenKind::KwI32, "i32"},
        {TokenKind::Equal, "="},
        {TokenKind::Semicolon, ";"}
    }, &parser, &arena);

    const SourceLocation first_location = parser.error.location;
    const std::string_view first_message = parser.error.message;
    Program second_program{};
    const bool second_failed = !parse_program(&parser, &second_program);
    const bool passed = failed && second_failed && parser.has_error &&
    parser.error.location.offset == first_location.offset &&
    parser.error.message == first_message;

    report_test("first parser error preserved", passed);
    arena_destroy(&arena);
}

static void test_empty_structure_and_parameter_list() {
    std::vector<Token> tokens = make_tokens({
        {TokenKind::KwType, "type"},
        {TokenKind::Identifier, "Empty"},
        {TokenKind::Equal, "="},
        {TokenKind::KwStruct, "struct"},
        {TokenKind::LeftBrace, "{"},
        {TokenKind::RightBrace, "}"},
        {TokenKind::Semicolon, ";"},
        {TokenKind::KwFn, "fn"},
        {TokenKind::Identifier, "no_args"},
        {TokenKind::LeftParen, "("},
                                            {TokenKind::RightParen, ")"},
                                            {TokenKind::Arrow, "->"},
                                            {TokenKind::KwVoid, "void"},
                                            {TokenKind::LeftBrace, "{"},
                                            {TokenKind::RightBrace, "}"}
    });

    Arena arena{};
    Parser parser{};
    Program program{};
    const bool parsed = run_parse(tokens, &arena, &parser, &program);
    const bool passed = parsed && !parser.has_error &&
    program.declaration_count == 2 &&
    program.declarations[0]->data.structure.field_count == 0 &&
    program.declarations[1]->data.function.parameter_count == 0;

    report_test("empty structure and parameter list", passed);
    arena_destroy(&arena);
}

// ============================================================
// Test runner
// ============================================================

int main() {
    test_empty_program();
    test_primitive_type_alias();
    test_pointer_type_alias();
    test_function_type_alias();
    test_alias_chaining();
    test_simple_struct();
    test_self_pointer_struct();
    test_unknown_type_rejection();
    test_duplicate_type_rejection();
    test_missing_semicolon_rejection();
    test_global_variable();
    test_global_constant();
    test_function_declaration();
    test_binary_precedence();
    test_assignment_right_associativity();
    test_cast_and_sizeof();
    test_if_else_statement();
    test_c_style_for_loop();
    test_condition_for_loop();
    test_missing_function_brace_rejection();
    test_missing_initializer_expression_rejection();
    test_logical_operator_precedence();
    test_bitwise_operator_precedence();
    test_relational_shift_additive_precedence();
    test_multiplicative_precedence();
    test_binary_left_associativity();
    test_unary_postfix_precedence();
    test_chained_calls_and_field_access();
    test_named_type_cast_and_sizeof();
    test_pointer_and_function_type_casts();
    test_identifier_not_misclassified_as_type();
    test_else_if_chain();
    test_c_style_for_all_clauses_omitted();
    test_c_style_for_partial_optional_clauses();
    test_type_name_storage_growth();
    test_statement_array_growth();
    test_parameter_array_growth();
    test_structure_field_array_growth();
    test_declaration_array_growth();
    test_nested_block_parsing();
    test_missing_binary_operand_rejection();
    test_missing_call_argument_rejection();
    test_missing_parenthesis_rejection();
    test_first_error_preservation();
    test_empty_structure_and_parameter_list();

    std::printf(
        "\nParser tests: %d/%d passed\n",
        tests_passed,
        tests_run
    );

    return tests_passed == tests_run ? 0 : 1;
}
