#include "ast.hpp"
#include "arena.hpp"

#include <memory>

// ============================================================
// Internal helpers
// ============================================================

static bool is_valid_primitive_type(PrimitiveType primitive) {
    switch (primitive) {
        case PrimitiveType::I8:
        case PrimitiveType::I16:
        case PrimitiveType::I32:
        case PrimitiveType::I64:
        case PrimitiveType::U8:
        case PrimitiveType::U16:
        case PrimitiveType::U32:
        case PrimitiveType::U64:
        case PrimitiveType::Bool:
        case PrimitiveType::Void:
            return true;
    }

    return false;
}

static TypeNode* allocate_type_node(
    Arena* arena,
    SourceLocation location,
    TypeKind kind
) {
    if (arena == nullptr) {
        return nullptr;
    }

    void* memory = nullptr;

    bool success = arena_allocate(
        arena,
        sizeof(TypeNode),
                                  alignof(TypeNode),
                                  &memory
    );

    if (!success) {
        return nullptr;
    }

    auto* node = static_cast<TypeNode*>(memory);

    std::construct_at(node);

    node->kind = kind;
    node->location = location;

    return node;
}


static Stmt* allocate_stmt_node(
    Arena* arena,
    SourceLocation location,
    StmtKind kind
) {
    if (arena == nullptr) {
        return nullptr;
    }

    void* memory = nullptr;

    bool success = arena_allocate(
        arena,
        sizeof(Stmt),
                                  alignof(Stmt),
                                  &memory
    );

    if (!success) {
        return nullptr;
    }

    auto* node = static_cast<Stmt*>(memory);

    std::construct_at(node);

    node->kind = kind;
    node->location = location;

    return node;
}


static Decl* allocate_decl_node(
    Arena* arena,
    SourceLocation location,
    DeclKind kind
) {
    if (arena == nullptr) {
        return nullptr;
    }

    void* memory = nullptr;

    bool success = arena_allocate(
        arena,
        sizeof(Decl),
                                  alignof(Decl),
                                  &memory
    );

    if (!success) {
        return nullptr;
    }

    auto* node = static_cast<Decl*>(memory);

    std::construct_at(node);

    node->kind = kind;
    node->location = location;

    return node;
}


// ============================================================
// Type construction
// ============================================================

// ------------------------------------------------------------
// Primitive type
// ------------------------------------------------------------

bool make_primitive_type(
    Arena* arena,
    SourceLocation location,
    PrimitiveType primitive,
    TypeNode** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (!is_valid_primitive_type(primitive)) {
        return false;
    }

    TypeNode* node = allocate_type_node(
        arena,
        location,
        TypeKind::Primitive
    );

    if (node == nullptr) {
        return false;
    }

    node->data.primitive = primitive;

    *result = node;

    return true;
}

// ------------------------------------------------------------
// Pointer type
// ------------------------------------------------------------

bool make_pointer_type(
    Arena* arena,
    SourceLocation location,
    TypeNode* pointee,
    TypeNode** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (pointee == nullptr) {
        return false;
    }

    TypeNode* node = allocate_type_node(
        arena,
        location,
        TypeKind::Pointer
    );

    if (node == nullptr) {
        return false;
    }

    std::construct_at(
        &node->data.pointer,
        PointerTypeData{pointee}
    );

    *result = node;

    return true;
}

// ------------------------------------------------------------
// Function type
// ------------------------------------------------------------

bool make_function_type(
    Arena* arena,
    SourceLocation location,
    TypeNode** parameter_types,
    std::size_t parameter_count,
    TypeNode* return_type,
    TypeNode** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (return_type == nullptr) {
        return false;
    }

    if (parameter_count != 0 && parameter_types == nullptr) {
        return false;
    }

    for (std::size_t i = 0; i < parameter_count; ++i) {
        if (parameter_types[i] == nullptr) {
            return false;
        }
    }

    TypeNode* node = allocate_type_node(
        arena,
        location,
        TypeKind::Function
    );

    if (node == nullptr) {
        return false;
    }

    std::construct_at(
        &node->data.function,
        FunctionTypeData{
            parameter_types,
            parameter_count,
            return_type
        }
    );

    *result = node;

    return true;
}

