#include "ast.hpp"
#include "arena.hpp"

#include <cstdio>

// ============================================================
// Test runner
// ============================================================

static int tests_passed = 0;
static int tests_failed = 0;

static void check(bool condition, const char* test_name) {
    if (condition) {
        ++tests_passed;
        std::printf("[PASS] %s\n", test_name);
    } else {
        ++tests_failed;
        std::printf("[FAIL] %s\n", test_name);
    }
}

static constexpr SourceLocation TEST_LOCATION = {
    10,
    5,
    42
};

static bool initialize_arena(Arena* arena) {
    return arena_init(arena);
}

// ============================================================
// Type construction tests
// ============================================================

static void test_primitive_type() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "primitive type");
        return;
    }

    TypeNode* type = nullptr;

    bool result = make_primitive_type(
        &arena,
        TEST_LOCATION,
        PrimitiveType::I32,
        &type
    );

    check(
        result &&
        type != nullptr &&
        type->kind == TypeKind::Primitive &&
        type->data.primitive == PrimitiveType::I32 &&
        type->location.offset == TEST_LOCATION.offset,
        "primitive type"
    );

    arena_destroy(&arena);
}

static void test_pointer_type() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "pointer type");
        return;
    }

    TypeNode* pointee = nullptr;
    TypeNode* pointer = nullptr;

    bool first = make_primitive_type(
        &arena,
        TEST_LOCATION,
        PrimitiveType::I64,
        &pointee
    );

    bool second = first && make_pointer_type(
        &arena,
        TEST_LOCATION,
        pointee,
        &pointer
    );

    check(
        second &&
        pointer != nullptr &&
        pointer->kind == TypeKind::Pointer &&
        pointer->data.pointer.pointee == pointee,
        "pointer type"
    );

    arena_destroy(&arena);
}

static void test_function_type() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "function type");
        return;
    }

    TypeNode* parameter_type = nullptr;
    TypeNode* return_type = nullptr;

    bool first = make_primitive_type(
        &arena,
        TEST_LOCATION,
        PrimitiveType::I32,
        &parameter_type
    );

    bool second = first && make_primitive_type(
        &arena,
        TEST_LOCATION,
        PrimitiveType::Bool,
        &return_type
    );

    TypeNode* parameter_types[] = {parameter_type};
    TypeNode* function_type = nullptr;

    bool third = second && make_function_type(
        &arena,
        TEST_LOCATION,
        parameter_types,
        1,
        return_type,
        &function_type
    );

    check(
        third &&
        function_type != nullptr &&
        function_type->kind == TypeKind::Function &&
        function_type->data.function.parameter_count == 1 &&
        function_type->data.function.parameter_types[0] == parameter_type &&
        function_type->data.function.return_type == return_type,
        "function type"
    );

    arena_destroy(&arena);
}

static void test_named_type() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "named type");
        return;
    }

    TypeNode* type = nullptr;

    bool result = make_named_type(
        &arena,
        TEST_LOCATION,
        "Vec2",
        &type
    );

    check(
        result &&
        type != nullptr &&
        type->kind == TypeKind::Named &&
        type->data.named.name == "Vec2",
        "named type"
    );

    arena_destroy(&arena);
}

// ============================================================
// Expression construction tests
// ============================================================

static void test_identifier_expr() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "identifier expression");
        return;
    }

    Expr* expression = nullptr;

    bool result = make_identifier_expr(
        &arena,
        TEST_LOCATION,
        "counter",
        &expression
    );

    check(
        result &&
        expression != nullptr &&
        expression->kind == ExprKind::Identifier &&
        expression->data.identifier.name == "counter",
        "identifier expression"
    );

    arena_destroy(&arena);
}

static void test_integer_literal_expr() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "integer literal expression");
        return;
    }

    Expr* expression = nullptr;

    bool result = make_integer_literal_expr(
        &arena,
        TEST_LOCATION,
        "12345",
        &expression
    );

    check(
        result &&
        expression != nullptr &&
        expression->kind == ExprKind::IntegerLiteral &&
        expression->data.integer_literal.text == "12345",
        "integer literal expression"
    );

    arena_destroy(&arena);
}

static void test_boolean_literal_expr() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "boolean literal expression");
        return;
    }

    Expr* expression = nullptr;

    bool result = make_boolean_literal_expr(
        &arena,
        TEST_LOCATION,
        true,
        &expression
    );

    check(
        result &&
        expression != nullptr &&
        expression->kind == ExprKind::BooleanLiteral &&
        expression->data.boolean_literal.value,
        "boolean literal expression"
    );

    arena_destroy(&arena);
}

