#ifndef AST_HPP
#define AST_HPP

#include "token.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

// ============================================================
// Forward declarations
// ============================================================

struct TypeNode;
struct Expr;
struct Stmt;
struct Decl;

// ============================================================
// Types
// ============================================================

enum class PrimitiveType : std::uint8_t {
    I8,
    I16,
    I32,
    I64,

    U8,
    U16,
    U32,
    U64,

    Bool,
    Void
};

enum class TypeKind : std::uint8_t {
    Primitive,
    Pointer,
    Function,
    Named
};

// ------------------------------------------------------------
// Pointer type
// ------------------------------------------------------------

struct PointerTypeData {
    TypeNode* pointee;
};

// ------------------------------------------------------------
// Function type
// ------------------------------------------------------------

struct FunctionTypeData {
    TypeNode** parameter_types;
    std::size_t parameter_count;

    TypeNode* return_type;
};

// ------------------------------------------------------------
// Named type
// ------------------------------------------------------------

struct NamedTypeData {
    std::string_view name;
};

// ------------------------------------------------------------
// Type node
// ------------------------------------------------------------

union TypeNodeData {
    PrimitiveType primitive;
    PointerTypeData pointer;
    FunctionTypeData function;
    NamedTypeData named;

    TypeNodeData() : primitive(PrimitiveType::I8) {}
};

struct TypeNode {
    TypeKind kind;
    SourceLocation location;
    TypeNodeData data;
};

// ============================================================
// Expressions
// ============================================================

enum class ExprKind : std::uint8_t {
    Identifier,
    IntegerLiteral,
    BooleanLiteral,
    NullptrLiteral,
    Unary,
    Binary,
    Assignment,
    Call,
    FieldAccess,
    Cast,
    Sizeof
};

// ------------------------------------------------------------
// Identifier expression
// ------------------------------------------------------------

struct IdentifierExprData {
    std::string_view name;
};

// ------------------------------------------------------------
// Integer literal expression
// ------------------------------------------------------------

struct IntegerLiteralExprData {
    std::string_view text;
};

// ------------------------------------------------------------
// Boolean literal expression
// ------------------------------------------------------------

struct BooleanLiteralExprData {
    bool value;
};

// ------------------------------------------------------------
// Unary expression
// ------------------------------------------------------------

struct UnaryExprData {
    TokenKind op;
    Expr* operand;
};

// ------------------------------------------------------------
// Binary expression
// ------------------------------------------------------------

struct BinaryExprData {
    TokenKind op;

    Expr* left;
    Expr* right;
};

// ------------------------------------------------------------
// Assignment expression
// ------------------------------------------------------------

struct AssignmentExprData {
    Expr* target;
    Expr* value;
};

// ------------------------------------------------------------
// Function call expression
// ------------------------------------------------------------

struct CallExprData {
    Expr* callee;

    Expr** arguments;
    std::size_t argument_count;
};

// ------------------------------------------------------------
// Structure field access expression
// ------------------------------------------------------------

struct FieldAccessExprData {
    Expr* object;
    std::string_view field_name;
};

// ------------------------------------------------------------
// Cast expression
// ------------------------------------------------------------

struct CastExprData {
    TypeNode* target_type;
    Expr* operand;
};

// ------------------------------------------------------------
// Sizeof expression
// ------------------------------------------------------------

struct SizeofExprData {
    TypeNode* type;
};

// ------------------------------------------------------------
// Expression payload
// ------------------------------------------------------------

union ExprData {
    IdentifierExprData identifier;
    IntegerLiteralExprData integer_literal;
    BooleanLiteralExprData boolean_literal;
    UnaryExprData unary;
    BinaryExprData binary;
    AssignmentExprData assignment;
    CallExprData call;
    FieldAccessExprData field_access;
    CastExprData cast;
    SizeofExprData sizeof_expr;

    ExprData() : boolean_literal{false} {}
};

// ------------------------------------------------------------
// Expression node
// ------------------------------------------------------------

struct Expr {
    ExprKind kind;
    SourceLocation location;
    ExprData data;
};

// ============================================================
// Statements
// ============================================================

enum class VariableKind : std::uint8_t {
    Let,
    Const
};

// ------------------------------------------------------------
// Variable declaration
// Shared by local and global variables.
// ------------------------------------------------------------

struct VariableDeclData {
    VariableKind variable_kind;

    std::string_view name;
    TypeNode* type;
    Expr* initializer;
};

// ------------------------------------------------------------
// C-style loop initializer
// ------------------------------------------------------------

enum class ForInitializerKind : std::uint8_t {
    None,
    VariableDeclaration,
    Expression
};

struct ForInitializer {
    ForInitializerKind kind;

    union {
        VariableDeclData variable;
        Expr* expression;
    } data;

    ForInitializer() : data{.expression = nullptr} {}
};

// ------------------------------------------------------------
// Expression statement
// ------------------------------------------------------------

struct ExpressionStmtData {
    Expr* expression;
};

// ------------------------------------------------------------
// Block statement
// ------------------------------------------------------------

