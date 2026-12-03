#include "sema_control_flow.hpp"

#include <cstddef>

static void set_control_flow_error(
    SemControlFlowError* error,
    SemControlFlowErrorKind kind,
    SourceLocation location,
    std::string_view message
) {
    if (error == nullptr) {
        return;
    }
    error->kind = kind;
    error->location = location;
    error->message = message;
}

static bool is_void_type(const SemType* type) {
    return type != nullptr
        && type->kind == SemTypeKind::Primitive
        && type->data.primitive == PrimitiveType::Void;
}

static bool validate_statement(
    const Stmt* statement,
    std::size_t loop_depth,
    const SemType* return_type,
    SemControlFlowError* error
);

static bool validate_block(
    const Stmt* statement,
    std::size_t loop_depth,
    const SemType* return_type,
    SemControlFlowError* error
) {
    if (statement == nullptr) {
        return true;
    }
    if (statement->data.block.statement_count != 0
        && statement->data.block.statements == nullptr) {
        set_control_flow_error(error, SemControlFlowErrorKind::InvalidArgument,
            statement->location, "block has a missing statement array");
        return false;
    }
    for (std::size_t i = 0; i < statement->data.block.statement_count; ++i) {
        if (!validate_statement(statement->data.block.statements[i],
                loop_depth, return_type, error)) {
            return false;
        }
    }
    return true;
}

static bool validate_for_initializer(
    const ForInitializer& initializer,
    SourceLocation location,
    SemControlFlowError* error
) {
    if (initializer.kind != ForInitializerKind::VariableDeclaration) {
        return true;
    }
    const VariableDeclData& variable = initializer.data.variable;
    if (variable.variable_kind == VariableKind::Const
        && variable.initializer == nullptr) {
        set_control_flow_error(error,
            SemControlFlowErrorKind::ConstRequiresInitializer,
            location, "const declaration requires an initializer");
        return false;
    }
    return true;
}

static bool validate_statement(
    const Stmt* statement,
    std::size_t loop_depth,
    const SemType* return_type,
    SemControlFlowError* error
) {
    if (statement == nullptr) {
        return true;
    }

    switch (statement->kind) {
        case StmtKind::VariableDeclaration: {
            const VariableDeclData& variable =
                statement->data.variable_declaration;
            if (variable.variable_kind == VariableKind::Const
                && variable.initializer == nullptr) {
                set_control_flow_error(error,
                    SemControlFlowErrorKind::ConstRequiresInitializer,
                    statement->location,
                    "const declaration requires an initializer");
                return false;
            }
            return true;
        }
        case StmtKind::Expression:
            return true;
        case StmtKind::Block:
            return validate_block(statement, loop_depth, return_type, error);
        case StmtKind::If:
            return validate_statement(statement->data.if_statement.then_branch,
                    loop_depth, return_type, error)
                && validate_statement(statement->data.if_statement.else_branch,
                    loop_depth, return_type, error);
        case StmtKind::ForCondition:
            if (loop_depth == static_cast<std::size_t>(-1)) {
                set_control_flow_error(error,
                    SemControlFlowErrorKind::InvalidArgument,
                    statement->location, "loop nesting depth overflow");
                return false;
            }
            return validate_statement(statement->data.condition_for.body,
                loop_depth + 1, return_type, error);
        case StmtKind::ForCStyle:
            if (!validate_for_initializer(statement->data.c_style_for.initializer,
                    statement->location, error)) {
                return false;
            }
            if (loop_depth == static_cast<std::size_t>(-1)) {
                set_control_flow_error(error,
                    SemControlFlowErrorKind::InvalidArgument,
                    statement->location, "loop nesting depth overflow");
                return false;
            }
            return validate_statement(statement->data.c_style_for.body,
                loop_depth + 1, return_type, error);
        case StmtKind::Break:
            if (loop_depth == 0) {
                set_control_flow_error(error,
                    SemControlFlowErrorKind::BreakOutsideLoop,
                    statement->location, "break is only valid inside a loop");
                return false;
            }
            return true;
        case StmtKind::Continue:
            if (loop_depth == 0) {
                set_control_flow_error(error,
                    SemControlFlowErrorKind::ContinueOutsideLoop,
                    statement->location, "continue is only valid inside a loop");
                return false;
            }
            return true;
        case StmtKind::Return:
            if (return_type == nullptr) {
                set_control_flow_error(error,
                    SemControlFlowErrorKind::ReturnOutsideFunction,
                    statement->location, "return is only valid inside a function");
                return false;
            }
            if (is_void_type(return_type)
                && statement->data.return_statement.value != nullptr) {
                set_control_flow_error(error,
                    SemControlFlowErrorKind::VoidFunctionReturnsValue,
                    statement->location,
                    "void function cannot return a value");
                return false;
            }
            if (!is_void_type(return_type)
                && statement->data.return_statement.value == nullptr) {
                set_control_flow_error(error,
                    SemControlFlowErrorKind::NonVoidFunctionMissingReturn,
                    statement->location,
                    "non-void function return requires a value");
                return false;
            }
            return true;
    }
    return true;
}