static void test_nullptr_literal_expr() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "nullptr literal expression");
        return;
    }

    Expr* expression = nullptr;

    bool result = make_nullptr_literal_expr(
        &arena,
        TEST_LOCATION,
        &expression
    );

    check(
        result &&
        expression != nullptr &&
        expression->kind == ExprKind::NullptrLiteral,
        "nullptr literal expression"
    );

    arena_destroy(&arena);
}

static void test_unary_expr() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "unary expression");
        return;
    }

    Expr* operand = nullptr;
    Expr* expression = nullptr;

    bool first = make_integer_literal_expr(
        &arena,
        TEST_LOCATION,
        "10",
        &operand
    );

    bool second = first && make_unary_expr(
        &arena,
        TEST_LOCATION,
        TokenKind::Minus,
        operand,
        &expression
    );

    check(
        second &&
        expression != nullptr &&
        expression->kind == ExprKind::Unary &&
        expression->data.unary.op == TokenKind::Minus &&
        expression->data.unary.operand == operand,
        "unary expression"
    );

    arena_destroy(&arena);
}

static void test_binary_expr() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "binary expression");
        return;
    }

    Expr* left = nullptr;
    Expr* right = nullptr;
    Expr* expression = nullptr;

    bool first = make_integer_literal_expr(
        &arena, TEST_LOCATION, "10", &left
    );

    bool second = first && make_integer_literal_expr(
        &arena, TEST_LOCATION, "20", &right
    );

    bool third = second && make_binary_expr(
        &arena,
        TEST_LOCATION,
        TokenKind::Plus,
        left,
        right,
        &expression
    );

    check(
        third &&
        expression != nullptr &&
        expression->kind == ExprKind::Binary &&
        expression->data.binary.op == TokenKind::Plus &&
        expression->data.binary.left == left &&
        expression->data.binary.right == right,
        "binary expression"
    );

    arena_destroy(&arena);
}

static void test_assignment_expr() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "assignment expression");
        return;
    }

    Expr* target = nullptr;
    Expr* value = nullptr;
    Expr* expression = nullptr;

    bool first = make_identifier_expr(
        &arena, TEST_LOCATION, "x", &target
    );

    bool second = first && make_integer_literal_expr(
        &arena, TEST_LOCATION, "42", &value
    );

    bool third = second && make_assignment_expr(
        &arena,
        TEST_LOCATION,
        target,
        value,
        &expression
    );

    check(
        third &&
        expression != nullptr &&
        expression->kind == ExprKind::Assignment &&
        expression->data.assignment.target == target &&
        expression->data.assignment.value == value,
        "assignment expression"
    );

    arena_destroy(&arena);
}

static void test_call_expr() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "call expression");
        return;
    }

    Expr* callee = nullptr;
    Expr* argument = nullptr;
    Expr* arguments[] = {nullptr};
    Expr* expression = nullptr;

    bool first = make_identifier_expr(
        &arena, TEST_LOCATION, "calculate", &callee
    );

    bool second = first && make_integer_literal_expr(
        &arena, TEST_LOCATION, "100", &argument
    );

    arguments[0] = argument;

    bool third = second && make_call_expr(
        &arena,
        TEST_LOCATION,
        callee,
        arguments,
        1,
        &expression
    );

    check(
        third &&
        expression != nullptr &&
        expression->kind == ExprKind::Call &&
        expression->data.call.callee == callee &&
        expression->data.call.argument_count == 1 &&
        expression->data.call.arguments[0] == argument,
        "call expression"
    );

    arena_destroy(&arena);
}

static void test_field_access_expr() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "field access expression");
        return;
    }

    Expr* object = nullptr;
    Expr* expression = nullptr;

    bool first = make_identifier_expr(
        &arena, TEST_LOCATION, "position", &object
    );

    bool second = first && make_field_access_expr(
        &arena,
        TEST_LOCATION,
        object,
        "x",
        &expression
    );

    check(
        second &&
        expression != nullptr &&
        expression->kind == ExprKind::FieldAccess &&
        expression->data.field_access.object == object &&
        expression->data.field_access.field_name == "x",
        "field access expression"
    );

    arena_destroy(&arena);
}