struct BlockStmtData {
    Stmt** statements;
    std::size_t statement_count;
};

// ------------------------------------------------------------
// If statement
// ------------------------------------------------------------

struct IfStmtData {
    Expr* condition;

    Stmt* then_branch;
    Stmt* else_branch;
};

// ------------------------------------------------------------
// Condition-based for loop
// ------------------------------------------------------------

struct ConditionForStmtData {
    Expr* condition;
    Stmt* body;
};

// ------------------------------------------------------------
// C-style for loop
// ------------------------------------------------------------

struct CStyleForStmtData {
    ForInitializer initializer;

    Expr* condition;
    Expr* update;

    Stmt* body;
};

// ------------------------------------------------------------
// Return statement
// ------------------------------------------------------------

struct ReturnStmtData {
    Expr* value;
};

// ------------------------------------------------------------
// Statement kinds
// ------------------------------------------------------------

enum class StmtKind : std::uint8_t {
    VariableDeclaration,
    Expression,
    Block,
    If,
    ForCondition,
    ForCStyle,
    Break,
    Continue,
    Return
};

// ------------------------------------------------------------
// Statement payload
// ------------------------------------------------------------

union StmtData {
    VariableDeclData variable_declaration;
    ExpressionStmtData expression;
    BlockStmtData block;
    IfStmtData if_statement;
    ConditionForStmtData condition_for;
    CStyleForStmtData c_style_for;
    ReturnStmtData return_statement;

    StmtData() : return_statement{nullptr} {}
};

// ------------------------------------------------------------
// Statement node
// ------------------------------------------------------------

struct Stmt {
    StmtKind kind;
    SourceLocation location;
    StmtData data;
};

// ============================================================
// Declarations
// ============================================================

// ------------------------------------------------------------
// Function parameter
// ------------------------------------------------------------

struct Parameter {
    std::string_view name;
    TypeNode* type;
    SourceLocation location;
};

// ------------------------------------------------------------
// Structure field
// ------------------------------------------------------------

struct FieldDecl {
    std::string_view name;
    TypeNode* type;
    SourceLocation location;
};

// ------------------------------------------------------------
// Type alias declaration
// ------------------------------------------------------------

struct TypeAliasDeclData {
    std::string_view name;
    TypeNode* target_type;
};

// ------------------------------------------------------------
// Structure declaration
// ------------------------------------------------------------

struct StructDeclData {
    std::string_view name;

    FieldDecl* fields;
    std::size_t field_count;
};

// ------------------------------------------------------------
// Function declaration
// ------------------------------------------------------------

struct FunctionDeclData {
    std::string_view name;

    Parameter* parameters;
    std::size_t parameter_count;

    TypeNode* return_type;

    Stmt* body;
};

// ------------------------------------------------------------
// Declaration kinds
// ------------------------------------------------------------

enum class DeclKind : std::uint8_t {
    TypeAlias,
    Struct,
    Variable,
    Function
};

// ------------------------------------------------------------
// Declaration payload
// ------------------------------------------------------------

union DeclData {
    TypeAliasDeclData type_alias;
    StructDeclData structure;
    VariableDeclData variable;
    FunctionDeclData function;

    DeclData() : variable{} {}
};

// ------------------------------------------------------------
// Declaration node
// ------------------------------------------------------------

struct Decl {
    DeclKind kind;
    SourceLocation location;
    DeclData data;
};

// ============================================================
// Program
// ============================================================

struct Program {
    Decl** declarations;
    std::size_t declaration_count;
};

struct Arena;


// ============================================================
// AST construction interface
// ============================================================

// ------------------------------------------------------------
// Type construction
// ------------------------------------------------------------

[[nodiscard]]
bool make_primitive_type(
    Arena* arena,
    SourceLocation location,
    PrimitiveType primitive,
    TypeNode** result
);

[[nodiscard]]
bool make_pointer_type(
    Arena* arena,
    SourceLocation location,
    TypeNode* pointee,
    TypeNode** result
);

[[nodiscard]]
bool make_function_type(
    Arena* arena,
    SourceLocation location,
    TypeNode** parameter_types,
    std::size_t parameter_count,
    TypeNode* return_type,
    TypeNode** result
);

[[nodiscard]]
bool make_named_type(
    Arena* arena,
    SourceLocation location,
    std::string_view name,
    TypeNode** result
);


// ------------------------------------------------------------
// Expression construction
// ------------------------------------------------------------

[[nodiscard]]
bool make_identifier_expr(
    Arena* arena,
    SourceLocation location,
    std::string_view name,
    Expr** result
);

[[nodiscard]]
bool make_integer_literal_expr(
    Arena* arena,
    SourceLocation location,
    std::string_view text,
    Expr** result
);

[[nodiscard]]
bool make_boolean_literal_expr(
    Arena* arena,
    SourceLocation location,
    bool value,
    Expr** result
);

[[nodiscard]]
bool make_nullptr_literal_expr(
    Arena* arena,
    SourceLocation location,
    Expr** result
);

[[nodiscard]]
bool make_unary_expr(
    Arena* arena,
    SourceLocation location,
    TokenKind op,
    Expr* operand,
    Expr** result
);