// ------------------------------------------------------------
// Named type
// ------------------------------------------------------------

bool make_named_type(
    Arena* arena,
    SourceLocation location,
    std::string_view name,
    TypeNode** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (name.empty()) {
        return false;
    }

    TypeNode* node = allocate_type_node(
        arena,
        location,
        TypeKind::Named
    );

    if (node == nullptr) {
        return false;
    }

    std::construct_at(
        &node->data.named,
        NamedTypeData{name}
    );

    *result = node;

    return true;
}


static Expr* allocate_expr_node(
    Arena* arena,
    SourceLocation location,
    ExprKind kind
) {
    if (arena == nullptr) {
        return nullptr;
    }

    void* memory = nullptr;

    bool success = arena_allocate(
        arena,
        sizeof(Expr),
                                  alignof(Expr),
                                  &memory
    );

    if (!success) {
        return nullptr;
    }

    auto* node = static_cast<Expr*>(memory);

    std::construct_at(node);

    node->kind = kind;
    node->location = location;

    return node;
}


// ============================================================
// Expression construction
// ============================================================

// ------------------------------------------------------------
// Identifier expression
// ------------------------------------------------------------

bool make_identifier_expr(
    Arena* arena,
    SourceLocation location,
    std::string_view name,
    Expr** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (name.empty()) {
        return false;
    }

    Expr* node = allocate_expr_node(
        arena,
        location,
        ExprKind::Identifier
    );

    if (node == nullptr) {
        return false;
    }

    std::construct_at(
        &node->data.identifier,
        IdentifierExprData{name}
    );

    *result = node;

    return true;
}

// ------------------------------------------------------------
// Integer literal expression
// ------------------------------------------------------------

bool make_integer_literal_expr(
    Arena* arena,
    SourceLocation location,
    std::string_view text,
    Expr** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (text.empty()) {
        return false;
    }

    Expr* node = allocate_expr_node(
        arena,
        location,
        ExprKind::IntegerLiteral
    );

    if (node == nullptr) {
        return false;
    }

    std::construct_at(
        &node->data.integer_literal,
        IntegerLiteralExprData{text}
    );

    *result = node;

    return true;
}

// ------------------------------------------------------------
// Boolean literal expression
// ------------------------------------------------------------

bool make_boolean_literal_expr(
    Arena* arena,
    SourceLocation location,
    bool value,
    Expr** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    Expr* node = allocate_expr_node(
        arena,
        location,
        ExprKind::BooleanLiteral
    );

    if (node == nullptr) {
        return false;
    }

    std::construct_at(
        &node->data.boolean_literal,
        BooleanLiteralExprData{value}
    );

    *result = node;

    return true;
}

// ------------------------------------------------------------
// Null pointer literal expression
// ------------------------------------------------------------

bool make_nullptr_literal_expr(
    Arena* arena,
    SourceLocation location,
    Expr** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    Expr* node = allocate_expr_node(
        arena,
        location,
        ExprKind::NullptrLiteral
    );

    if (node == nullptr) {
        return false;
    }

    // ExprData's default constructor activates boolean_literal.
    // NullptrLiteral has no additional payload.

    *result = node;

    return true;
}

// ------------------------------------------------------------
// Unary expression
// ------------------------------------------------------------

bool make_unary_expr(
    Arena* arena,
    SourceLocation location,
    TokenKind op,
    Expr* operand,
    Expr** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (operand == nullptr) {
        return false;
    }

    Expr* node = allocate_expr_node(
        arena,
        location,
        ExprKind::Unary
    );

    if (node == nullptr) {
        return false;
    }

    std::construct_at(
        &node->data.unary,
        UnaryExprData{
            op,
            operand
        }
    );

    *result = node;

    return true;
}

// ------------------------------------------------------------
// Binary expression
// ------------------------------------------------------------