static void test_cast_expr() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "cast expression");
        return;
    }

    TypeNode* target_type = nullptr;
    Expr* operand = nullptr;
    Expr* expression = nullptr;

    bool first = make_primitive_type(
        &arena, TEST_LOCATION, PrimitiveType::I64, &target_type
    );

    bool second = first && make_integer_literal_expr(
        &arena, TEST_LOCATION, "42", &operand
    );

    bool third = second && make_cast_expr(
        &arena,
        TEST_LOCATION,
        target_type,
        operand,
        &expression
    );

    check(
        third &&
        expression != nullptr &&
        expression->kind == ExprKind::Cast &&
        expression->data.cast.target_type == target_type &&
        expression->data.cast.operand == operand,
        "cast expression"
    );

    arena_destroy(&arena);
}

static void test_sizeof_expr() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "sizeof expression");
        return;
    }

    TypeNode* type = nullptr;
    Expr* expression = nullptr;

    bool first = make_primitive_type(
        &arena, TEST_LOCATION, PrimitiveType::I32, &type
    );

    bool second = first && make_sizeof_expr(
        &arena,
        TEST_LOCATION,
        type,
        &expression
    );

    check(
        second &&
        expression != nullptr &&
        expression->kind == ExprKind::Sizeof &&
        expression->data.sizeof_expr.type == type,
        "sizeof expression"
    );

    arena_destroy(&arena);
}


static void test_variable_decl_data() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "variable declaration data");
        return;
    }

    TypeNode* type = nullptr;

    bool first = make_primitive_type(
        &arena, TEST_LOCATION, PrimitiveType::I32, &type
    );

    VariableDeclData variable{};

    bool second = first && make_variable_decl_data(
        VariableKind::Let,
        "count",
        type,
        nullptr,
        &variable
    );

    check(
        second &&
        variable.variable_kind == VariableKind::Let &&
        variable.name == "count" &&
        variable.type == type &&
        variable.initializer == nullptr,
        "variable declaration data"
    );

    arena_destroy(&arena);
}

static void test_for_initializer_none() {
    ForInitializer initializer{};

    make_for_initializer_none(&initializer);

    check(
        initializer.kind == ForInitializerKind::None &&
        initializer.data.expression == nullptr,
        "empty for initializer"
    );
}

static void test_for_initializer_variable() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "variable for initializer");
        return;
    }

    TypeNode* type = nullptr;

    bool first = make_primitive_type(
        &arena, TEST_LOCATION, PrimitiveType::I32, &type
    );

    ForInitializer initializer{};

    bool second = first && make_for_initializer_variable(
        VariableKind::Let,
        "i",
        type,
        nullptr,
        &initializer
    );

    check(
        second &&
        initializer.kind == ForInitializerKind::VariableDeclaration &&
        initializer.data.variable.name == "i" &&
        initializer.data.variable.type == type,
        "variable for initializer"
    );

    arena_destroy(&arena);
}

static void test_for_initializer_expression() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "expression for initializer");
        return;
    }

    Expr* expression = nullptr;

    bool first = make_integer_literal_expr(
        &arena, TEST_LOCATION, "0", &expression
    );

    ForInitializer initializer{};

    bool second = first && make_for_initializer_expression(
        expression,
        &initializer
    );

    check(
        second &&
        initializer.kind == ForInitializerKind::Expression &&
        initializer.data.expression == expression,
        "expression for initializer"
    );

    arena_destroy(&arena);
}

// ============================================================
// Statement construction tests
// ============================================================

static void test_variable_decl_stmt() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "variable declaration statement");
        return;
    }

    TypeNode* type = nullptr;

    bool first = make_primitive_type(
        &arena, TEST_LOCATION, PrimitiveType::I32, &type
    );

    VariableDeclData variable{};

    bool second = first && make_variable_decl_data(
        VariableKind::Const,
        "limit",
        type,
        nullptr,
        &variable
    );

    Stmt* statement = nullptr;

    bool third = second && make_variable_decl_stmt(
        &arena,
        TEST_LOCATION,
        &variable,
        &statement
    );

    check(
        third &&
        statement != nullptr &&
        statement->kind == StmtKind::VariableDeclaration &&
        statement->data.variable_declaration.name == "limit",
        "variable declaration statement"
    );

    arena_destroy(&arena);
}

