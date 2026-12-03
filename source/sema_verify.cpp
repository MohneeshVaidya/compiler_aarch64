#include "sema_verify.hpp"

#include "sema_aliases.hpp"

#include <cstddef>

static void set_verification_error(
    SemVerificationError* error,
    SemVerificationErrorKind kind,
    SourceLocation location,
    std::string_view message
) {
    if (error == nullptr || error->kind != SemVerificationErrorKind::None) {
        return;
    }
    error->kind = kind;
    error->location = location;
    error->message = message;
}

static bool verify_expression(
    const Expr* expression,
    const SemDeclarationContext* declarations,
    const SemResolutionContext* resolution,
    const SemExpressionContext* expressions,
    SemVerificationError* error
);

static bool verify_statement(
    const Stmt* statement,
    const SemDeclarationContext* declarations,
    const SemResolutionContext* resolution,
    const SemExpressionContext* expressions,
    SemVerificationError* error
);

static bool verify_expression(
    const Expr* expression,
    const SemDeclarationContext* declarations,
    const SemResolutionContext* resolution,
    const SemExpressionContext* expressions,
    SemVerificationError* error
) {
    if (expression == nullptr) {
        set_verification_error(error, SemVerificationErrorKind::MalformedAst,
            SourceLocation{}, "required expression node is null");
        return false;
    }

    SemType* result_type = sema_expression_type(expressions, expression);
    if (result_type == nullptr) {
        set_verification_error(error,
            SemVerificationErrorKind::MissingExpressionType,
            expression->location,
            "expression has no semantic type annotation");
        return false;
    }

    switch (expression->kind) {
        case ExprKind::Identifier: {
            SemSymbol* symbol = sema_resolved_identifier(resolution, expression);
            if (symbol == nullptr) {
                set_verification_error(error,
                    SemVerificationErrorKind::MissingIdentifierResolution,
                    expression->location,
                    "identifier has no resolved symbol");
                return false;
            }
            if (symbol->type == nullptr
                || !sema_type_equal(result_type, symbol->type)) {
                set_verification_error(error,
                    SemVerificationErrorKind::InvalidIdentifierSymbol,
                    expression->location,
                    "identifier type does not match its resolved symbol");
                return false;
            }
            return true;
        }
        case ExprKind::IntegerLiteral:
        case ExprKind::BooleanLiteral:
        case ExprKind::NullptrLiteral:
            return true;
        case ExprKind::Unary:
            return verify_expression(expression->data.unary.operand,
                declarations, resolution, expressions, error);
        case ExprKind::Binary:
            return verify_expression(expression->data.binary.left,
                    declarations, resolution, expressions, error)
                && verify_expression(expression->data.binary.right,
                    declarations, resolution, expressions, error);
        case ExprKind::Assignment: {
            const Expr* target = expression->data.assignment.target;
            const Expr* value = expression->data.assignment.value;
            if (!verify_expression(target, declarations, resolution,
                    expressions, error)
                || !verify_expression(value, declarations, resolution,
                    expressions, error)) {
                return false;
            }
            SemType* target_type = sema_expression_type(expressions, target);
            SemType* value_type = sema_expression_type(expressions, value);
            if (!sema_type_equal(result_type, target_type)
                || !sema_type_equal(target_type, value_type)) {
                set_verification_error(error,
                    SemVerificationErrorKind::InconsistentSemanticType,
                    expression->location,
                    "assignment result, target, and value types are inconsistent");
                return false;
            }
            return true;
        }
        case ExprKind::Call: {
            const CallExprData& call = expression->data.call;
            if (call.argument_count != 0 && call.arguments == nullptr) {
                set_verification_error(error,
                    SemVerificationErrorKind::MalformedAst,
                    expression->location,
                    "call has a missing argument array");
                return false;
            }
            if (!verify_expression(call.callee, declarations, resolution,
                    expressions, error)) {
                return false;
            }
            for (std::size_t i = 0; i < call.argument_count; ++i) {
                if (!verify_expression(call.arguments[i], declarations,
                        resolution, expressions, error)) {
                    return false;
                }
            }
            SemType* callee_type = sema_expression_type(expressions, call.callee);
            if (callee_type == nullptr || callee_type->kind != SemTypeKind::Function
                || callee_type->data.function.return_type == nullptr
                || !sema_type_equal(result_type,
                    callee_type->data.function.return_type)
                || call.argument_count != callee_type->data.function.parameter_count) {
                set_verification_error(error,
                    SemVerificationErrorKind::InconsistentSemanticType,
                    expression->location,
                    "call annotation is inconsistent with its function type");
                return false;
            }
            for (std::size_t i = 0; i < call.argument_count; ++i) {
                SemType* argument_type = sema_expression_type(
                    expressions, call.arguments[i]);
                SemType* parameter_type =
                    callee_type->data.function.parameter_types[i];
                if (parameter_type == nullptr
                    || !sema_type_equal(argument_type, parameter_type)) {
                    set_verification_error(error,
                        SemVerificationErrorKind::InconsistentSemanticType,
                        call.arguments[i]->location,
                        "call argument type does not match its parameter type");
                    return false;
                }
            }
            return true;
        }
        case ExprKind::FieldAccess:
            return verify_expression(expression->data.field_access.object,
                declarations, resolution, expressions, error);
        case ExprKind::Cast:
            return verify_expression(expression->data.cast.operand,
                declarations, resolution, expressions, error);
        case ExprKind::Sizeof:
            return true;
    }

    set_verification_error(error, SemVerificationErrorKind::MalformedAst,
        expression->location, "expression has an unknown AST kind");
    return false;
}

