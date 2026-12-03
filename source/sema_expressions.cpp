#include "sema_expressions.hpp"

#include "arena.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>

static void set_expression_error(
    SemExpressionError* error,
    SemExpressionErrorKind kind,
    SourceLocation location,
    std::string_view message
) {
    if (error == nullptr || error->kind != SemExpressionErrorKind::None) {
        return;
    }
    error->kind = kind;
    error->location = location;
    error->message = message;
}

static bool grow_entries(SemExpressionContext* context) {
    const std::size_t capacity = context->entry_capacity == 0
        ? 32 : context->entry_capacity * 2;
    if (capacity < context->entry_capacity
        || capacity > std::numeric_limits<std::size_t>::max()
            / sizeof(SemExpressionTypeEntry)) {
        return false;
    }
    void* memory = nullptr;
    if (!arena_allocate_array(context->arena, capacity,
            sizeof(SemExpressionTypeEntry), alignof(SemExpressionTypeEntry),
            &memory) || memory == nullptr) {
        return false;
    }
    auto* entries = static_cast<SemExpressionTypeEntry*>(memory);
    for (std::size_t i = 0; i < context->entry_count; ++i) {
        entries[i] = context->entries[i];
    }
    context->entries = entries;
    context->entry_capacity = capacity;
    return true;
}

static bool record_type(
    SemExpressionContext* context,
    const Expr* expression,
    SemType* type
) {
    for (std::size_t i = 0; i < context->entry_count; ++i) {
        if (context->entries[i].expression == expression) {
            context->entries[i].type = type;
            return true;
        }
    }
    if (context->entry_count == context->entry_capacity
        && !grow_entries(context)) {
        return false;
    }
    context->entries[context->entry_count++] = {expression, type};
    return true;
}

SemType* sema_expression_type(
    const SemExpressionContext* context,
    const Expr* expression
) {
    if (context == nullptr || expression == nullptr) {
        return nullptr;
    }
    for (std::size_t i = 0; i < context->entry_count; ++i) {
        if (context->entries[i].expression == expression) {
            return context->entries[i].type;
        }
    }
    return nullptr;
}

static bool resolve_syntax_type(
    SemExpressionContext* context,
    TypeNode* syntax,
    SemType** result,
    SemExpressionError* error
) {
    SemTypeError type_error{};
    if (!sema_type_resolve(context->declarations->types, syntax,
            result, &type_error)) {
        set_expression_error(error, SemExpressionErrorKind::InvalidOperandType,
            type_error.location, type_error.message);
        return false;
    }
    return true;
}

static bool make_primitive(
    SemExpressionContext* context,
    PrimitiveType primitive,
    SemType** result
) {
    return sema_type_make_primitive(context->arena, primitive, result);
}

static bool integer_limits(
    PrimitiveType primitive,
    std::uint64_t* maximum,
    bool* is_signed
) {
    *is_signed = false;
    switch (primitive) {
        case PrimitiveType::I8: *maximum = 127; *is_signed = true; return true;
        case PrimitiveType::I16: *maximum = 32767; *is_signed = true; return true;
        case PrimitiveType::I32: *maximum = 2147483647ULL; *is_signed = true; return true;
        case PrimitiveType::I64: *maximum = 9223372036854775807ULL; *is_signed = true; return true;
        case PrimitiveType::U8: *maximum = 255; return true;
        case PrimitiveType::U16: *maximum = 65535; return true;
        case PrimitiveType::U32: *maximum = 4294967295ULL; return true;
        case PrimitiveType::U64: *maximum = std::numeric_limits<std::uint64_t>::max(); return true;
        case PrimitiveType::Bool:
        case PrimitiveType::Void: return false;
    }
    return false;
}