static void test_expression_stmt() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "expression statement");
        return;
    }

    Expr* expression = nullptr;

    bool first = make_integer_literal_expr(
        &arena, TEST_LOCATION, "10", &expression
    );

    Stmt* statement = nullptr;

    bool second = first && make_expression_stmt(
        &arena, TEST_LOCATION, expression, &statement
    );

    check(
        second &&
        statement != nullptr &&
        statement->kind == StmtKind::Expression &&
        statement->data.expression.expression == expression,
        "expression statement"
    );

    arena_destroy(&arena);
}

static void test_block_stmt() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "block statement");
        return;
    }

    Stmt* statements[1] = {};
    Stmt* block = nullptr;

    bool first = make_break_stmt(
        &arena, TEST_LOCATION, &statements[0]
    );

    bool second = first && make_block_stmt(
        &arena,
        TEST_LOCATION,
        statements,
        1,
        &block
    );

    check(
        second &&
        block != nullptr &&
        block->kind == StmtKind::Block &&
        block->data.block.statement_count == 1 &&
        block->data.block.statements[0] == statements[0],
        "block statement"
    );

    arena_destroy(&arena);
}

static void test_if_stmt() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "if statement");
        return;
    }

    Expr* condition = nullptr;
    Stmt* then_branch = nullptr;
    Stmt* else_branch = nullptr;
    Stmt* statement = nullptr;

    bool first = make_boolean_literal_expr(
        &arena, TEST_LOCATION, true, &condition
    );

    bool second = first && make_block_stmt(
        &arena, TEST_LOCATION, nullptr, 0, &then_branch
    );

    bool third = second && make_block_stmt(
        &arena, TEST_LOCATION, nullptr, 0, &else_branch
    );

    bool fourth = third && make_if_stmt(
        &arena,
        TEST_LOCATION,
        condition,
        then_branch,
        else_branch,
            &statement
    );

    check(
        fourth &&
        statement != nullptr &&
        statement->kind == StmtKind::If &&
        statement->data.if_statement.condition == condition &&
        statement->data.if_statement.then_branch == then_branch &&
        statement->data.if_statement.else_branch == else_branch,
        "if statement"
    );

    arena_destroy(&arena);
}

static void test_condition_for_stmt() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "condition-based for statement");
        return;
    }

    Expr* condition = nullptr;
    Stmt* body = nullptr;
    Stmt* statement = nullptr;

    bool first = make_boolean_literal_expr(
        &arena, TEST_LOCATION, true, &condition
    );

    bool second = first && make_block_stmt(
        &arena, TEST_LOCATION, nullptr, 0, &body
    );

    bool third = second && make_condition_for_stmt(
        &arena,
        TEST_LOCATION,
        condition,
        body,
        &statement
    );

    check(
        third &&
        statement != nullptr &&
        statement->kind == StmtKind::ForCondition &&
        statement->data.condition_for.condition == condition &&
        statement->data.condition_for.body == body,
        "condition-based for statement"
    );

    arena_destroy(&arena);
}

static void test_c_style_for_stmt() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "C-style for statement");
        return;
    }

    TypeNode* type = nullptr;
    Expr* condition = nullptr;
    Expr* update = nullptr;
    Stmt* body = nullptr;
    Stmt* statement = nullptr;

    bool first = make_primitive_type(
        &arena, TEST_LOCATION, PrimitiveType::I32, &type
    );

    ForInitializer initializer{};

    bool second = first && make_for_initializer_variable(
        VariableKind::Let,
        "i",
        type,
        nullptr,
        &initializer
    );

    bool third = second && make_boolean_literal_expr(
        &arena, TEST_LOCATION, true, &condition
    );

    bool fourth = third && make_integer_literal_expr(
        &arena, TEST_LOCATION, "1", &update
    );

    bool fifth = fourth && make_block_stmt(
        &arena, TEST_LOCATION, nullptr, 0, &body
    );

    bool sixth = fifth && make_c_style_for_stmt(
        &arena,
        TEST_LOCATION,
        &initializer,
        condition,
        update,
        body,
        &statement
    );

    check(
        sixth &&
        statement != nullptr &&
        statement->kind == StmtKind::ForCStyle &&
        statement->data.c_style_for.initializer.kind ==
        ForInitializerKind::VariableDeclaration &&
        statement->data.c_style_for.condition == condition &&
        statement->data.c_style_for.update == update &&
        statement->data.c_style_for.body == body,
        "C-style for statement"
    );

    arena_destroy(&arena);
}