static bool verify_variable(
    const VariableDeclData& variable,
    const Stmt* statement,
    const SemDeclarationContext* declarations,
    const SemResolutionContext* resolution,
    const SemExpressionContext* expressions,
    SemVerificationError* error,
    SourceLocation location
) {
    if (variable.initializer != nullptr
        && !verify_expression(variable.initializer, declarations, resolution,
            expressions, error)) {
        return false;
    }
    if (statement != nullptr) {
        SemSymbol* symbol = sema_resolved_local(resolution, statement);
        if (symbol == nullptr) {
            set_verification_error(error,
                SemVerificationErrorKind::MissingLocalSymbol,
                location, "local declaration has no registered semantic symbol");
            return false;
        }
        if (symbol->kind != SemSymbolKind::LocalVariable
            || symbol->statement != statement || symbol->type == nullptr) {
            set_verification_error(error,
                SemVerificationErrorKind::InvalidLocalSymbol,
                location, "local declaration symbol is inconsistent");
            return false;
        }
        if (variable.initializer != nullptr) {
            SemType* initializer_type = sema_expression_type(
                expressions, variable.initializer);
            if (!sema_type_equal(symbol->type, initializer_type)) {
                set_verification_error(error,
                    SemVerificationErrorKind::InconsistentSemanticType,
                    location,
                    "local initializer type does not match its declared symbol type");
                return false;
            }
        }
    }
    return true;
}

