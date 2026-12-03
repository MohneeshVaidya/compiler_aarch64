#include "sema_aliases.hpp"

#include "arena.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string_view>

static void set_type_error(
    SemTypeError* error,
    SemTypeErrorKind kind,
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

static bool ensure_entry_capacity(SemTypeContext* context) {
    if (context->entry_count < context->entry_capacity) {
        return true;
    }

    std::size_t new_capacity = context->entry_capacity == 0
        ? 8
        : context->entry_capacity * 2;

    if (new_capacity < context->entry_capacity
        || new_capacity > std::numeric_limits<std::size_t>::max()
            / sizeof(SemTypeNameEntry)) {
        return false;
    }

    void* memory = nullptr;
    if (!arena_allocate_array(
            context->arena,
            new_capacity,
            sizeof(SemTypeNameEntry),
            alignof(SemTypeNameEntry),
            &memory
        ) || memory == nullptr) {
        return false;
    }

    SemTypeNameEntry* new_entries = static_cast<SemTypeNameEntry*>(memory);
    for (std::size_t i = 0; i < context->entry_count; ++i) {
        new_entries[i] = context->entries[i];
    }

    context->entries = new_entries;
    context->entry_capacity = new_capacity;
    return true;
}

static SemTypeNameEntry* find_mutable_entry(
    SemTypeContext* context,
    std::string_view name
) {
    if (context == nullptr) {
        return nullptr;
    }

    for (std::size_t i = 0; i < context->entry_count; ++i) {
        if (context->entries[i].name == name) {
            return &context->entries[i];
        }
    }

    return nullptr;
}

const SemTypeNameEntry* sema_type_lookup_name(
    const SemTypeContext* context,
    std::string_view name
) {
    if (context == nullptr) {
        return nullptr;
    }

    for (std::size_t i = 0; i < context->entry_count; ++i) {
        if (context->entries[i].name == name) {
            return &context->entries[i];
        }
    }

    return nullptr;
}

static bool append_entry(
    SemTypeContext* context,
    std::string_view name,
    SemTypeNameKind kind,
    TypeNode* alias_target,
    SemTypeNameEntry** result,
    SemTypeError* error
) {
    if (result == nullptr) {
        set_type_error(
            error,
            SemTypeErrorKind::InvalidArgument,
            SourceLocation{},
            "missing type-name entry output"
        );
        return false;
    }

    *result = nullptr;

    if (context == nullptr || context->arena == nullptr || name.empty()) {
        set_type_error(
            error,
            SemTypeErrorKind::InvalidArgument,
            SourceLocation{},
            "invalid type-name registration arguments"
        );
        return false;
    }

    if (find_mutable_entry(context, name) != nullptr) {
        set_type_error(
            error,
            SemTypeErrorKind::DuplicateTypeName,
            SourceLocation{},
            "type name is already declared"
        );
        return false;
    }

    if (!ensure_entry_capacity(context)) {
        set_type_error(
            error,
            SemTypeErrorKind::AllocationFailure,
            SourceLocation{},
            "could not allocate type-name table"
        );
        return false;
    }

    SemTypeNameEntry* entry = &context->entries[context->entry_count];
    entry->name = name;
    entry->kind = kind;
    entry->state = SemTypeAliasState::Resolving;
    entry->alias_target = alias_target;
    entry->type = nullptr;
    ++context->entry_count;

    *result = entry;
    return true;
}

bool sema_type_context_init(SemTypeContext* context, Arena* arena) {
    if (context == nullptr) {
        return false;
    }

    *context = SemTypeContext{};
    if (arena == nullptr) {
        return false;
    }

    context->arena = arena;
    context->next_struct_id = 1;
    return true;
}

bool sema_type_register_struct(
    SemTypeContext* context,
    std::string_view name,
    SemType** result,
    SemTypeError* error
) {
    if (result == nullptr) {
        set_type_error(error, SemTypeErrorKind::InvalidArgument,
            SourceLocation{}, "missing structure type output");
        return false;
    }
    *result = nullptr;

    if (context == nullptr || context->next_struct_id == 0
        || context->next_struct_id == std::numeric_limits<std::uint32_t>::max()) {
        set_type_error(error, SemTypeErrorKind::InvalidArgument,
            SourceLocation{}, "invalid structure type registration");
        return false;
    }

    SemTypeNameEntry* entry = nullptr;
    if (!append_entry(context, name, SemTypeNameKind::Struct, nullptr,
            &entry, error)) {
        return false;
    }

    SemType* structure_type = nullptr;
    if (!sema_type_make_struct(context->arena, context->next_struct_id,
            &structure_type)) {
        --context->entry_count;
        set_type_error(error, SemTypeErrorKind::AllocationFailure,
            SourceLocation{}, "could not allocate structure semantic type");
        return false;
    }

    ++context->next_struct_id;
    entry->type = structure_type;
    entry->state = SemTypeAliasState::Resolved;
    *result = structure_type;
    return true;
}

bool sema_type_resolve(
    SemTypeContext* context,
    TypeNode* syntax_type,
    SemType** result,
    SemTypeError* error
) {
    if (result == nullptr) {
        set_type_error(error, SemTypeErrorKind::InvalidArgument,
            syntax_type == nullptr ? SourceLocation{} : syntax_type->location,
            "missing semantic type output");
        return false;
    }
    *result = nullptr;

    if (context == nullptr || context->arena == nullptr || syntax_type == nullptr) {
        set_type_error(error, SemTypeErrorKind::InvalidArgument,
            syntax_type == nullptr ? SourceLocation{} : syntax_type->location,
            "invalid type resolution arguments");
        return false;
    }

    switch (syntax_type->kind) {
        case TypeKind::Primitive:
            if (!sema_type_make_primitive(context->arena,
                    syntax_type->data.primitive, result)) {
                set_type_error(error, SemTypeErrorKind::AllocationFailure,
                    syntax_type->location, "could not allocate primitive semantic type");
                return false;
            }
            return true;

        case TypeKind::Pointer: {
            SemType* pointee = nullptr;
            if (!sema_type_resolve(context,
                    syntax_type->data.pointer.pointee, &pointee, error)) {
                return false;
            }
            if (!sema_type_make_pointer(context->arena, pointee, result)) {
                set_type_error(error, SemTypeErrorKind::AllocationFailure,
                    syntax_type->location, "could not allocate pointer semantic type");
                return false;
            }
            return true;
        }

        case TypeKind::Function: {
            const FunctionTypeData& function = syntax_type->data.function;
            if (function.return_type == nullptr
                || (function.parameter_count != 0
                    && function.parameter_types == nullptr)) {
                set_type_error(error, SemTypeErrorKind::InvalidArgument,
                    syntax_type->location, "malformed function type syntax");
                return false;
            }

            SemType** parameter_types = nullptr;
            if (function.parameter_count != 0) {
                void* memory = nullptr;
                if (!arena_allocate_array(context->arena,
                        function.parameter_count, sizeof(SemType*),
                        alignof(SemType*), &memory) || memory == nullptr) {
                    set_type_error(error, SemTypeErrorKind::AllocationFailure,
                        syntax_type->location, "could not allocate function parameter types");
                    return false;
                }
                parameter_types = static_cast<SemType**>(memory);
            }

            for (std::size_t i = 0; i < function.parameter_count; ++i) {
                if (!sema_type_resolve(context, function.parameter_types[i],
                        &parameter_types[i], error)) {
                    return false;
                }
            }

            SemType* return_type = nullptr;
            if (!sema_type_resolve(context, function.return_type,
                    &return_type, error)) {
                return false;
            }

            if (!sema_type_make_function(context->arena, parameter_types,
                    function.parameter_count, return_type, result)) {
                set_type_error(error, SemTypeErrorKind::AllocationFailure,
                    syntax_type->location, "could not allocate function semantic type");
                return false;
            }
            return true;
        }

        case TypeKind::Named: {
            const std::string_view name = syntax_type->data.named.name;
            SemTypeNameEntry* entry = find_mutable_entry(context, name);
            if (entry == nullptr) {
                set_type_error(error, SemTypeErrorKind::UnknownTypeName,
                    syntax_type->location, "type name has not been declared");
                return false;
            }

            if (entry->kind == SemTypeNameKind::Alias
                && entry->state == SemTypeAliasState::Resolving) {
                set_type_error(error, SemTypeErrorKind::CircularTypeAlias,
                    syntax_type->location, "circular type alias");
                return false;
            }

            if (entry->type == nullptr) {
                set_type_error(error, SemTypeErrorKind::InvalidArgument,
                    syntax_type->location, "type name has no resolved semantic type");
                return false;
            }

            *result = entry->type;
            return true;
        }
    }

    set_type_error(error, SemTypeErrorKind::InvalidArgument,
        syntax_type->location, "unknown syntax type kind");
    return false;
}

bool sema_type_register_alias(
    SemTypeContext* context,
    std::string_view name,
    TypeNode* target,
    SemType** result,
    SemTypeError* error
) {
    if (result == nullptr) {
        set_type_error(error, SemTypeErrorKind::InvalidArgument,
            target == nullptr ? SourceLocation{} : target->location,
            "missing alias semantic type output");
        return false;
    }
    *result = nullptr;

    if (target == nullptr) {
        set_type_error(error, SemTypeErrorKind::InvalidArgument,
            SourceLocation{}, "alias target type is missing");
        return false;
    }

    SemTypeNameEntry* entry = nullptr;
    if (!append_entry(context, name, SemTypeNameKind::Alias, target,
            &entry, error)) {
        return false;
    }

    SemType* resolved_type = nullptr;
    if (!sema_type_resolve(context, target, &resolved_type, error)) {
        --context->entry_count;
        return false;
    }

    entry->type = resolved_type;
    entry->state = SemTypeAliasState::Resolved;
    *result = resolved_type;
    return true;
}