/*
 * A statement guarantees a return only when every path through it returns.
 * Loops are deliberately not treated as guaranteed returns: their condition
 * may initially be false, and the specification does not define them as
 * compile-time infinite loops.
 */
static bool statement_guarantees_return(const Stmt* statement) {
    if (statement == nullptr) {
        return false;
    }
    switch (statement->kind) {
        case StmtKind::Return:
            return true;
        case StmtKind::Block:
            for (std::size_t i = 0; i < statement->data.block.statement_count; ++i) {
                if (statement_guarantees_return(
                        statement->data.block.statements[i])) {
                    return true;
                }
            }
            return false;
        case StmtKind::If:
            return statement->data.if_statement.else_branch != nullptr
                && statement_guarantees_return(
                    statement->data.if_statement.then_branch)
                && statement_guarantees_return(
                    statement->data.if_statement.else_branch);
        case StmtKind::VariableDeclaration:
        case StmtKind::Expression:
        case StmtKind::ForCondition:
        case StmtKind::ForCStyle:
        case StmtKind::Break:
        case StmtKind::Continue:
            return false;
    }
    return false;
}

bool sema_validate_control_flow(
    SemDeclarationContext* declarations,
    const Program* program,
    SemControlFlowError* error
) {
    if (error != nullptr) {
        *error = SemControlFlowError{};
    }
    if (declarations == nullptr || declarations->arena == nullptr
        || program == nullptr
        || (program->declaration_count != 0 && program->declarations == nullptr)) {
        set_control_flow_error(error, SemControlFlowErrorKind::InvalidArgument,
            SourceLocation{}, "invalid control-flow validation arguments");
        return false;
    }

    for (std::size_t i = 0; i < program->declaration_count; ++i) {
        const Decl* declaration = program->declarations[i];
        if (declaration == nullptr) {
            set_control_flow_error(error, SemControlFlowErrorKind::InvalidArgument,
                SourceLocation{}, "program contains a null declaration");
            return false;
        }
        if (declaration->kind == DeclKind::Variable) {
            const VariableDeclData& variable = declaration->data.variable;
            if (variable.variable_kind == VariableKind::Const
                && variable.initializer == nullptr) {
                set_control_flow_error(error,
                    SemControlFlowErrorKind::ConstRequiresInitializer,
                    declaration->location,
                    "const declaration requires an initializer");
                return false;
            }
            continue;
        }
        if (declaration->kind != DeclKind::Function) {
            continue;
        }

        const SemRegisteredFunction* function = sema_registered_function(
            declarations, declaration);
        if (function == nullptr) {
            set_control_flow_error(error, SemControlFlowErrorKind::InvalidArgument,
                declaration->location,
                "function declaration is missing registered semantic data");
            return false;
        }

        const Stmt* body = declaration->data.function.body;
        if (!validate_statement(body, 0, function->return_type, error)) {
            return false;
        }
        if (!is_void_type(function->return_type)
            && !statement_guarantees_return(body)) {
            set_control_flow_error(error,
                SemControlFlowErrorKind::NonVoidFunctionMissingReturn,
                declaration->location,
                "non-void function does not return on every reachable path");
            return false;
        }
    }
    return true;
}
