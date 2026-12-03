#include "sema_verify.hpp"

#include <cstdio>

static int failures = 0;
static int tests = 0;

static void check(bool condition, const char* name) {
    ++tests;
    if (condition) {
        std::printf("[PASS] %s\n", name);
    } else {
        std::printf("[FAIL] %s\n", name);
        ++failures;
    }
}

int main() {
    SemVerificationError error{};
    check(!sema_verify_program(nullptr, nullptr, nullptr, nullptr, &error)
        && error.kind == SemVerificationErrorKind::InvalidArgument,
        "null verification inputs are rejected");

    Program program{};
    SemSymbolTable symbols{};
    SemTypeContext types{};
    SemStructContext structures{};
    SemDeclarationContext declarations{};
    declarations.types = &types;
    declarations.structures = &structures;
    declarations.symbols = &symbols;

    SemResolutionContext resolution{};
    resolution.declarations = &declarations;
    resolution.program = &program;

    SemExpressionContext expressions{};
    expressions.declarations = &declarations;
    expressions.resolution = &resolution;

    check(sema_verify_program(&program, &declarations, &resolution,
        &expressions, &error),
        "empty program with matching semantic contexts is accepted");

    Program other_program{};
    check(!sema_verify_program(&other_program, &declarations, &resolution,
        &expressions, &error)
        && error.kind == SemVerificationErrorKind::InvalidArgument,
        "mismatched program and resolution context are rejected");

    Program malformed_program{};
    malformed_program.declaration_count = 1;
    check(!sema_verify_program(&malformed_program, &declarations, &resolution,
        &expressions, &error)
        && error.kind == SemVerificationErrorKind::InvalidArgument,
        "missing declaration array is rejected");


    /* Exercise a real function body and expression side-table entry. */
    SemType integer_type{};
    integer_type.kind = SemTypeKind::Primitive;
    integer_type.data.primitive = PrimitiveType::I32;

    SemType function_type{};
    function_type.kind = SemTypeKind::Function;
    function_type.data.function.parameter_types = nullptr;
    function_type.data.function.parameter_count = 0;
    function_type.data.function.return_type = &integer_type;

    Expr literal{};
    literal.kind = ExprKind::IntegerLiteral;
    literal.location = SourceLocation{1, 10, 9};
    literal.data.integer_literal.text = "7";

    Stmt return_statement{};
    return_statement.kind = StmtKind::Return;
    return_statement.location = SourceLocation{1, 3, 2};
    return_statement.data.return_statement.value = &literal;

    Stmt* body_statements[] = {&return_statement};
    Stmt body{};
    body.kind = StmtKind::Block;
    body.data.block.statements = body_statements;
    body.data.block.statement_count = 1;

    Parameter* parameters = nullptr;
    Decl function_declaration{};
    function_declaration.kind = DeclKind::Function;
    function_declaration.location = SourceLocation{1, 1, 0};
    function_declaration.data.function.name = "main";
    function_declaration.data.function.parameters = parameters;
    function_declaration.data.function.parameter_count = 0;
    function_declaration.data.function.return_type = nullptr;
    function_declaration.data.function.body = &body;
    Decl* declarations_array[] = {&function_declaration};
    Program function_program{declarations_array, 1};

    SemSymbol function_symbol{};
    function_symbol.name = "main";
    function_symbol.kind = SemSymbolKind::Function;
    function_symbol.type = &function_type;
    function_symbol.declaration = &function_declaration;
    SemRegisteredFunction registered_function{};
    registered_function.declaration = &function_declaration;
    registered_function.symbol = &function_symbol;
    registered_function.parameters = nullptr;
    registered_function.parameter_count = 0;
    registered_function.return_type = &integer_type;
    SemRegisteredFunction registered_functions[] = {registered_function};
    SemDeclarationContext function_declarations{};
    function_declarations.types = &types;
    function_declarations.structures = &structures;
    function_declarations.symbols = &symbols;
    function_declarations.functions = registered_functions;
    function_declarations.function_count = 1;

    SemResolutionContext function_resolution{};
    function_resolution.declarations = &function_declarations;
    function_resolution.program = &function_program;

    SemExpressionTypeEntry expression_entry{&literal, &integer_type};
    SemExpressionContext function_expressions{};
    function_expressions.declarations = &function_declarations;
    function_expressions.resolution = &function_resolution;
    function_expressions.entries = &expression_entry;
    function_expressions.entry_count = 1;

    check(sema_verify_program(&function_program, &function_declarations,
        &function_resolution, &function_expressions, &error),
        "typed function body with consistent registration is accepted");

    function_expressions.entry_count = 0;
    check(!sema_verify_program(&function_program, &function_declarations,
        &function_resolution, &function_expressions, &error)
        && error.kind == SemVerificationErrorKind::MissingExpressionType,
        "missing expression annotation is detected");

    std::printf("\n%d/%d tests passed\n", tests - failures, tests);
    return failures == 0 ? 0 : 1;
}