bool make_binary_expr(
    Arena* arena,
    SourceLocation location,
    TokenKind op,
    Expr* left,
    Expr* right,
    Expr** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (left == nullptr || right == nullptr) {
        return false;
    }

    Expr* node = allocate_expr_node(
        arena,
        location,
        ExprKind::Binary
    );

    if (node == nullptr) {
        return false;
    }

    std::construct_at(
        &node->data.binary,
        BinaryExprData{
            op,
            left,
            right
        }
    );

    *result = node;

    return true;
}

// ------------------------------------------------------------
// Assignment expression
// ------------------------------------------------------------

bool make_assignment_expr(
    Arena* arena,
    SourceLocation location,
    Expr* target,
    Expr* value,
    Expr** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (target == nullptr || value == nullptr) {
        return false;
    }

    Expr* node = allocate_expr_node(
        arena,
        location,
        ExprKind::Assignment
    );

    if (node == nullptr) {
        return false;
    }

    std::construct_at(
        &node->data.assignment,
        AssignmentExprData{
            target,
            value
        }
    );

    *result = node;

    return true;
}

// ------------------------------------------------------------
// Function call expression
// ------------------------------------------------------------

bool make_call_expr(
    Arena* arena,
    SourceLocation location,
    Expr* callee,
    Expr** arguments,
    std::size_t argument_count,
    Expr** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (callee == nullptr) {
        return false;
    }

    if (argument_count != 0 && arguments == nullptr) {
        return false;
    }

    for (std::size_t i = 0; i < argument_count; ++i) {
        if (arguments[i] == nullptr) {
            return false;
        }
    }

    Expr* node = allocate_expr_node(
        arena,
        location,
        ExprKind::Call
    );

    if (node == nullptr) {
        return false;
    }

    std::construct_at(
        &node->data.call,
        CallExprData{
            callee,
            arguments,
            argument_count
        }
    );

    *result = node;

    return true;
}

// ------------------------------------------------------------
// Structure field access expression
// ------------------------------------------------------------

bool make_field_access_expr(
    Arena* arena,
    SourceLocation location,
    Expr* object,
    std::string_view field_name,
    Expr** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (object == nullptr || field_name.empty()) {
        return false;
    }

    Expr* node = allocate_expr_node(
        arena,
        location,
        ExprKind::FieldAccess
    );

    if (node == nullptr) {
        return false;
    }

    std::construct_at(
        &node->data.field_access,
        FieldAccessExprData{
            object,
            field_name
        }
    );

    *result = node;

    return true;
}

// ------------------------------------------------------------
// Cast expression
// ------------------------------------------------------------

bool make_cast_expr(
    Arena* arena,
    SourceLocation location,
    TypeNode* target_type,
    Expr* operand,
    Expr** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (target_type == nullptr || operand == nullptr) {
        return false;
    }

    Expr* node = allocate_expr_node(
        arena,
        location,
        ExprKind::Cast
    );

    if (node == nullptr) {
        return false;
    }

    std::construct_at(
        &node->data.cast,
        CastExprData{
            target_type,
            operand
        }
    );

    *result = node;

    return true;
}

// ------------------------------------------------------------
// Sizeof expression
// ------------------------------------------------------------

bool make_sizeof_expr(
    Arena* arena,
    SourceLocation location,
    TypeNode* type,
    Expr** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (type == nullptr) {
        return false;
    }

    Expr* node = allocate_expr_node(
        arena,
        location,
        ExprKind::Sizeof
    );

    if (node == nullptr) {
        return false;
    }

    std::construct_at(
        &node->data.sizeof_expr,
        SizeofExprData{type}
    );

    *result = node;

    return true;
}


// ============================================================
// Variable declaration construction
// ============================================================

static bool is_valid_variable_kind(VariableKind kind) {
    switch (kind) {
        case VariableKind::Let:
        case VariableKind::Const:
            return true;
    }

    return false;
}

