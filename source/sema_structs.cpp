#include "sema_structs.hpp"

#include "arena.hpp"

#include <cstddef>
#include <limits>
#include <string_view>

static void set_struct_error(
    SemStructError* error,
    SemStructErrorKind kind,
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

static bool align_up(
    std::size_t value,
    std::size_t alignment,
    std::size_t* result
) {
    if (result == nullptr || alignment == 0) {
        return false;
    }
    const std::size_t remainder = value % alignment;
    const std::size_t padding = remainder == 0 ? 0 : alignment - remainder;
    if (value > std::numeric_limits<std::size_t>::max() - padding) {
        return false;
    }
    *result = value + padding;
    return true;
}

static SemStructLayout* find_layout(
    SemStructContext* context,
    const SemType* type
) {
    if (context == nullptr || type == nullptr) {
        return nullptr;
    }
    for (std::size_t i = 0; i < context->layout_count; ++i) {
        if (context->layouts[i].type == type) {
            return &context->layouts[i];
        }
    }
    return nullptr;
}

static bool ensure_layout_capacity(SemStructContext* context) {
    if (context->layout_count < context->layout_capacity) {
        return true;
    }
    const std::size_t capacity = context->layout_capacity == 0
        ? 8 : context->layout_capacity * 2;
    if (capacity < context->layout_capacity
        || capacity > std::numeric_limits<std::size_t>::max()
            / sizeof(SemStructLayout)) {
        return false;
    }
    void* memory = nullptr;
    if (!arena_allocate_array(context->types->arena, capacity,
            sizeof(SemStructLayout), alignof(SemStructLayout), &memory)
        || memory == nullptr) {
        return false;
    }
    auto* layouts = static_cast<SemStructLayout*>(memory);
    for (std::size_t i = 0; i < context->layout_count; ++i) {
        layouts[i] = context->layouts[i];
    }
    context->layouts = layouts;
    context->layout_capacity = capacity;
    return true;
}

bool sema_struct_context_init(
    SemStructContext* context,
    SemTypeContext* types
) {
    if (context == nullptr) {
        return false;
    }
    *context = SemStructContext{};
    if (types == nullptr || types->arena == nullptr) {
        return false;
    }
    context->types = types;
    return true;
}

const SemStructLayout* sema_struct_lookup(
    const SemStructContext* context,
    const SemType* type
) {
    if (context == nullptr || type == nullptr) {
        return nullptr;
    }
    for (std::size_t i = 0; i < context->layout_count; ++i) {
        if (context->layouts[i].type == type) {
            return &context->layouts[i];
        }
    }
    return nullptr;
}

const SemStructField* sema_struct_lookup_field(
    const SemStructContext* context,
    const SemType* type,
    std::string_view field_name
) {
    const SemStructLayout* layout = sema_struct_lookup(context, type);
    if (layout == nullptr || !layout->defined) {
        return nullptr;
    }
    for (std::size_t i = 0; i < layout->field_count; ++i) {
        if (layout->fields[i].name == field_name) {
            return &layout->fields[i];
        }
    }
    return nullptr;
}

static bool type_layout(
    SemStructContext* context,
    SemType* type,
    std::size_t* size,
    std::size_t* alignment,
    SemStructError* error
) {
    if (type == nullptr || size == nullptr || alignment == nullptr) {
        set_struct_error(error, SemStructErrorKind::InvalidArgument,
            SourceLocation{}, "invalid field type layout arguments");
        return false;
    }
    if (type->kind == SemTypeKind::Pointer) {
        *size = 8;
        *alignment = 8;
        return true;
    }
    if (type->kind == SemTypeKind::Function) {
        set_struct_error(error, SemStructErrorKind::InvalidFieldType,
            SourceLocation{}, "function types cannot be structure fields by value");
        return false;
    }
    if (type->kind == SemTypeKind::Struct) {
        return sema_struct_get_layout(context, type, size, alignment, error);
    }

    switch (type->data.primitive) {
        case PrimitiveType::I8:
        case PrimitiveType::U8:
        case PrimitiveType::Bool:
            *size = 1; *alignment = 1; return true;
        case PrimitiveType::I16:
        case PrimitiveType::U16:
            *size = 2; *alignment = 2; return true;
        case PrimitiveType::I32:
        case PrimitiveType::U32:
            *size = 4; *alignment = 4; return true;
        case PrimitiveType::I64:
        case PrimitiveType::U64:
            *size = 8; *alignment = 8; return true;
        case PrimitiveType::Void:
            set_struct_error(error, SemStructErrorKind::InvalidFieldType,
                SourceLocation{}, "void cannot be a structure field type");
            return false;
    }
    set_struct_error(error, SemStructErrorKind::InvalidFieldType,
        SourceLocation{}, "unknown primitive field type");
    return false;
}

bool sema_struct_get_layout(
    SemStructContext* context,
    SemType* type,
    std::size_t* size,
    std::size_t* alignment,
    SemStructError* error
) {
    if (size == nullptr || alignment == nullptr) {
        set_struct_error(error, SemStructErrorKind::InvalidArgument,
            SourceLocation{}, "missing structure layout output");
        return false;
    }
    *size = 0;
    *alignment = 0;
    if (context == nullptr || type == nullptr || type->kind != SemTypeKind::Struct) {
        set_struct_error(error, SemStructErrorKind::InvalidArgument,
            SourceLocation{}, "invalid structure layout request");
        return false;
    }
    SemStructLayout* layout = find_layout(context, type);
    if (layout == nullptr || !layout->defined) {
        set_struct_error(error, SemStructErrorKind::UnknownStructure,
            SourceLocation{}, "structure has no field definition");
        return false;
    }
    if (layout->resolving) {
        set_struct_error(error, SemStructErrorKind::RecursiveValueType,
            SourceLocation{}, "structure contains an infinitely sized value field");
        return false;
    }
    if (layout->size != 0 || layout->field_count == 0) {
        *size = layout->size;
        *alignment = layout->alignment;
        return true;
    }

    layout->resolving = true;
    std::size_t offset = 0;
    std::size_t max_alignment = 1;
    for (std::size_t i = 0; i < layout->field_count; ++i) {
        std::size_t field_size = 0;
        std::size_t field_alignment = 0;
        if (!type_layout(context, layout->fields[i].type,
                &field_size, &field_alignment, error)) {
            layout->resolving = false;
            return false;
        }
        std::size_t field_offset = 0;
        if (!align_up(offset, field_alignment, &field_offset)
            || field_offset > std::numeric_limits<std::size_t>::max() - field_size) {
            layout->resolving = false;
            set_struct_error(error, SemStructErrorKind::LayoutOverflow,
                SourceLocation{}, "structure layout size overflow");
            return false;
        }
        layout->fields[i].offset = field_offset;
        offset = field_offset + field_size;
        if (field_alignment > max_alignment) {
            max_alignment = field_alignment;
        }
    }
    std::size_t final_size = 0;
    if (!align_up(offset, max_alignment, &final_size)) {
        layout->resolving = false;
        set_struct_error(error, SemStructErrorKind::LayoutOverflow,
            SourceLocation{}, "structure final alignment overflow");
        return false;
    }
    layout->size = final_size;
    layout->alignment = max_alignment;
    layout->resolving = false;
    *size = final_size;
    *alignment = max_alignment;
    return true;
}

bool sema_struct_define(
    SemStructContext* context,
    const StructDeclData* declaration,
    SemStructError* error
) {
    if (context == nullptr || context->types == nullptr
        || declaration == nullptr || declaration->name.empty()
        || (declaration->field_count != 0 && declaration->fields == nullptr)) {
        set_struct_error(error, SemStructErrorKind::InvalidArgument,
            SourceLocation{}, "invalid structure definition arguments");
        return false;
    }

    const SemTypeNameEntry* name_entry =
        sema_type_lookup_name(context->types, declaration->name);
    if (name_entry == nullptr || name_entry->kind != SemTypeNameKind::Struct
        || name_entry->type == nullptr) {
        set_struct_error(error, SemStructErrorKind::UnknownStructure,
            SourceLocation{}, "structure name has not been registered");
        return false;
    }
    if (find_layout(context, name_entry->type) != nullptr) {
        set_struct_error(error, SemStructErrorKind::InvalidArgument,
            SourceLocation{}, "structure definition already registered");
        return false;
    }

    for (std::size_t i = 0; i < declaration->field_count; ++i) {
        if (declaration->fields[i].name.empty()
            || declaration->fields[i].type == nullptr) {
            set_struct_error(error, SemStructErrorKind::InvalidArgument,
                declaration->fields[i].location, "invalid structure field declaration");
            return false;
        }
        for (std::size_t j = 0; j < i; ++j) {
            if (declaration->fields[i].name == declaration->fields[j].name) {
                set_struct_error(error, SemStructErrorKind::DuplicateField,
                    declaration->fields[i].location, "duplicate structure field name");
                return false;
            }
        }
    }

    SemStructField* fields = nullptr;
    if (declaration->field_count != 0) {
        void* memory = nullptr;
        if (!arena_allocate_array(context->types->arena,
                declaration->field_count, sizeof(SemStructField),
                alignof(SemStructField), &memory) || memory == nullptr) {
            set_struct_error(error, SemStructErrorKind::AllocationFailure,
                SourceLocation{}, "could not allocate structure fields");
            return false;
        }
        fields = static_cast<SemStructField*>(memory);
        for (std::size_t i = 0; i < declaration->field_count; ++i) {
            SemType* field_type = nullptr;
            SemTypeError type_error{};
            if (!sema_type_resolve(context->types, declaration->fields[i].type,
                    &field_type, &type_error)) {
                set_struct_error(error, SemStructErrorKind::InvalidFieldType,
                    declaration->fields[i].location, type_error.message);
                return false;
            }
            fields[i] = SemStructField{
                declaration->fields[i].name, field_type, 0
            };
        }
    }

    if (!ensure_layout_capacity(context)) {
        set_struct_error(error, SemStructErrorKind::AllocationFailure,
            SourceLocation{}, "could not allocate structure layout table");
        return false;
    }
    SemStructLayout* layout = &context->layouts[context->layout_count];
    *layout = SemStructLayout{
        name_entry->type, fields, declaration->field_count, 0, 1, true, false
    };
    ++context->layout_count;
    return true;
}
