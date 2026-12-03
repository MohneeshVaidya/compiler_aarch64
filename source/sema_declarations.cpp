#include "sema_declarations.hpp"

#include "arena.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>

static void set_declaration_error(
    SemDeclarationError* error,
    SemDeclarationErrorKind kind,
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

static bool grow_array(
    Arena* arena,
    const void* old_data,
    std::size_t old_count,
    std::size_t old_capacity,
    std::size_t element_size,
    std::size_t element_alignment,
    void** new_data,
    std::size_t* new_capacity
) {
    if (arena == nullptr || new_data == nullptr || new_capacity == nullptr) {
        return false;
    }
    const std::size_t capacity = old_capacity == 0 ? 8 : old_capacity * 2;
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

bool sema_declarations_init(
    SemDeclarationContext* context,
    Arena* arena,
    SemTypeContext* types,
    SemStructContext* structures,
    SemSymbolTable* symbols
) {
    if (context == nullptr) {
        return false;
    }
    *context = SemDeclarationContext{};
    if (arena == nullptr || types == nullptr || structures == nullptr
        || symbols == nullptr || types->arena != arena
        || structures->types != types || symbols->arena != arena) {
        return false;
    }
    context->arena = arena;
    context->types = types;
    context->structures = structures;
    context->symbols = symbols;
    return true;
}

static bool append_global(
    SemDeclarationContext* context,
    const Decl* declaration,
    SemSymbol* symbol
) {
    if (context->global_count == context->global_capacity) {
        void* memory = nullptr;
        std::size_t capacity = 0;
        if (!grow_array(context->arena, context->globals,
                context->global_count, context->global_capacity,
                sizeof(SemRegisteredGlobal), alignof(SemRegisteredGlobal),
                &memory, &capacity)) {
            return false;
        }
        context->globals = static_cast<SemRegisteredGlobal*>(memory);
        context->global_capacity = capacity;
    }
    context->globals[context->global_count++] =
        SemRegisteredGlobal{declaration, symbol};
    return true;
}

static bool append_function(
    SemDeclarationContext* context,
    const Decl* declaration,
    SemSymbol* symbol,
    SemRegisteredParameter* parameters,
    std::size_t parameter_count,
    SemType* return_type
) {
    if (context->function_count == context->function_capacity) {
        void* memory = nullptr;
        std::size_t capacity = 0;
        if (!grow_array(context->arena, context->functions,
                context->function_count, context->function_capacity,
                sizeof(SemRegisteredFunction), alignof(SemRegisteredFunction),
                &memory, &capacity)) {
            return false;
        }
        context->functions = static_cast<SemRegisteredFunction*>(memory);
        context->function_capacity = capacity;
    }
    context->functions[context->function_count++] = SemRegisteredFunction{
        declaration, symbol, parameters, parameter_count, return_type
    };
    return true;
}

static bool resolve_type(
    SemDeclarationContext* context,
    TypeNode* syntax,
    SemType** result,
    SemDeclarationError* error
) {
    SemTypeError type_error{};
    if (!sema_type_resolve(context->types, syntax, result, &type_error)) {
        set_declaration_error(error, SemDeclarationErrorKind::InvalidType,
            type_error.location, type_error.message);
        return false;
    }
    return true;
}

static bool register_global_variable(
    SemDeclarationContext* context,
    const Decl* declaration,
    SemDeclarationError* error
) {
    const VariableDeclData* variable = &declaration->data.variable;
    SemType* type = nullptr;
    if (!resolve_type(context, variable->type, &type, error)) {
        return false;
    }
    SemSymbol* symbol = nullptr;
    SemSymbolError symbol_error{};
    const bool mutable_value = variable->variable_kind == VariableKind::Let;
    if (!sema_symbol_declare(context->symbols, variable->name,
            SemSymbolKind::GlobalVariable, type, mutable_value,
            declaration->location, declaration, nullptr,
            &symbol, &symbol_error)) {
        set_declaration_error(error,
            symbol_error.kind == SemSymbolErrorKind::DuplicateDeclaration
                ? SemDeclarationErrorKind::DuplicateDeclaration
                : SemDeclarationErrorKind::AllocationFailure,
            symbol_error.location, symbol_error.message);
        return false;
    }
    if (!append_global(context, declaration, symbol)) {
        set_declaration_error(error, SemDeclarationErrorKind::AllocationFailure,
            declaration->location, "could not record global declaration");
        return false;
    }
    return true;
}

static bool register_function(
    SemDeclarationContext* context,
    const Decl* declaration,
    SemDeclarationError* error
) {
    const FunctionDeclData* function = &declaration->data.function;
    if (function->parameter_count != 0 && function->parameters == nullptr) {
        set_declaration_error(error, SemDeclarationErrorKind::InvalidArgument,
            declaration->location, "missing function parameter array");
        return false;
    }

    SemRegisteredParameter* parameters = nullptr;
    if (function->parameter_count != 0) {
        void* memory = nullptr;
        if (!arena_allocate_array(context->arena, function->parameter_count,
                sizeof(SemRegisteredParameter), alignof(SemRegisteredParameter),
                &memory) || memory == nullptr) {
            set_declaration_error(error, SemDeclarationErrorKind::AllocationFailure,
                declaration->location, "could not allocate function parameters");
            return false;
        }
        parameters = static_cast<SemRegisteredParameter*>(memory);
    }

    SemType** parameter_types = nullptr;
    if (function->parameter_count != 0) {
        void* memory = nullptr;
        if (!arena_allocate_array(context->arena, function->parameter_count,
                sizeof(SemType*), alignof(SemType*), &memory) || memory == nullptr) {
            set_declaration_error(error, SemDeclarationErrorKind::AllocationFailure,
                declaration->location, "could not allocate function parameter types");
            return false;
        }
        parameter_types = static_cast<SemType**>(memory);
    }

    for (std::size_t i = 0; i < function->parameter_count; ++i) {
        const Parameter& parameter = function->parameters[i];
        if (parameter.name.empty() || parameter.type == nullptr) {
            set_declaration_error(error, SemDeclarationErrorKind::InvalidParameter,
                parameter.location, "invalid function parameter");
            return false;
        }
        for (std::size_t j = 0; j < i; ++j) {
            if (parameter.name == function->parameters[j].name) {
                set_declaration_error(error, SemDeclarationErrorKind::InvalidParameter,
                    parameter.location, "duplicate function parameter name");
                return false;
            }
        }
        SemType* parameter_type = nullptr;
        if (!resolve_type(context, parameter.type, &parameter_type, error)) {
            return false;
        }
        parameters[i] = SemRegisteredParameter{
            parameter.name, parameter_type, parameter.location
        };
        parameter_types[i] = parameter_type;
    }

    SemType* return_type = nullptr;
    if (!resolve_type(context, function->return_type, &return_type, error)) {
        return false;
    }
    SemType* function_type = nullptr;
    if (!sema_type_make_function(context->arena,
            parameter_types, function->parameter_count,
            return_type, &function_type)) {
        set_declaration_error(error, SemDeclarationErrorKind::AllocationFailure,
            declaration->location, "could not construct function type");
        return false;
    }

    SemSymbol* symbol = nullptr;
    SemSymbolError symbol_error{};
    if (!sema_symbol_declare(context->symbols, function->name,
            SemSymbolKind::Function, function_type, false,
            declaration->location, declaration, nullptr,
            &symbol, &symbol_error)) {
        set_declaration_error(error,
            symbol_error.kind == SemSymbolErrorKind::DuplicateDeclaration
                ? SemDeclarationErrorKind::DuplicateDeclaration
                : SemDeclarationErrorKind::AllocationFailure,
            symbol_error.location, symbol_error.message);
        return false;
    }
    if (!append_function(context, declaration, symbol,
            parameters, function->parameter_count, return_type)) {
        set_declaration_error(error, SemDeclarationErrorKind::AllocationFailure,
            declaration->location, "could not record function declaration");
        return false;
    }
    return true;
}

bool sema_register_program(
    SemDeclarationContext* context,
    const Program* program,
    SemDeclarationError* error
) {
    if (context == nullptr || context->arena == nullptr || program == nullptr
        || (program->declaration_count != 0 && program->declarations == nullptr)) {
        set_declaration_error(error, SemDeclarationErrorKind::InvalidArgument,
            SourceLocation{}, "invalid program registration arguments");
        return false;
    }

    for (std::size_t i = 0; i < program->declaration_count; ++i) {
        const Decl* declaration = program->declarations[i];
        if (declaration == nullptr) {
            set_declaration_error(error, SemDeclarationErrorKind::InvalidArgument,
                SourceLocation{}, "program contains a null declaration");
            return false;
        }
        switch (declaration->kind) {
            case DeclKind::TypeAlias: {
                SemType* ignored = nullptr;
                SemTypeError type_error{};
                if (!sema_type_register_alias(context->types,
                        declaration->data.type_alias.name,
                        declaration->data.type_alias.target_type,
                        &ignored, &type_error)) {
                    set_declaration_error(error,
                        type_error.kind == SemTypeErrorKind::DuplicateTypeName
                            ? SemDeclarationErrorKind::DuplicateDeclaration
                            : SemDeclarationErrorKind::InvalidType,
                        type_error.location, type_error.message);
                    return false;
                }
                break;
            }
            case DeclKind::Struct: {
                SemType* ignored = nullptr;
                SemTypeError type_error{};
                if (!sema_type_register_struct(context->types,
                        declaration->data.structure.name,
                        &ignored, &type_error)) {
                    set_declaration_error(error,
                        type_error.kind == SemTypeErrorKind::DuplicateTypeName
                            ? SemDeclarationErrorKind::DuplicateDeclaration
                            : SemDeclarationErrorKind::InvalidType,
                        type_error.location, type_error.message);
                    return false;
                }
                SemStructError struct_error{};
                if (!sema_struct_define(context->structures,
                        &declaration->data.structure, &struct_error)) {
                    set_declaration_error(error,
                        struct_error.kind == SemStructErrorKind::DuplicateField
                            ? SemDeclarationErrorKind::InvalidType
                            : SemDeclarationErrorKind::InvalidType,
                        struct_error.location, struct_error.message);
                    return false;
                }
                break;
            }
            case DeclKind::Variable:
                if (!register_global_variable(context, declaration, error)) {
                    return false;
                }
                break;
            case DeclKind::Function:
                if (!register_function(context, declaration, error)) {
                    return false;
                }
                break;
        }
    }
    return true;
}

const SemRegisteredFunction* sema_registered_function(
    const SemDeclarationContext* context,
    const Decl* declaration
) {
    if (context == nullptr || declaration == nullptr) {
        return nullptr;
    }
    for (std::size_t i = 0; i < context->function_count; ++i) {
        if (context->functions[i].declaration == declaration) {
            return &context->functions[i];
        }
    }
    return nullptr;
}

const SemRegisteredGlobal* sema_registered_global(
    const SemDeclarationContext* context,
    const Decl* declaration
) {
    if (context == nullptr || declaration == nullptr) {
        return nullptr;
    }
    for (std::size_t i = 0; i < context->global_count; ++i) {
        if (context->globals[i].declaration == declaration) {
            return &context->globals[i];
        }
    }
    return nullptr;
}