[[nodiscard]]
bool make_binary_expr(
    Arena* arena,
    SourceLocation location,
    TokenKind op,
    Expr* left,
    Expr* right,
    Expr** result
);

[[nodiscard]]
bool make_assignment_expr(
    Arena* arena,
    SourceLocation location,
    Expr* target,
    Expr* value,
    Expr** result
);

[[nodiscard]]
bool make_call_expr(
    Arena* arena,
    SourceLocation location,
    Expr* callee,
    Expr** arguments,
    std::size_t argument_count,
    Expr** result
);

[[nodiscard]]
bool make_field_access_expr(
    Arena* arena,
    SourceLocation location,
    Expr* object,
    std::string_view field_name,
    Expr** result
);

[[nodiscard]]
bool make_cast_expr(
    Arena* arena,
    SourceLocation location,
    TypeNode* target_type,
    Expr* operand,
    Expr** result
);

[[nodiscard]]
bool make_sizeof_expr(
    Arena* arena,
    SourceLocation location,
    TypeNode* type,
    Expr** result
);


// ------------------------------------------------------------
// Variable declaration construction
// ------------------------------------------------------------

[[nodiscard]]
bool make_variable_decl_data(
    VariableKind variable_kind,
    std::string_view name,
    TypeNode* type,
    Expr* initializer,
    VariableDeclData* result
);


// ------------------------------------------------------------
// For-loop initializer construction
// ------------------------------------------------------------

void make_for_initializer_none(
    ForInitializer* result
);

[[nodiscard]]
bool make_for_initializer_variable(
    VariableKind variable_kind,
    std::string_view name,
    TypeNode* type,
    Expr* initializer,
    ForInitializer* result
);

[[nodiscard]]
bool make_for_initializer_expression(
    Expr* expression,
    ForInitializer* result
);


// ------------------------------------------------------------
// Statement construction
// ------------------------------------------------------------

[[nodiscard]]
bool make_variable_decl_stmt(
    Arena* arena,
    SourceLocation location,
    const VariableDeclData* variable,
    Stmt** result
);

[[nodiscard]]
bool make_expression_stmt(
    Arena* arena,
    SourceLocation location,
    Expr* expression,
    Stmt** result
);

[[nodiscard]]
bool make_block_stmt(
    Arena* arena,
    SourceLocation location,
    Stmt** statements,
    std::size_t statement_count,
    Stmt** result
);

[[nodiscard]]
bool make_if_stmt(
    Arena* arena,
    SourceLocation location,
    Expr* condition,
    Stmt* then_branch,
    Stmt* else_branch,
    Stmt** result
);

[[nodiscard]]
bool make_condition_for_stmt(
    Arena* arena,
    SourceLocation location,
    Expr* condition,
    Stmt* body,
    Stmt** result
);

[[nodiscard]]
bool make_c_style_for_stmt(
    Arena* arena,
    SourceLocation location,
    const ForInitializer* initializer,
    Expr* condition,
    Expr* update,
    Stmt* body,
    Stmt** result
);

[[nodiscard]]
bool make_break_stmt(
    Arena* arena,
    SourceLocation location,
    Stmt** result
);

[[nodiscard]]
bool make_continue_stmt(
    Arena* arena,
    SourceLocation location,
    Stmt** result
);

[[nodiscard]]
bool make_return_stmt(
    Arena* arena,
    SourceLocation location,
    Expr* value,
    Stmt** result
);


// ------------------------------------------------------------
// Parameter construction
// ------------------------------------------------------------

[[nodiscard]]
bool make_parameter(
    std::string_view name,
    TypeNode* type,
    SourceLocation location,
    Parameter* result
);


// ------------------------------------------------------------
// Structure field construction
// ------------------------------------------------------------

[[nodiscard]]
bool make_field_decl(
    std::string_view name,
    TypeNode* type,
    SourceLocation location,
    FieldDecl* result
);


// ------------------------------------------------------------
// Declaration construction
// ------------------------------------------------------------

[[nodiscard]]
bool make_type_alias_decl(
    Arena* arena,
    SourceLocation location,
    std::string_view name,
    TypeNode* target_type,
    Decl** result
);

[[nodiscard]]
bool make_struct_decl(
    Arena* arena,
    SourceLocation location,
    std::string_view name,
    FieldDecl* fields,
    std::size_t field_count,
    Decl** result
);

[[nodiscard]]
bool make_variable_decl(
    Arena* arena,
    SourceLocation location,
    const VariableDeclData* variable,
    Decl** result
);

[[nodiscard]]
bool make_function_decl(
    Arena* arena,
    SourceLocation location,
    std::string_view name,
    Parameter* parameters,
    std::size_t parameter_count,
    TypeNode* return_type,
    Stmt* body,
    Decl** result
);


// ------------------------------------------------------------
// Program construction
// ------------------------------------------------------------

[[nodiscard]]
bool make_program(
    Decl** declarations,
    std::size_t declaration_count,
    Program* result
);


#endif // AST_HPP