static bool parse_integer(
    std::string_view text,
    std::uint64_t* value
) {
    if (text.empty()) return false;
    std::uint64_t result = 0;
    for (char character : text) {
        if (character < '0' || character > '9') return false;
        const std::uint64_t digit = static_cast<std::uint64_t>(character - '0');
        if (result > (std::numeric_limits<std::uint64_t>::max() - digit) / 10) {
            return false;
        }
        result = result * 10 + digit;
    }
    *value = result;
    return true;
}

static bool is_integer_primitive(PrimitiveType primitive) {
    return primitive >= PrimitiveType::I8 && primitive <= PrimitiveType::U64;
}

static bool is_comparison(TokenKind op) {
    return op == TokenKind::EqualEqual || op == TokenKind::BangEqual
        || op == TokenKind::Less || op == TokenKind::Greater
        || op == TokenKind::LessEqual || op == TokenKind::GreaterEqual;
}

static bool is_arithmetic(TokenKind op) {
    return op == TokenKind::Plus || op == TokenKind::Minus
        || op == TokenKind::Star || op == TokenKind::Slash
        || op == TokenKind::Percent;
}

static bool is_bitwise(TokenKind op) {
    return op == TokenKind::Ampersand || op == TokenKind::Pipe
        || op == TokenKind::Caret || op == TokenKind::ShiftLeft
        || op == TokenKind::ShiftRight;
}

static bool expression_is_lvalue(
    SemExpressionContext* context,
    const Expr* expression,
    bool* mutable_value
) {
    if (expression == nullptr) return false;
    if (expression->kind == ExprKind::Identifier) {
        SemSymbol* symbol = sema_resolved_identifier(context->resolution, expression);
        if (symbol == nullptr || symbol->kind == SemSymbolKind::Function) return false;
        *mutable_value = symbol->mutable_value;
        return true;
    }
    if (expression->kind == ExprKind::Unary
        && expression->data.unary.op == TokenKind::Star) {
        *mutable_value = true;
        return true;
    }
    if (expression->kind == ExprKind::FieldAccess) {
        bool object_mutable = false;
        if (!expression_is_lvalue(context,
                expression->data.field_access.object, &object_mutable)) return false;
        *mutable_value = object_mutable;
        return true;
    }
    return false;
}

static bool type_expression(
    SemExpressionContext* context,
    Expr* expression,
    SemType* expected,
    SemType** result,
    SemExpressionError* error
);

static bool type_integer_literal(
    SemExpressionContext* context,
    Expr* expression,
    SemType* expected,
    bool allow_signed_minimum,
    SemType** result,
    SemExpressionError* error
) {
    std::uint64_t value = 0;
    if (!parse_integer(expression->data.integer_literal.text, &value)) {
        set_expression_error(error, SemExpressionErrorKind::InvalidIntegerLiteral,
            expression->location, "integer literal is not a valid decimal u64 magnitude");
        return false;
    }

    PrimitiveType selected = PrimitiveType::I32;
    if (expected != nullptr && expected->kind == SemTypeKind::Primitive
        && is_integer_primitive(expected->data.primitive)) {
        selected = expected->data.primitive;
    } else {
        std::uint64_t maximum = 0;
        bool signed_type = false;
        if (!integer_limits(PrimitiveType::I32, &maximum, &signed_type)
            || value > maximum) {
            if (!integer_limits(PrimitiveType::I64, &maximum, &signed_type)
                || value > maximum) {
                set_expression_error(error,
                    SemExpressionErrorKind::IntegerLiteralOutOfRange,
                    expression->location,
                    "uncontextualized integer literal does not fit i32 or i64");
                return false;
            }
            selected = PrimitiveType::I64;
        }
    }

    std::uint64_t maximum = 0;
    bool signed_type = false;
    if (!integer_limits(selected, &maximum, &signed_type)) {
        set_expression_error(error, SemExpressionErrorKind::InvalidOperandType,
            expression->location, "integer literal requires an integer type");
        return false;
    }
    if (value > maximum) {
        const bool minimum_case = allow_signed_minimum && signed_type
            && value == maximum + 1;
        if (!minimum_case) {
            set_expression_error(error,
                SemExpressionErrorKind::IntegerLiteralOutOfRange,
                expression->location,
                "integer literal is not representable in its contextual type");
            return false;
        }
    }
    if (!make_primitive(context, selected, result)) {
        set_expression_error(error, SemExpressionErrorKind::AllocationFailure,
            expression->location, "could not allocate integer literal type");
        return false;
    }
    return true;
}

