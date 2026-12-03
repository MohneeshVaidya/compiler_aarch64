#include "sema_resolution.hpp"

#include "arena.hpp"

#include <cstddef>
#include <limits>

static void set_resolution_error(
    SemResolutionError* error,
    SemResolutionErrorKind kind,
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

static bool grow_storage(
    Arena* arena,
    const void* old_data,
    std::size_t old_count,
    std::size_t old_capacity,
    std::size_t element_size,
    std::size_t element_alignment,
    void** new_data,
    std::size_t* new_capacity
) {
    if (arena == nullptr || new_data == nullptr || new_capacity == nullptr
        || element_size == 0) {
        return false;
    }
    const std::size_t capacity = old_capacity == 0 ? 16 : old_capacity * 2;
    if (capacity < old_capacity
        || capacity > std::numeric_limits<std::size_t>::max() / element_size) {
        return false;
    }
    void* memory = nullptr;
    if (!arena_allocate_array(arena, capacity, element_size,
            element_alignment, &memory) || memory == nullptr) {
        return false;
    }
    auto* destination = static_cast<unsigned char*>(memory);
    const auto* source = static_cast<const unsigned char*>(old_data);
    for (std::size_t i = 0; i < old_count * element_size; ++i) {
        destination[i] = source[i];
    }
    *new_data = memory;
    *new_capacity = capacity;
    return true;
}

static bool append_identifier(
    SemResolutionContext* context,
    const Expr* expression,
    SemSymbol* symbol
) {
    if (context->identifier_count == context->identifier_capacity) {
        void* memory = nullptr;
        std::size_t capacity = 0;
        if (!grow_storage(context->arena, context->identifiers,
                context->identifier_count, context->identifier_capacity,
                sizeof(SemResolvedIdentifier), alignof(SemResolvedIdentifier),
                &memory, &capacity)) {
            return false;
        }
        context->identifiers = static_cast<SemResolvedIdentifier*>(memory);
        context->identifier_capacity = capacity;
    }
    context->identifiers[context->identifier_count++] =
        SemResolvedIdentifier{expression, symbol};
    return true;
}

static bool append_local(
    SemResolutionContext* context,
    const Stmt* statement,
    SemSymbol* symbol
) {
    if (context->local_count == context->local_capacity) {
        void* memory = nullptr;
        std::size_t capacity = 0;
        if (!grow_storage(context->arena, context->locals,
                context->local_count, context->local_capacity,
                sizeof(SemResolvedLocal), alignof(SemResolvedLocal),
                &memory, &capacity)) {
            return false;
        }
        context->locals = static_cast<SemResolvedLocal*>(memory);
        context->local_capacity = capacity;
    }
    context->locals[context->local_count++] = SemResolvedLocal{statement, symbol};
    return true;
}

bool sema_resolution_init(
    SemResolutionContext* context,
    Arena* arena,
    SemDeclarationContext* declarations
) {
    if (context == nullptr) {
        return false;
    }
    *context = SemResolutionContext{};
    if (arena == nullptr || declarations == nullptr
        || declarations->arena != arena || declarations->symbols == nullptr
        || declarations->types == nullptr) {
        return false;
    }
    context->arena = arena;
    context->declarations = declarations;
    return true;
}

static bool global_is_visible(
    const SemResolutionContext* context,
    const SemSymbol* symbol,
    std::size_t current_declaration_index
) {
    if (symbol->kind != SemSymbolKind::GlobalVariable) {
        return true;
    }
    for (std::size_t i = 0; i < context->program->declaration_count; ++i) {
        const Decl* declaration = context->program->declarations[i];
        if (declaration == symbol->declaration) {
            return i < current_declaration_index;
        }
    }
    return false;
}

static bool resolve_identifier(
    SemResolutionContext* context,
    Expr* expression,
    std::size_t current_declaration_index,
    SemResolutionError* error
) {
    const std::string_view name = expression->data.identifier.name;
    SemSymbol* symbol = sema_symbol_lookup(
        context->declarations->symbols, name);
    if (symbol == nullptr) {
        set_resolution_error(error, SemResolutionErrorKind::UndeclaredIdentifier,
            expression->location, "use of undeclared identifier");
        return false;
    }
    if (!global_is_visible(context, symbol, current_declaration_index)) {
        set_resolution_error(error, SemResolutionErrorKind::UseBeforeDeclaration,
            expression->location, "global variable used before its declaration");
        return false;
    }
    if (!append_identifier(context, expression, symbol)) {
        set_resolution_error(error, SemResolutionErrorKind::AllocationFailure,
            expression->location, "could not record identifier resolution");
        return false;
    }
    return true;
}

static bool resolve_expression(
    SemResolutionContext* context,
    Expr* expression,
    std::size_t current_declaration_index,
    SemResolutionError* error
) {
    if (expression == nullptr) {
        set_resolution_error(error, SemResolutionErrorKind::InvalidArgument,
            SourceLocation{}, "missing expression in AST");
        return false;
    }
    switch (expression->kind) {
        case ExprKind::Identifier:
            return resolve_identifier(context, expression,
                current_declaration_index, error);
        case ExprKind::IntegerLiteral:
        case ExprKind::BooleanLiteral:
        case ExprKind::NullptrLiteral:
            return true;
        case ExprKind::Unary:
            return resolve_expression(context, expression->data.unary.operand,
                current_declaration_index, error);
        case ExprKind::Binary:
            return resolve_expression(context, expression->data.binary.left,
                    current_declaration_index, error)
                && resolve_expression(context, expression->data.binary.right,
                    current_declaration_index, error);
        case ExprKind::Assignment:
            return resolve_expression(context, expression->data.assignment.target,
                    current_declaration_index, error)
                && resolve_expression(context, expression->data.assignment.value,
                    current_declaration_index, error);
        case ExprKind::Call: {
            Expr* callee = expression->data.call.callee;
            bool builtin_call = false;
            if (callee != nullptr && callee->kind == ExprKind::Identifier) {
                const std::string_view name = callee->data.identifier.name;
                const bool builtin_name = name == "alloc" || name == "free";
                const bool has_user_symbol = sema_symbol_lookup(
                    context->declarations->symbols, name) != nullptr;
                builtin_call = builtin_name && !has_user_symbol;
            }
            if (!builtin_call
                && !resolve_expression(context, callee,
                    current_declaration_index, error)) {
                return false;
            }
            if (expression->data.call.argument_count != 0
                && expression->data.call.arguments == nullptr) {
                set_resolution_error(error, SemResolutionErrorKind::InvalidArgument,
                    expression->location, "missing call argument array");
                return false;
            }
            for (std::size_t i = 0;
                 i < expression->data.call.argument_count; ++i) {
                if (!resolve_expression(context,
                        expression->data.call.arguments[i],
                        current_declaration_index, error)) {
                    return false;
                }
            }
            return true;
        }
        case ExprKind::FieldAccess:
            return resolve_expression(context, expression->data.field_access.object,
                current_declaration_index, error);
        case ExprKind::Cast:
            return resolve_expression(context, expression->data.cast.operand,
                current_declaration_index, error);
        case ExprKind::Sizeof:
            return true;
    }
    set_resolution_error(error, SemResolutionErrorKind::InvalidArgument,
        expression->location, "unknown expression kind");
    return false;
}

static bool resolve_variable(
    SemResolutionContext* context,
    const VariableDeclData* variable,
    const Stmt* statement,
    bool global,
    std::size_t current_declaration_index,
    SemResolutionError* error
) {
    if (variable == nullptr || variable->name.empty() || variable->type == nullptr) {
        set_resolution_error(error, SemResolutionErrorKind::InvalidArgument,
            statement == nullptr ? SourceLocation{} : statement->location,
            "invalid variable declaration");
        return false;
    }
    if (variable->initializer != nullptr
        && !resolve_expression(context, variable->initializer,
            current_declaration_index, error)) {
        return false;
    }

    SemType* type = nullptr;
    SemTypeError type_error{};
    if (!sema_type_resolve(context->declarations->types,
            variable->type, &type, &type_error)) {
        set_resolution_error(error, SemResolutionErrorKind::InvalidType,
            type_error.location, type_error.message);
        return false;
    }

    SemSymbol* symbol = nullptr;
    SemSymbolError symbol_error{};
    const SemSymbolKind kind = global
        ? SemSymbolKind::GlobalVariable : SemSymbolKind::LocalVariable;
    if (!sema_symbol_declare(context->declarations->symbols,
            variable->name, kind, type,
            variable->variable_kind == VariableKind::Let,
            statement == nullptr ? SourceLocation{} : statement->location,
            nullptr, statement, &symbol, &symbol_error)) {
        set_resolution_error(error,
            symbol_error.kind == SemSymbolErrorKind::DuplicateDeclaration
                ? SemResolutionErrorKind::DuplicateDeclaration
                : SemResolutionErrorKind::AllocationFailure,
            symbol_error.location, symbol_error.message);
        return false;
    }
    if (!global && !append_local(context, statement, symbol)) {
        set_resolution_error(error, SemResolutionErrorKind::AllocationFailure,
            statement->location, "could not record local declaration binding");
        return false;
    }
    return true;
}

static bool resolve_block_contents(
    SemResolutionContext* context,
    Stmt* block,
    std::size_t current_declaration_index,
    bool create_scope,
    SemResolutionError* error
);

static bool resolve_statement(
    SemResolutionContext* context,
    Stmt* statement,
    std::size_t current_declaration_index,
    SemResolutionError* error
) {
    if (statement == nullptr) {
        set_resolution_error(error, SemResolutionErrorKind::InvalidArgument,
            SourceLocation{}, "null statement in AST");
        return false;
    }
    switch (statement->kind) {
        case StmtKind::VariableDeclaration:
            return resolve_variable(context,
                &statement->data.variable_declaration, statement, false,
                current_declaration_index, error);
        case StmtKind::Expression:
            return resolve_expression(context,
                statement->data.expression.expression,
                current_declaration_index, error);
        case StmtKind::Block:
            return resolve_block_contents(context, statement,
                current_declaration_index, true, error);
        case StmtKind::If:
            if (!resolve_expression(context, statement->data.if_statement.condition,
                    current_declaration_index, error)) {
                return false;
            }
            if (!resolve_statement(context, statement->data.if_statement.then_branch,
                    current_declaration_index, error)) {
                return false;
            }
            return statement->data.if_statement.else_branch == nullptr
                || resolve_statement(context, statement->data.if_statement.else_branch,
                    current_declaration_index, error);
        case StmtKind::ForCondition:
            if (!resolve_expression(context, statement->data.condition_for.condition,
                    current_declaration_index, error)) {
                return false;
            }
            return resolve_statement(context, statement->data.condition_for.body,
                current_declaration_index, error);
        case StmtKind::ForCStyle: {
            if (!sema_scope_enter(context->declarations->symbols, nullptr)) {
                set_resolution_error(error, SemResolutionErrorKind::ScopeFailure,
                    statement->location, "could not enter for-loop scope");
                return false;
            }
            const ForInitializer* initializer =
                &statement->data.c_style_for.initializer;
            bool success = true;
            if (initializer->kind == ForInitializerKind::VariableDeclaration) {
                success = resolve_variable(context, &initializer->data.variable,
                    statement, false, current_declaration_index, error);
            } else if (initializer->kind == ForInitializerKind::Expression) {
                success = resolve_expression(context, initializer->data.expression,
                    current_declaration_index, error);
            }
            if (success && statement->data.c_style_for.condition != nullptr) {
                success = resolve_expression(context,
                    statement->data.c_style_for.condition,
                    current_declaration_index, error);
            }
            if (success && statement->data.c_style_for.update != nullptr) {
                success = resolve_expression(context,
                    statement->data.c_style_for.update,
                    current_declaration_index, error);
            }
            if (success) {
                success = resolve_statement(context,
                    statement->data.c_style_for.body,
                    current_declaration_index, error);
            }
            if (!sema_scope_leave(context->declarations->symbols, nullptr)) {
                set_resolution_error(error, SemResolutionErrorKind::ScopeFailure,
                    statement->location, "could not leave for-loop scope");
                return false;
            }
            return success;
        }
        case StmtKind::Break:
        case StmtKind::Continue:
            return true;
        case StmtKind::Return:
            return statement->data.return_statement.value == nullptr
                || resolve_expression(context,
                    statement->data.return_statement.value,
                    current_declaration_index, error);
    }
    set_resolution_error(error, SemResolutionErrorKind::InvalidArgument,
        statement->location, "unknown statement kind");
    return false;
}

static bool resolve_block_contents(
    SemResolutionContext* context,
    Stmt* block,
    std::size_t current_declaration_index,
    bool create_scope,
    SemResolutionError* error
) {
    if (block == nullptr || block->kind != StmtKind::Block
        || (block->data.block.statement_count != 0
            && block->data.block.statements == nullptr)) {
        set_resolution_error(error, SemResolutionErrorKind::InvalidArgument,
            block == nullptr ? SourceLocation{} : block->location,
            "invalid block statement");
        return false;
    }
    bool entered = false;
    if (create_scope) {
        if (!sema_scope_enter(context->declarations->symbols, nullptr)) {
            set_resolution_error(error, SemResolutionErrorKind::ScopeFailure,
                block->location, "could not enter block scope");
            return false;
        }
        entered = true;
    }
    bool success = true;
    for (std::size_t i = 0; i < block->data.block.statement_count; ++i) {
        if (!resolve_statement(context, block->data.block.statements[i],
                current_declaration_index, error)) {
            success = false;
            break;
        }
    }
    if (entered && !sema_scope_leave(context->declarations->symbols, nullptr)) {
        set_resolution_error(error, SemResolutionErrorKind::ScopeFailure,
            block->location, "could not leave block scope");
        return false;
    }
    return success;
}

static bool resolve_function(
    SemResolutionContext* context,
    const Decl* declaration,
    std::size_t declaration_index,
    SemResolutionError* error
) {
    const SemRegisteredFunction* registered =
        sema_registered_function(context->declarations, declaration);
    if (registered == nullptr || declaration->data.function.body == nullptr) {
        set_resolution_error(error, SemResolutionErrorKind::InvalidArgument,
            declaration->location, "function registration or body is missing");
        return false;
    }
    SemSymbolTable* symbols = context->declarations->symbols;
    if (!sema_scope_enter(symbols, nullptr)) {
        set_resolution_error(error, SemResolutionErrorKind::ScopeFailure,
            declaration->location, "could not enter function scope");
        return false;
    }

    bool success = true;
    for (std::size_t i = 0; i < registered->parameter_count; ++i) {
        const SemRegisteredParameter* parameter = &registered->parameters[i];
        SemSymbol* symbol = nullptr;
        SemSymbolError symbol_error{};
        if (!sema_symbol_declare(symbols, parameter->name,
                SemSymbolKind::Parameter, parameter->type, true,
                parameter->location, declaration, nullptr,
                &symbol, &symbol_error)) {
            set_resolution_error(error,
                symbol_error.kind == SemSymbolErrorKind::DuplicateDeclaration
                    ? SemResolutionErrorKind::DuplicateDeclaration
                    : SemResolutionErrorKind::AllocationFailure,
                parameter->location, symbol_error.message);
            success = false;
            break;
        }
    }
    if (success) {
        success = resolve_block_contents(context,
            declaration->data.function.body, declaration_index, false, error);
    }
    if (!sema_scope_leave(symbols, nullptr)) {
        set_resolution_error(error, SemResolutionErrorKind::ScopeFailure,
            declaration->location, "could not leave function scope");
        return false;
    }
    return success;
}

bool sema_resolve_program(
    SemResolutionContext* context,
    const Program* program,
    SemResolutionError* error
) {
    if (context == nullptr || context->arena == nullptr
        || context->declarations == nullptr || program == nullptr
        || (program->declaration_count != 0 && program->declarations == nullptr)) {
        set_resolution_error(error, SemResolutionErrorKind::InvalidArgument,
            SourceLocation{}, "invalid program resolution arguments");
        return false;
    }
    context->program = program;

    for (std::size_t i = 0; i < program->declaration_count; ++i) {
        const Decl* declaration = program->declarations[i];
        if (declaration == nullptr) {
            set_resolution_error(error, SemResolutionErrorKind::InvalidArgument,
                SourceLocation{}, "null declaration in program");
            return false;
        }
        if (declaration->kind == DeclKind::Variable
            && declaration->data.variable.initializer != nullptr) {
            if (!resolve_expression(context,
                    declaration->data.variable.initializer, i, error)) {
                return false;
            }
        } else if (declaration->kind == DeclKind::Function) {
            if (!resolve_function(context, declaration, i, error)) {
                return false;
            }
        }
    }
    return true;
}

SemSymbol* sema_resolved_identifier(
    const SemResolutionContext* context,
    const Expr* expression
) {
    if (context == nullptr || expression == nullptr) {
        return nullptr;
    }
    for (std::size_t i = 0; i < context->identifier_count; ++i) {
        if (context->identifiers[i].expression == expression) {
            return context->identifiers[i].symbol;
        }
    }
    return nullptr;
}

SemSymbol* sema_resolved_local(
    const SemResolutionContext* context,
    const Stmt* statement
) {
    if (context == nullptr || statement == nullptr) {
        return nullptr;
    }
    for (std::size_t i = 0; i < context->local_count; ++i) {
        if (context->locals[i].statement == statement) {
            return context->locals[i].symbol;
        }
    }
    return nullptr;
}