static bool verify_statement(
    const Stmt* statement,
    const SemDeclarationContext* declarations,
    const SemResolutionContext* resolution,
    const SemExpressionContext* expressions,
    SemVerificationError* error
) {
    if (statement == nullptr) {
        set_verification_error(error, SemVerificationErrorKind::MalformedAst,
            SourceLocation{}, "required statement node is null");
        return false;
    }
    switch (statement->kind) {
        case StmtKind::VariableDeclaration:
            return verify_variable(statement->data.variable_declaration,
                statement, declarations, resolution, expressions, error,
                statement->location);
        case StmtKind::Expression:
            return verify_expression(statement->data.expression.expression,
                declarations, resolution, expressions, error);
        case StmtKind::Block: {
            const BlockStmtData& block = statement->data.block;
            if (block.statement_count != 0 && block.statements == nullptr) {
                set_verification_error(error, SemVerificationErrorKind::MalformedAst,
                    statement->location, "block has a missing statement array");
                return false;
            }
            for (std::size_t i = 0; i < block.statement_count; ++i) {
                if (!verify_statement(block.statements[i], declarations,
                        resolution, expressions, error)) {
                    return false;
                }
            }
            return true;
        }
        case StmtKind::If:
            return verify_expression(statement->data.if_statement.condition,
                    declarations, resolution, expressions, error)
                && verify_statement(statement->data.if_statement.then_branch,
                    declarations, resolution, expressions, error)
                && (statement->data.if_statement.else_branch == nullptr
                    || verify_statement(statement->data.if_statement.else_branch,
                        declarations, resolution, expressions, error));
        case StmtKind::ForCondition:
            return (statement->data.condition_for.condition == nullptr
                    || verify_expression(statement->data.condition_for.condition,
                        declarations, resolution, expressions, error))
                && verify_statement(statement->data.condition_for.body,
                    declarations, resolution, expressions, error);
        case StmtKind::ForCStyle: {
            const CStyleForStmtData& loop = statement->data.c_style_for;
            if (loop.initializer.kind == ForInitializerKind::VariableDeclaration) {
                if (loop.initializer.data.variable.variable_kind == VariableKind::Const
                    && loop.initializer.data.variable.initializer == nullptr) {
                    set_verification_error(error,
                        SemVerificationErrorKind::MalformedAst,
                        statement->location,
                        "const loop initializer is missing its initializer");
                    return false;
                }
                SemSymbol* loop_symbol = sema_resolved_local(resolution, statement);
                if (loop_symbol == nullptr
                    || loop_symbol->kind != SemSymbolKind::LocalVariable
                    || loop_symbol->statement != statement
                    || loop_symbol->type == nullptr) {
                    set_verification_error(error,
                        SemVerificationErrorKind::InvalidLocalSymbol,
                        statement->location,
                        "C-style loop declaration has no valid semantic symbol");
                    return false;
                }
                if (loop.initializer.data.variable.initializer != nullptr
                    && !verify_expression(loop.initializer.data.variable.initializer,
                        declarations, resolution, expressions, error)) {
                    return false;
                }
                if (loop.initializer.data.variable.initializer != nullptr
                    && !sema_type_equal(loop_symbol->type,
                        sema_expression_type(expressions,
                            loop.initializer.data.variable.initializer))) {
                    set_verification_error(error,
                        SemVerificationErrorKind::InconsistentSemanticType,
                        statement->location,
                        "C-style loop initializer type does not match its symbol type");
                    return false;
                }
            } else if (loop.initializer.kind == ForInitializerKind::Expression) {
                if (!verify_expression(loop.initializer.data.expression,
                        declarations, resolution, expressions, error)) {
                    return false;
                }
            } else if (loop.initializer.kind != ForInitializerKind::None) {
                set_verification_error(error, SemVerificationErrorKind::MalformedAst,
                    statement->location, "C-style loop has an unknown initializer kind");
                return false;
            }
            return (loop.condition == nullptr
                    || verify_expression(loop.condition, declarations,
                        resolution, expressions, error))
                && (loop.update == nullptr
                    || verify_expression(loop.update, declarations,
                        resolution, expressions, error))
                && verify_statement(loop.body, declarations, resolution,
                    expressions, error);
        }
        case StmtKind::Break:
        case StmtKind::Continue:
            return true;
        case StmtKind::Return:
            return statement->data.return_statement.value == nullptr
                || verify_expression(statement->data.return_statement.value,
                    declarations, resolution, expressions, error);
    }
    set_verification_error(error, SemVerificationErrorKind::MalformedAst,
        statement->location, "statement has an unknown AST kind");
    return false;
}