static bool type_expression(
    SemExpressionContext* context,
    Expr* expression,
    SemType* expected,
    SemType** result,
    SemExpressionError* error
) {
    if (expression == nullptr || result == nullptr) {
        set_expression_error(error, SemExpressionErrorKind::InvalidArgument,
            expression == nullptr ? SourceLocation{} : expression->location,
            "invalid expression typing arguments");
        return false;
    }
    *result = nullptr;
    SemType* type = nullptr;
    switch (expression->kind) {
        case ExprKind::IntegerLiteral:
            if (!type_integer_literal(context, expression, expected, false,
                    &type, error)) return false;
            break;
        case ExprKind::BooleanLiteral:
            if (!make_primitive(context, PrimitiveType::Bool, &type)) goto allocation_failure;
            break;
        case ExprKind::NullptrLiteral:
            set_expression_error(error, SemExpressionErrorKind::UnsupportedExpression,
                expression->location,
                "nullptr typing is deferred until its conversion rules are specified");
            return false;
        case ExprKind::Identifier: {
            SemSymbol* symbol = sema_resolved_identifier(context->resolution, expression);
            if (symbol == nullptr) {
                set_expression_error(error, SemExpressionErrorKind::InvalidArgument,
                    expression->location, "identifier has no semantic resolution");
                return false;
            }
            type = symbol->type;
            break;
        }
        case ExprKind::Unary: {
            const TokenKind op = expression->data.unary.op;
            Expr* operand = expression->data.unary.operand;
            if (op == TokenKind::Minus && operand != nullptr
                && operand->kind == ExprKind::IntegerLiteral) {
                if (!type_integer_literal(context, operand, expected, true,
                        &type, error)) return false;
                if (!record_type(context, operand, type)) goto allocation_failure;
                break;
            }
            SemType* operand_type = nullptr;
            if (!type_expression(context, operand, nullptr, &operand_type, error)) return false;
            if (op == TokenKind::Bang) {
                if (operand_type->kind != SemTypeKind::Primitive
                    || operand_type->data.primitive != PrimitiveType::Bool) goto invalid_operand;
                if (!make_primitive(context, PrimitiveType::Bool, &type)) goto allocation_failure;
            } else if (op == TokenKind::Minus || op == TokenKind::Plus || op == TokenKind::Tilde) {
                if (!sema_type_is_integer(operand_type)) goto invalid_operand;
                type = operand_type;
            } else if (op == TokenKind::Ampersand) {
                bool ignored_mutability = false;
                if (!expression_is_lvalue(context, operand, &ignored_mutability)) goto invalid_operand;
                if (!sema_type_make_pointer(context->arena, operand_type, &type)) goto allocation_failure;
            } else if (op == TokenKind::Star) {
                if (!sema_type_is_pointer(operand_type)) goto invalid_operand;
                type = operand_type->data.pointer.pointee;
            } else {
                set_expression_error(error, SemExpressionErrorKind::UnsupportedExpression,
                    expression->location, "unsupported unary operator");
                return false;
            }
            break;
        }
        case ExprKind::Binary: {
            const TokenKind op = expression->data.binary.op;
            Expr* left = expression->data.binary.left;
            Expr* right = expression->data.binary.right;
            SemType* left_type = nullptr;
            SemType* right_type = nullptr;
            if (is_arithmetic(op) || is_bitwise(op)) {
                const bool left_is_literal = left != nullptr
                    && (left->kind == ExprKind::IntegerLiteral
                        || (left->kind == ExprKind::Unary
                            && left->data.unary.op == TokenKind::Minus
                            && left->data.unary.operand != nullptr
                            && left->data.unary.operand->kind == ExprKind::IntegerLiteral));
                const bool right_is_literal = right != nullptr
                    && (right->kind == ExprKind::IntegerLiteral
                        || (right->kind == ExprKind::Unary
                            && right->data.unary.op == TokenKind::Minus
                            && right->data.unary.operand != nullptr
                            && right->data.unary.operand->kind == ExprKind::IntegerLiteral));
                if (expected != nullptr) {
                    if (!type_expression(context, left, expected, &left_type, error)
                        || !type_expression(context, right, expected, &right_type, error)) return false;
                } else if (left_is_literal && !right_is_literal) {
                    if (!type_expression(context, right, nullptr, &right_type, error)
                        || !type_expression(context, left, right_type, &left_type, error)) return false;
                } else {
                    if (!type_expression(context, left, nullptr, &left_type, error)
                        || !type_expression(context, right, left_type, &right_type, error)) return false;
                }
                if (!sema_type_is_integer(left_type)
                    || !sema_type_equal(left_type, right_type)) goto invalid_operand;
                type = left_type;
            } else if (is_comparison(op)) {
                const bool left_is_literal = left != nullptr
                    && (left->kind == ExprKind::IntegerLiteral
                        || (left->kind == ExprKind::Unary
                            && left->data.unary.op == TokenKind::Minus
                            && left->data.unary.operand != nullptr
                            && left->data.unary.operand->kind == ExprKind::IntegerLiteral));
                const bool right_is_literal = right != nullptr
                    && (right->kind == ExprKind::IntegerLiteral
                        || (right->kind == ExprKind::Unary
                            && right->data.unary.op == TokenKind::Minus
                            && right->data.unary.operand != nullptr
                            && right->data.unary.operand->kind == ExprKind::IntegerLiteral));
                if (left_is_literal && !right_is_literal) {
                    if (!type_expression(context, right, nullptr, &right_type, error)
                        || !type_expression(context, left, right_type, &left_type, error)) return false;
                } else {
                    if (!type_expression(context, left, nullptr, &left_type, error)
                        || !type_expression(context, right, left_type, &right_type, error)) return false;
                }
                if (!sema_type_is_integer(left_type)
                    || !sema_type_equal(left_type, right_type)) goto invalid_operand;
                if (!make_primitive(context, PrimitiveType::Bool, &type)) goto allocation_failure;
            } else if (op == TokenKind::LogicalAnd || op == TokenKind::LogicalOr) {
                if (!type_expression(context, left, nullptr, &left_type, error)
                    || !type_expression(context, right, nullptr, &right_type, error)) return false;
                if (left_type->kind != SemTypeKind::Primitive
                    || right_type->kind != SemTypeKind::Primitive
                    || left_type->data.primitive != PrimitiveType::Bool
                    || right_type->data.primitive != PrimitiveType::Bool) goto invalid_operand;
                if (!make_primitive(context, PrimitiveType::Bool, &type)) goto allocation_failure;
            } else {
                set_expression_error(error, SemExpressionErrorKind::UnsupportedExpression,
                    expression->location, "unsupported binary operator");
                return false;
            }
            break;
        }
        case ExprKind::Assignment: {
            Expr* target = expression->data.assignment.target;
            Expr* value = expression->data.assignment.value;
            SemType* target_type = nullptr;
            SemType* value_type = nullptr;
            bool mutable_value = false;
            if (!expression_is_lvalue(context, target, &mutable_value)) {
                set_expression_error(error, SemExpressionErrorKind::NotAssignable,
                    target == nullptr ? expression->location : target->location,
                    "assignment target is not an lvalue");
                return false;
            }
            if (!mutable_value) {
                set_expression_error(error, SemExpressionErrorKind::ImmutableAssignment,
                    target->location, "cannot assign to an immutable value");
                return false;
            }
            if (!type_expression(context, target, nullptr, &target_type, error)
                || !type_expression(context, value, target_type, &value_type, error)) return false;
            if (!sema_type_equal(target_type, value_type)) goto type_mismatch;
            type = target_type;
            break;
        }
        case ExprKind::Call: {
            SemType* callee_type = nullptr;
            if (!type_expression(context, expression->data.call.callee, nullptr,
                    &callee_type, error)) return false;
            if (callee_type->kind == SemTypeKind::Pointer
                && callee_type->data.pointer.pointee != nullptr
                && callee_type->data.pointer.pointee->kind == SemTypeKind::Function) {
                callee_type = callee_type->data.pointer.pointee;
            }
            if (callee_type->kind != SemTypeKind::Function) {
                set_expression_error(error, SemExpressionErrorKind::NotCallable,
                    expression->location, "called expression is not a function or function pointer");
                return false;
            }
            const SemFunctionTypeData& function = callee_type->data.function;
            if (function.parameter_count != expression->data.call.argument_count) {
                set_expression_error(error, SemExpressionErrorKind::ArgumentCountMismatch,
                    expression->location, "function argument count does not match its signature");
                return false;
            }
            for (std::size_t i = 0; i < function.parameter_count; ++i) {
                SemType* argument_type = nullptr;
                if (!type_expression(context, expression->data.call.arguments[i],
                        function.parameter_types[i], &argument_type, error)) return false;
                if (!sema_type_equal(argument_type, function.parameter_types[i])) goto type_mismatch;
            }
            type = function.return_type;
            break;
        }
        case ExprKind::FieldAccess: {
            SemType* object_type = nullptr;
            if (!type_expression(context, expression->data.field_access.object,
                    nullptr, &object_type, error)) return false;
            if (object_type->kind != SemTypeKind::Struct) goto invalid_operand;
            const SemStructField* field = sema_struct_lookup_field(
                context->declarations->structures, object_type,
                expression->data.field_access.field_name);
            if (field == nullptr) {
                set_expression_error(error, SemExpressionErrorKind::UnknownField,
                    expression->location, "structure has no field with this name");
                return false;
            }
            type = field->type;
            break;
        }
        case ExprKind::Cast: {
            SemType* target_type = nullptr;
            SemType* operand_type = nullptr;
            if (!resolve_syntax_type(context, expression->data.cast.target_type,
                    &target_type, error)
                || !type_expression(context, expression->data.cast.operand,
                    nullptr, &operand_type, error)) return false;
            const bool integer_cast = sema_type_is_integer(target_type)
                && sema_type_is_integer(operand_type);
            const bool pointer_cast = sema_type_is_pointer(target_type)
                && sema_type_is_pointer(operand_type);
            if (!integer_cast && !pointer_cast) {
                set_expression_error(error, SemExpressionErrorKind::InvalidCast,
                    expression->location,
                    "explicit casts are supported only between integer types or pointer types");
                return false;
            }
            type = target_type;
            break;
        }
        case ExprKind::Sizeof: {
            SemType* measured_type = nullptr;
            if (!resolve_syntax_type(context, expression->data.sizeof_expr.type,
                    &measured_type, error)) return false;
            if (measured_type->kind == SemTypeKind::Primitive
                && measured_type->data.primitive == PrimitiveType::Void) {
                set_expression_error(error, SemExpressionErrorKind::InvalidSizeofType,
                    expression->location, "sizeof cannot be applied to void");
                return false;
            }
            if (!make_primitive(context, PrimitiveType::U64, &type)) goto allocation_failure;
            break;
        }
    }
    if (type == nullptr) {
        set_expression_error(error, SemExpressionErrorKind::InvalidOperandType,
            expression->location, "expression has no valid semantic type");
        return false;
    }
    if (expected != nullptr && expression->kind != ExprKind::IntegerLiteral
        && !sema_type_equal(type, expected)) goto type_mismatch;
    if (!record_type(context, expression, type)) goto allocation_failure;
    *result = type;
    return true;

invalid_operand:
    set_expression_error(error, SemExpressionErrorKind::InvalidOperandType,
        expression->location, "operator operands have incompatible or invalid types");
    return false;
type_mismatch:
    set_expression_error(error, SemExpressionErrorKind::TypeMismatch,
        expression->location, "expression type does not match the required type");
    return false;
allocation_failure:
    set_expression_error(error, SemExpressionErrorKind::AllocationFailure,
        expression->location, "could not allocate semantic expression data");
    return false;
}