bool make_variable_decl_data(
    VariableKind variable_kind,
    std::string_view name,
    TypeNode* type,
    Expr* initializer,
    VariableDeclData* result
) {
    if (result == nullptr) {
        return false;
    }

    if (!is_valid_variable_kind(variable_kind)) {
        return false;
    }

    if (name.empty() || type == nullptr) {
        return false;
    }

    *result = VariableDeclData{
        variable_kind,
        name,
        type,
        initializer
    };

    return true;
}


// ============================================================
// For-loop initializer construction
// ============================================================

// ------------------------------------------------------------
// Empty initializer
// ------------------------------------------------------------

void make_for_initializer_none(
    ForInitializer* result
) {
    if (result == nullptr) {
        return;
    }

    result->kind = ForInitializerKind::None;

    result->data.expression = nullptr;
}

// ------------------------------------------------------------
// Variable declaration initializer
// ------------------------------------------------------------

bool make_for_initializer_variable(
    VariableKind variable_kind,
    std::string_view name,
    TypeNode* type,
    Expr* initializer,
    ForInitializer* result
) {
    if (result == nullptr) {
        return false;
    }

    VariableDeclData variable{};

    if (!make_variable_decl_data(
        variable_kind,
        name,
        type,
        initializer,
        &variable
    )) {
        return false;
    }

    std::construct_at(
        &result->data.variable,
        variable
    );

    result->kind = ForInitializerKind::VariableDeclaration;

    return true;
}

// ------------------------------------------------------------
// Expression initializer
// ------------------------------------------------------------

bool make_for_initializer_expression(
    Expr* expression,
    ForInitializer* result
) {
    if (result == nullptr || expression == nullptr) {
        return false;
    }

    std::construct_at(
        &result->data.expression,
        expression
    );

    result->kind = ForInitializerKind::Expression;

    return true;
}


// ============================================================
// Statement construction
// ============================================================

// ------------------------------------------------------------
// Variable declaration statement
// ------------------------------------------------------------

bool make_variable_decl_stmt(
    Arena* arena,
    SourceLocation location,
    const VariableDeclData* variable,
    Stmt** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (variable == nullptr ||
        !is_valid_variable_kind(variable->variable_kind) ||
        variable->name.empty() ||
        variable->type == nullptr) {
        return false;
        }

        Stmt* node = allocate_stmt_node(
            arena,
            location,
            StmtKind::VariableDeclaration
        );

        if (node == nullptr) {
            return false;
        }

        std::construct_at(
            &node->data.variable_declaration,
            *variable
        );

        *result = node;

        return true;
}

// ------------------------------------------------------------
// Expression statement
// ------------------------------------------------------------

bool make_expression_stmt(
    Arena* arena,
    SourceLocation location,
    Expr* expression,
    Stmt** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (expression == nullptr) {
        return false;
    }

    Stmt* node = allocate_stmt_node(
        arena,
        location,
        StmtKind::Expression
    );

    if (node == nullptr) {
        return false;
    }

    std::construct_at(
        &node->data.expression,
        ExpressionStmtData{expression}
    );

    *result = node;

    return true;
}

// ------------------------------------------------------------
// Block statement
// ------------------------------------------------------------

bool make_block_stmt(
    Arena* arena,
    SourceLocation location,
    Stmt** statements,
    std::size_t statement_count,
    Stmt** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (statement_count != 0 && statements == nullptr) {
        return false;
    }

    for (std::size_t i = 0; i < statement_count; ++i) {
        if (statements[i] == nullptr) {
            return false;
        }
    }

    Stmt* node = allocate_stmt_node(
        arena,
        location,
        StmtKind::Block
    );

    if (node == nullptr) {
        return false;
    }

    std::construct_at(
        &node->data.block,
        BlockStmtData{
            statements,
            statement_count
        }
    );

    *result = node;

    return true;
}

// ------------------------------------------------------------
// If statement
// ------------------------------------------------------------