bool sema_verify_program(
    const Program* program,
    const SemDeclarationContext* declarations,
    const SemResolutionContext* resolution,
    const SemExpressionContext* expressions,
    SemVerificationError* error
) {
    if (error != nullptr) {
        *error = {};
    }
    if (program == nullptr || declarations == nullptr || resolution == nullptr
        || expressions == nullptr || declarations->symbols == nullptr
        || declarations->types == nullptr || declarations->structures == nullptr
        || resolution->declarations != declarations
        || expressions->declarations != declarations
        || expressions->resolution != resolution
        || resolution->program != program
        || (program->declaration_count != 0 && program->declarations == nullptr)) {
        set_verification_error(error, SemVerificationErrorKind::InvalidArgument,
            SourceLocation{}, "invalid or mismatched semantic verification contexts");
        return false;
    }

    for (std::size_t i = 0; i < program->declaration_count; ++i) {
        const Decl* declaration = program->declarations[i];
        if (declaration == nullptr) {
            set_verification_error(error, SemVerificationErrorKind::MalformedAst,
                SourceLocation{}, "program contains a null declaration");
            return false;
        }
        switch (declaration->kind) {
            case DeclKind::TypeAlias: {
                const SemTypeNameEntry* entry = sema_type_lookup_name(
                    declarations->types, declaration->data.type_alias.name);
                if (entry == nullptr || entry->kind != SemTypeNameKind::Alias
                    || entry->state != SemTypeAliasState::Resolved
                    || entry->type == nullptr) {
                    set_verification_error(error,
                        SemVerificationErrorKind::MissingTypeRegistration,
                        declaration->location,
                        "type alias is not fully registered and resolved");
                    return false;
                }
                break;
            }
            case DeclKind::Struct: {
                const SemTypeNameEntry* entry = sema_type_lookup_name(
                    declarations->types, declaration->data.structure.name);
                if (entry == nullptr || entry->kind != SemTypeNameKind::Struct
                    || entry->type == nullptr) {
                    set_verification_error(error,
                        SemVerificationErrorKind::MissingTypeRegistration,
                        declaration->location,
                        "structure type is not registered");
                    return false;
                }
                break;
            }
            case DeclKind::Variable: {
                const SemRegisteredGlobal* global = sema_registered_global(
                    declarations, declaration);
                if (global == nullptr || global->symbol == nullptr
                    || global->symbol->kind != SemSymbolKind::GlobalVariable
                    || global->symbol->declaration != declaration
                    || global->symbol->type == nullptr) {
                    set_verification_error(error,
                        SemVerificationErrorKind::InvalidGlobalRegistration,
                        declaration->location,
                        "global declaration has no valid registered symbol");
                    return false;
                }
                if (declaration->data.variable.initializer != nullptr
                    && !verify_expression(declaration->data.variable.initializer,
                        declarations, resolution, expressions, error)) {
                    return false;
                }
                if (declaration->data.variable.initializer != nullptr
                    && !sema_type_equal(global->symbol->type,
                        sema_expression_type(expressions,
                            declaration->data.variable.initializer))) {
                    set_verification_error(error,
                        SemVerificationErrorKind::InconsistentSemanticType,
                        declaration->location,
                        "global initializer type does not match its declared type");
                    return false;
                }
                break;
            }
            case DeclKind::Function: {
                const SemRegisteredFunction* function = sema_registered_function(
                    declarations, declaration);
                if (function == nullptr || function->symbol == nullptr
                    || function->symbol->declaration != declaration
                    || function->symbol->type == nullptr
                    || function->return_type == nullptr
                    || function->parameter_count
                        != declaration->data.function.parameter_count
                    || (function->parameter_count != 0
                        && function->parameters == nullptr)) {
                    set_verification_error(error,
                        SemVerificationErrorKind::InvalidFunctionRegistration,
                        declaration->location,
                        "function registration is incomplete or inconsistent");
                    return false;
                }
                if (function->symbol->kind != SemSymbolKind::Function
                    || function->symbol->type->kind != SemTypeKind::Function) {
                    set_verification_error(error,
                        SemVerificationErrorKind::InvalidFunctionRegistration,
                        declaration->location,
                        "function symbol does not have a function type");
                    return false;
                }
                const SemFunctionTypeData& signature =
                    function->symbol->type->data.function;
                if (signature.parameter_count != function->parameter_count
                    || signature.return_type == nullptr
                    || !sema_type_equal(signature.return_type, function->return_type)) {
                    set_verification_error(error,
                        SemVerificationErrorKind::InvalidFunctionRegistration,
                        declaration->location,
                        "registered function signature is inconsistent");
                    return false;
                }
                for (std::size_t p = 0; p < function->parameter_count; ++p) {
                    if (function->parameters[p].type == nullptr
                        || function->parameters[p].name
                            != declaration->data.function.parameters[p].name
                        || signature.parameter_types == nullptr
                        || signature.parameter_types[p] == nullptr
                        || !sema_type_equal(function->parameters[p].type,
                            signature.parameter_types[p])) {
                        set_verification_error(error,
                            SemVerificationErrorKind::InvalidFunctionRegistration,
                            declaration->data.function.parameters[p].location,
                            "registered parameter type is inconsistent");
                        return false;
                    }
                }
                if (declaration->data.function.body != nullptr
                    && !verify_statement(declaration->data.function.body,
                        declarations, resolution, expressions, error)) {
                    return false;
                }
                break;
            }
        }
    }
    return true;
}