static bool type_statement(
    SemExpressionContext* context,
    Stmt* statement,
    SemType* return_type,
    SemExpressionError* error
) {
    if (statement == nullptr) return true;
    SemType* expression_type = nullptr;
    switch (statement->kind) {
        case StmtKind::VariableDeclaration: {
            VariableDeclData& variable = statement->data.variable_declaration;
            if (variable.initializer == nullptr) return true;
            SemSymbol* symbol = sema_resolved_local(context->resolution, statement);
            if (symbol == nullptr || !type_expression(context, variable.initializer,
                    symbol->type, &expression_type, error)) return false;
            if (!sema_type_equal(symbol->type, expression_type)) {
                set_expression_error(error, SemExpressionErrorKind::TypeMismatch,
                    variable.initializer->location,
                    "initializer type does not match declared variable type");
                return false;
            }
            return true;
        }
        case StmtKind::Expression:
            return type_expression(context, statement->data.expression.expression,
                nullptr, &expression_type, error);
        case StmtKind::Block:
            for (std::size_t i = 0; i < statement->data.block.statement_count; ++i) {
                if (!type_statement(context, statement->data.block.statements[i],
                        return_type, error)) return false;
            }
            return true;
        case StmtKind::If:
            if (!type_expression(context, statement->data.if_statement.condition,
                    nullptr, &expression_type, error)) return false;
            if (expression_type->kind != SemTypeKind::Primitive
                || expression_type->data.primitive != PrimitiveType::Bool) {
                set_expression_error(error, SemExpressionErrorKind::InvalidOperandType,
                    statement->data.if_statement.condition->location,
                    "if condition must have type bool");
                return false;
            }
            return type_statement(context, statement->data.if_statement.then_branch,
                    return_type, error)
                && type_statement(context, statement->data.if_statement.else_branch,
                    return_type, error);
        case StmtKind::ForCondition:
            if (!type_expression(context, statement->data.condition_for.condition,
                    nullptr, &expression_type, error)) return false;
            if (expression_type->kind != SemTypeKind::Primitive
                || expression_type->data.primitive != PrimitiveType::Bool) {
                set_expression_error(error, SemExpressionErrorKind::InvalidOperandType,
                    statement->data.condition_for.condition->location,
                    "for condition must have type bool");
                return false;
            }
            return type_statement(context, statement->data.condition_for.body,
                return_type, error);
        case StmtKind::ForCStyle: {
            ForInitializer& initializer = statement->data.c_style_for.initializer;
            if (initializer.kind == ForInitializerKind::VariableDeclaration) {
                if (initializer.data.variable.initializer != nullptr) {
                    SemSymbol* symbol = sema_resolved_local(context->resolution, statement);
                    if (symbol == nullptr || !type_expression(context,
                            initializer.data.variable.initializer, symbol->type,
                            &expression_type, error)) return false;
                    if (!sema_type_equal(symbol->type, expression_type)) {
                        set_expression_error(error, SemExpressionErrorKind::TypeMismatch,
                            initializer.data.variable.initializer->location,
                            "for-loop initializer type does not match declared variable type");
                        return false;
                    }
                }
            } else if (initializer.kind == ForInitializerKind::Expression
                && !type_expression(context, initializer.data.expression,
                    nullptr, &expression_type, error)) return false;
            if (statement->data.c_style_for.condition != nullptr) {
                if (!type_expression(context, statement->data.c_style_for.condition,
                        nullptr, &expression_type, error)) return false;
                if (expression_type->kind != SemTypeKind::Primitive
                    || expression_type->data.primitive != PrimitiveType::Bool) {
                    set_expression_error(error, SemExpressionErrorKind::InvalidOperandType,
                        statement->data.c_style_for.condition->location,
                        "for condition must have type bool");
                    return false;
                }
            }
            if (statement->data.c_style_for.update != nullptr
                && !type_expression(context, statement->data.c_style_for.update,
                    nullptr, &expression_type, error)) return false;
            return type_statement(context, statement->data.c_style_for.body,
                return_type, error);
        }
        case StmtKind::Return:
            if (statement->data.return_statement.value == nullptr) {
                if (return_type->kind != SemTypeKind::Primitive
                    || return_type->data.primitive != PrimitiveType::Void) {
                    set_expression_error(error, SemExpressionErrorKind::TypeMismatch,
                        statement->location, "non-void function must return a value");
                    return false;
                }
                return true;
            }
            if (!type_expression(context, statement->data.return_statement.value,
                    return_type, &expression_type, error)) return false;
            if (!sema_type_equal(return_type, expression_type)) {
                set_expression_error(error, SemExpressionErrorKind::TypeMismatch,
                    statement->location, "return value type does not match function return type");
                return false;
            }
            return true;
        case StmtKind::Break:
        case StmtKind::Continue:
            return true;
    }
    return true;
}