static void test_break_stmt() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "break statement");
        return;
    }

    Stmt* statement = nullptr;

    bool result = make_break_stmt(
        &arena, TEST_LOCATION, &statement
    );

    check(
        result &&
        statement != nullptr &&
        statement->kind == StmtKind::Break,
        "break statement"
    );

    arena_destroy(&arena);
}

static void test_continue_stmt() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "continue statement");
        return;
    }

    Stmt* statement = nullptr;

    bool result = make_continue_stmt(
        &arena, TEST_LOCATION, &statement
    );

    check(
        result &&
        statement != nullptr &&
        statement->kind == StmtKind::Continue,
        "continue statement"
    );

    arena_destroy(&arena);
}

static void test_return_stmt() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "return statement");
        return;
    }

    Expr* value = nullptr;
    Stmt* statement = nullptr;

    bool first = make_integer_literal_expr(
        &arena, TEST_LOCATION, "42", &value
    );

    bool second = first && make_return_stmt(
        &arena, TEST_LOCATION, value, &statement
    );

    check(
        second &&
        statement != nullptr &&
        statement->kind == StmtKind::Return &&
        statement->data.return_statement.value == value,
        "return statement"
    );

    arena_destroy(&arena);
}


// ============================================================
// Parameter and field tests
// ============================================================

static void test_parameter() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "function parameter");
        return;
    }

    TypeNode* type = nullptr;

    bool first = make_primitive_type(
        &arena, TEST_LOCATION, PrimitiveType::I32, &type
    );

    Parameter parameter{};

    bool second = first && make_parameter(
        "value",
        type,
        TEST_LOCATION,
        &parameter
    );

    check(
        second &&
        parameter.name == "value" &&
        parameter.type == type &&
        parameter.location.offset == TEST_LOCATION.offset,
        "function parameter"
    );

    arena_destroy(&arena);
}

static void test_field_decl() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "structure field");
        return;
    }

    TypeNode* type = nullptr;

    bool first = make_primitive_type(
        &arena, TEST_LOCATION, PrimitiveType::I32, &type
    );

    FieldDecl field{};

    bool second = first && make_field_decl(
        "x",
        type,
        TEST_LOCATION,
        &field
    );

    check(
        second &&
        field.name == "x" &&
        field.type == type &&
        field.location.offset == TEST_LOCATION.offset,
        "structure field"
    );

    arena_destroy(&arena);
}

// ============================================================
// Declaration construction tests
// ============================================================

static void test_type_alias_decl() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "type alias declaration");
        return;
    }

    TypeNode* target_type = nullptr;
    Decl* declaration = nullptr;

    bool first = make_primitive_type(
        &arena, TEST_LOCATION, PrimitiveType::I32, &target_type
    );

    bool second = first && make_type_alias_decl(
        &arena,
        TEST_LOCATION,
        "Index",
        target_type,
        &declaration
    );

    check(
        second &&
        declaration != nullptr &&
        declaration->kind == DeclKind::TypeAlias &&
        declaration->data.type_alias.name == "Index" &&
        declaration->data.type_alias.target_type == target_type,
        "type alias declaration"
    );

    arena_destroy(&arena);
}

static void test_struct_decl() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "structure declaration");
        return;
    }

    TypeNode* type = nullptr;

    bool first = make_primitive_type(
        &arena, TEST_LOCATION, PrimitiveType::I32, &type
    );

    FieldDecl fields[1] = {};

    bool second = first && make_field_decl(
        "x",
        type,
        TEST_LOCATION,
        &fields[0]
    );

    Decl* declaration = nullptr;

    bool third = second && make_struct_decl(
        &arena,
        TEST_LOCATION,
        "Vec2",
        fields,
        1,
        &declaration
    );

    check(
        third &&
        declaration != nullptr &&
        declaration->kind == DeclKind::Struct &&
        declaration->data.structure.name == "Vec2" &&
        declaration->data.structure.field_count == 1 &&
        declaration->data.structure.fields[0].name == "x",
        "structure declaration"
    );

    arena_destroy(&arena);
}