bool make_if_stmt(
    Arena* arena,
    SourceLocation location,
    Expr* condition,
    Stmt* then_branch,
    Stmt* else_branch,
    Stmt** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (condition == nullptr || then_branch == nullptr) {
        return false;
    }

    Stmt* node = allocate_stmt_node(
        arena,
        location,
        StmtKind::If
    );

    if (node == nullptr) {
        return false;
    }

    std::construct_at(
        &node->data.if_statement,
        IfStmtData{
            condition,
            then_branch,
            else_branch
        }
    );

    *result = node;

    return true;
}

// ------------------------------------------------------------
// Condition-based for loop
// ------------------------------------------------------------

bool make_condition_for_stmt(
    Arena* arena,
    SourceLocation location,
    Expr* condition,
    Stmt* body,
    Stmt** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (condition == nullptr || body == nullptr) {
        return false;
    }

    Stmt* node = allocate_stmt_node(
        arena,
        location,
        StmtKind::ForCondition
    );

    if (node == nullptr) {
        return false;
    }

    std::construct_at(
        &node->data.condition_for,
        ConditionForStmtData{
            condition,
            body
        }
    );

    *result = node;

    return true;
}

// ------------------------------------------------------------
// C-style for loop
// ------------------------------------------------------------

static bool is_valid_for_initializer(
    const ForInitializer* initializer
) {
    if (initializer == nullptr) {
        return false;
    }

    switch (initializer->kind) {
        case ForInitializerKind::None:
            return true;

        case ForInitializerKind::VariableDeclaration:
            return is_valid_variable_kind(
                initializer->data.variable.variable_kind
            ) &&
            !initializer->data.variable.name.empty() &&
            initializer->data.variable.type != nullptr;

        case ForInitializerKind::Expression:
            return initializer->data.expression != nullptr;
    }

    return false;
}

bool make_c_style_for_stmt(
    Arena* arena,
    SourceLocation location,
    const ForInitializer* initializer,
    Expr* condition,
    Expr* update,
    Stmt* body,
    Stmt** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (!is_valid_for_initializer(initializer) ||
        body == nullptr) {
        return false;
        }

        Stmt* node = allocate_stmt_node(
            arena,
            location,
            StmtKind::ForCStyle
        );

    if (node == nullptr) {
        return false;
    }

    std::construct_at(
        &node->data.c_style_for,
        CStyleForStmtData{
            *initializer,
            condition,
            update,
            body
        }
    );

    *result = node;

    return true;
}

// ------------------------------------------------------------
// Break statement
// ------------------------------------------------------------

bool make_break_stmt(
    Arena* arena,
    SourceLocation location,
    Stmt** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    Stmt* node = allocate_stmt_node(
        arena,
        location,
        StmtKind::Break
    );

    if (node == nullptr) {
        return false;
    }

    *result = node;

    return true;
}

// ------------------------------------------------------------
// Continue statement
// ------------------------------------------------------------

bool make_continue_stmt(
    Arena* arena,
    SourceLocation location,
    Stmt** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    Stmt* node = allocate_stmt_node(
        arena,
        location,
        StmtKind::Continue
    );

    if (node == nullptr) {
        return false;
    }

    *result = node;

    return true;
}

// ------------------------------------------------------------
// Return statement
// ------------------------------------------------------------

bool make_return_stmt(
    Arena* arena,
    SourceLocation location,
    Expr* value,
    Stmt** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    Stmt* node = allocate_stmt_node(
        arena,
        location,
        StmtKind::Return
    );

    if (node == nullptr) {
        return false;
    }

    std::construct_at(
        &node->data.return_statement,
        ReturnStmtData{value}
    );

    *result = node;

    return true;
}


// ============================================================
// Parameter construction
// ============================================================

bool make_parameter(
    std::string_view name,
    TypeNode* type,
    SourceLocation location,
    Parameter* result
) {
    if (result == nullptr) {
        return false;
    }

    if (name.empty() || type == nullptr) {
        return false;
    }

    *result = Parameter{
        name,
        type,
        location
    };

    return true;
}


// ============================================================
// Structure field construction
// ============================================================