bool sema_expression_context_init(
    SemExpressionContext* context,
    Arena* arena,
    SemDeclarationContext* declarations,
    SemResolutionContext* resolution
) {
    if (context == nullptr || arena == nullptr || declarations == nullptr
        || resolution == nullptr || declarations->arena != arena
        || resolution->arena != arena || resolution->declarations != declarations) {
        return false;
    }
    *context = SemExpressionContext{arena, declarations, resolution,
        nullptr, 0, 0};
    return true;
}

bool sema_type_program_expressions(
    SemExpressionContext* context,
    const Program* program,
    SemExpressionError* error
) {
    if (error != nullptr) *error = SemExpressionError{};
    if (context == nullptr || program == nullptr || context->arena == nullptr
        || context->declarations == nullptr || context->resolution == nullptr) {
        set_expression_error(error, SemExpressionErrorKind::InvalidArgument,
            SourceLocation{}, "invalid expression analysis arguments");
        return false;
    }
    for (std::size_t i = 0; i < program->declaration_count; ++i) {
        Decl* declaration = program->declarations[i];
        if (declaration == nullptr) continue;
        if (declaration->kind == DeclKind::Variable) {
            const SemRegisteredGlobal* global = sema_registered_global(
                context->declarations, declaration);
            if (global == nullptr) continue;
            Expr* initializer = declaration->data.variable.initializer;
            if (initializer != nullptr) {
                SemType* actual = nullptr;
                if (!type_expression(context, initializer, global->symbol->type,
                        &actual, error)) return false;
                if (!sema_type_equal(actual, global->symbol->type)) {
                    set_expression_error(error, SemExpressionErrorKind::TypeMismatch,
                        initializer->location, "global initializer type mismatch");
                    return false;
                }
            }
        } else if (declaration->kind == DeclKind::Function) {
            const SemRegisteredFunction* function = sema_registered_function(
                context->declarations, declaration);
            if (function != nullptr && declaration->data.function.body != nullptr
                && !type_statement(context, declaration->data.function.body,
                    function->return_type, error)) return false;
        }
    }
    return true;
}