static void test_global_variable_decl() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "global variable declaration");
        return;
    }

    TypeNode* type = nullptr;

    bool first = make_primitive_type(
        &arena, TEST_LOCATION, PrimitiveType::I32, &type
    );

    VariableDeclData variable{};

    bool second = first && make_variable_decl_data(
        VariableKind::Const,
        "MAX_COUNT",
        type,
        nullptr,
        &variable
    );

    Decl* declaration = nullptr;

    bool third = second && make_variable_decl(
        &arena,
        TEST_LOCATION,
        &variable,
        &declaration
    );

    check(
        third &&
        declaration != nullptr &&
        declaration->kind == DeclKind::Variable &&
        declaration->data.variable.name == "MAX_COUNT" &&
        declaration->data.variable.variable_kind == VariableKind::Const,
        "global variable declaration"
    );

    arena_destroy(&arena);
}

static void test_function_decl() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "function declaration");
        return;
    }

    TypeNode* parameter_type = nullptr;
    TypeNode* return_type = nullptr;

    bool first = make_primitive_type(
        &arena, TEST_LOCATION, PrimitiveType::I32, &parameter_type
    );

    bool second = first && make_primitive_type(
        &arena, TEST_LOCATION, PrimitiveType::I32, &return_type
    );

    Parameter parameters[1] = {};

    bool third = second && make_parameter(
        "value",
        parameter_type,
        TEST_LOCATION,
        &parameters[0]
    );

    Stmt* body = nullptr;

    bool fourth = third && make_block_stmt(
        &arena,
        TEST_LOCATION,
        nullptr,
        0,
        &body
    );

    Decl* declaration = nullptr;

    bool fifth = fourth && make_function_decl(
        &arena,
        TEST_LOCATION,
        "identity",
        parameters,
        1,
        return_type,
        body,
        &declaration
    );

    check(
        fifth &&
        declaration != nullptr &&
        declaration->kind == DeclKind::Function &&
        declaration->data.function.name == "identity" &&
        declaration->data.function.parameter_count == 1 &&
        declaration->data.function.parameters[0].name == "value" &&
        declaration->data.function.return_type == return_type &&
        declaration->data.function.body == body,
        "function declaration"
    );

    arena_destroy(&arena);
}

// ============================================================
// Program construction tests
// ============================================================

static void test_program() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "program construction");
        return;
    }

    TypeNode* type = nullptr;

    bool first = make_primitive_type(
        &arena, TEST_LOCATION, PrimitiveType::I32, &type
    );

    VariableDeclData variable{};

    bool second = first && make_variable_decl_data(
        VariableKind::Const,
        "ANSWER",
        type,
        nullptr,
        &variable
    );

    Decl* declaration = nullptr;

    bool third = second && make_variable_decl(
        &arena,
        TEST_LOCATION,
        &variable,
        &declaration
    );

    Decl* declarations[] = {declaration};
    Program program{};

    bool fourth = third && make_program(
        declarations,
        1,
        &program
    );

    check(
        fourth &&
        program.declaration_count == 1 &&
        program.declarations[0] == declaration,
        "program construction"
    );

    arena_destroy(&arena);
}

static void test_empty_program() {
    Program program{};

    bool result = make_program(
        nullptr,
        0,
        &program
    );

    check(
        result &&
        program.declarations == nullptr &&
        program.declaration_count == 0,
        "empty program construction"
    );
}


// ============================================================
// Invalid-input tests
// ============================================================

static void test_invalid_type_construction() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "invalid type construction");
        return;
    }

    TypeNode* type = nullptr;

    bool invalid_primitive = make_primitive_type(
        &arena,
        TEST_LOCATION,
        static_cast<PrimitiveType>(255),
                                                 &type
    );

    bool primitive_rejected = !invalid_primitive && type == nullptr;

    bool invalid_pointer = make_pointer_type(
        &arena,
        TEST_LOCATION,
        nullptr,
        &type
    );

    bool pointer_rejected = !invalid_pointer && type == nullptr;

    bool invalid_name = make_named_type(
        &arena,
        TEST_LOCATION,
        "",
        &type
    );

    bool name_rejected = !invalid_name && type == nullptr;

    check(
        primitive_rejected &&
        pointer_rejected &&
        name_rejected,
        "invalid type construction"
    );

    arena_destroy(&arena);
}