bool make_field_decl(
    std::string_view name,
    TypeNode* type,
    SourceLocation location,
    FieldDecl* result
) {
    if (result == nullptr) {
        return false;
    }

    if (name.empty() || type == nullptr) {
        return false;
    }

    *result = FieldDecl{
        name,
        type,
        location
    };

    return true;
}


// ============================================================
// Declaration construction
// ============================================================

// ------------------------------------------------------------
// Type alias declaration
// ------------------------------------------------------------

bool make_type_alias_decl(
    Arena* arena,
    SourceLocation location,
    std::string_view name,
    TypeNode* target_type,
    Decl** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (name.empty() || target_type == nullptr) {
        return false;
    }

    Decl* node = allocate_decl_node(
        arena,
        location,
        DeclKind::TypeAlias
    );

    if (node == nullptr) {
        return false;
    }

    std::construct_at(
        &node->data.type_alias,
        TypeAliasDeclData{
            name,
            target_type
        }
    );

    *result = node;

    return true;
}

// ------------------------------------------------------------
// Structure declaration
// ------------------------------------------------------------

bool make_struct_decl(
    Arena* arena,
    SourceLocation location,
    std::string_view name,
    FieldDecl* fields,
    std::size_t field_count,
    Decl** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (name.empty()) {
        return false;
    }

    if (field_count != 0 && fields == nullptr) {
        return false;
    }

    for (std::size_t i = 0; i < field_count; ++i) {
        if (fields[i].name.empty() || fields[i].type == nullptr) {
            return false;
        }
    }

    Decl* node = allocate_decl_node(
        arena,
        location,
        DeclKind::Struct
    );

    if (node == nullptr) {
        return false;
    }

    std::construct_at(
        &node->data.structure,
        StructDeclData{
            name,
            fields,
            field_count
        }
    );

    *result = node;

    return true;
}

// ------------------------------------------------------------
// Global variable declaration
// ------------------------------------------------------------

bool make_variable_decl(
    Arena* arena,
    SourceLocation location,
    const VariableDeclData* variable,
    Decl** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (variable == nullptr ||
        !is_valid_variable_kind(variable->variable_kind) ||
        variable->name.empty() ||
        variable->type == nullptr) {
        return false;
        }

        Decl* node = allocate_decl_node(
            arena,
            location,
            DeclKind::Variable
        );

        if (node == nullptr) {
            return false;
        }

        std::construct_at(
            &node->data.variable,
            *variable
        );

        *result = node;

        return true;
}

// ------------------------------------------------------------
// Function declaration
// ------------------------------------------------------------

bool make_function_decl(
    Arena* arena,
    SourceLocation location,
    std::string_view name,
    Parameter* parameters,
    std::size_t parameter_count,
    TypeNode* return_type,
    Stmt* body,
    Decl** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (name.empty() || return_type == nullptr || body == nullptr) {
        return false;
    }

    if (parameter_count != 0 && parameters == nullptr) {
        return false;
    }

    if (body->kind != StmtKind::Block) {
        return false;
    }

    for (std::size_t i = 0; i < parameter_count; ++i) {
        if (parameters[i].name.empty() ||
            parameters[i].type == nullptr) {
            return false;
            }
    }

    Decl* node = allocate_decl_node(
        arena,
        location,
        DeclKind::Function
    );

    if (node == nullptr) {
        return false;
    }

    std::construct_at(
        &node->data.function,
        FunctionDeclData{
            name,
            parameters,
            parameter_count,
            return_type,
            body
        }
    );

    *result = node;

    return true;
}


// ============================================================
// Program construction
// ============================================================

bool make_program(
    Decl** declarations,
    std::size_t declaration_count,
    Program* result
) {
    if (result == nullptr) {
        return false;
    }

    if (declaration_count != 0 && declarations == nullptr) {
        return false;
    }

    for (std::size_t i = 0; i < declaration_count; ++i) {
        if (declarations[i] == nullptr) {
            return false;
        }
    }

    *result = Program{
        declarations,
        declaration_count
    };

    return true;
}