static void test_invalid_expression_construction() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "invalid expression construction");
        return;
    }

    Expr* expression = nullptr;

    bool invalid_identifier = make_identifier_expr(
        &arena,
        TEST_LOCATION,
        "",
        &expression
    );

    bool identifier_rejected =
    !invalid_identifier && expression == nullptr;

    bool invalid_integer = make_integer_literal_expr(
        &arena,
        TEST_LOCATION,
        "",
        &expression
    );

    bool integer_rejected =
    !invalid_integer && expression == nullptr;

    bool invalid_unary = make_unary_expr(
        &arena,
        TEST_LOCATION,
        TokenKind::Minus,
        nullptr,
        &expression
    );

    bool unary_rejected =
    !invalid_unary && expression == nullptr;

    bool invalid_binary = make_binary_expr(
        &arena,
        TEST_LOCATION,
        TokenKind::Plus,
        nullptr,
        nullptr,
        &expression
    );

    bool binary_rejected =
    !invalid_binary && expression == nullptr;

    check(
        identifier_rejected &&
        integer_rejected &&
        unary_rejected &&
        binary_rejected,
        "invalid expression construction"
    );

    arena_destroy(&arena);
}

static void test_invalid_call_expr() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "invalid call expression");
        return;
    }

    Expr* callee = nullptr;

    bool first = make_identifier_expr(
        &arena,
        TEST_LOCATION,
        "function",
        &callee
    );

    Expr* arguments[] = {nullptr};
    Expr* expression = nullptr;

    bool second = first && make_call_expr(
        &arena,
        TEST_LOCATION,
        callee,
        arguments,
        1,
        &expression
    );

    check(
        !second && expression == nullptr,
        "invalid call expression"
    );

    arena_destroy(&arena);
}

static void test_null_arena_construction() {
    TypeNode* type = nullptr;

    bool result = make_primitive_type(
        nullptr,
        TEST_LOCATION,
        PrimitiveType::I32,
        &type
    );

    check(
        !result && type == nullptr,
        "null arena construction"
    );
}

static void test_null_result_pointer() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "null result pointer");
        return;
    }

    bool result = make_primitive_type(
        &arena,
        TEST_LOCATION,
        PrimitiveType::I32,
        nullptr
    );

    check(
        !result,
        "null result pointer"
    );

    arena_destroy(&arena);
}

static void test_invalid_function_body() {
    Arena arena{};

    if (!initialize_arena(&arena)) {
        check(false, "function declaration rejects non-block body");
        return;
    }

    TypeNode* return_type = nullptr;
    Stmt* body = nullptr;

    bool first = make_primitive_type(
        &arena,
        TEST_LOCATION,
        PrimitiveType::Void,
        &return_type
    );

    bool second = first && make_break_stmt(
        &arena,
        TEST_LOCATION,
        &body
    );

    Decl* declaration = nullptr;

    bool third = second && make_function_decl(
        &arena,
        TEST_LOCATION,
        "invalid_function",
        nullptr,
        0,
        return_type,
        body,
        &declaration
    );

    check(
        !third && declaration == nullptr,
        "function declaration rejects non-block body"
    );

    arena_destroy(&arena);
}


int main() {
    std::printf("Running AST construction tests...\n\n");

    // Types
    test_primitive_type();
    test_pointer_type();
    test_function_type();
    test_named_type();

    // Expressions
    test_identifier_expr();
    test_integer_literal_expr();
    test_boolean_literal_expr();
    test_nullptr_literal_expr();
    test_unary_expr();
    test_binary_expr();
    test_assignment_expr();
    test_call_expr();
    test_field_access_expr();
    test_cast_expr();
    test_sizeof_expr();

    // Variable and loop initializer data
    test_variable_decl_data();
    test_for_initializer_none();
    test_for_initializer_variable();
    test_for_initializer_expression();

    // Statements
    test_variable_decl_stmt();
    test_expression_stmt();
    test_block_stmt();
    test_if_stmt();
    test_condition_for_stmt();
    test_c_style_for_stmt();
    test_break_stmt();
    test_continue_stmt();
    test_return_stmt();

    // Parameters and fields
    test_parameter();
    test_field_decl();

    // Declarations
    test_type_alias_decl();
    test_struct_decl();
    test_global_variable_decl();
    test_function_decl();

    // Program
    test_program();
    test_empty_program();

    // Invalid inputs
    test_invalid_type_construction();
    test_invalid_expression_construction();
    test_invalid_call_expr();
    test_null_arena_construction();
    test_null_result_pointer();
    test_invalid_function_body();

    std::printf("\n------------------------------\n");
    std::printf("Tests passed: %d\n", tests_passed);
    std::printf("Tests failed: %d\n", tests_failed);
    std::printf("------------------------------\n");

    return tests_failed == 0 ? 0 : 1;
}
