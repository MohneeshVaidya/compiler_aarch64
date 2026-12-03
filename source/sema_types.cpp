#include "sema_types.hpp"
#include "arena.hpp"

#include <cstddef>

static bool allocate_sem_type(Arena* arena, SemType** result) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (arena == nullptr) {
        return false;
    }

    void* memory = nullptr;
    if (!arena_allocate(arena, sizeof(SemType), alignof(SemType), &memory)) {
        return false;
    }

    if (memory == nullptr) {
        return false;
    }

    *result = static_cast<SemType*>(memory);
    **result = SemType{};
    return true;
}

static bool is_signed_primitive(PrimitiveType primitive) {
    return primitive == PrimitiveType::I8
        || primitive == PrimitiveType::I16
        || primitive == PrimitiveType::I32
        || primitive == PrimitiveType::I64;
}

static bool is_unsigned_primitive(PrimitiveType primitive) {
    return primitive == PrimitiveType::U8
        || primitive == PrimitiveType::U16
        || primitive == PrimitiveType::U32
        || primitive == PrimitiveType::U64;
}

bool sema_type_make_primitive(
    Arena* arena,
    PrimitiveType primitive,
    SemType** result
) {
    if (!allocate_sem_type(arena, result)) {
        return false;
    }

    (*result)->kind = SemTypeKind::Primitive;
    (*result)->data.primitive = primitive;
    return true;
}

bool sema_type_make_pointer(
    Arena* arena,
    SemType* pointee,
    SemType** result
) {
    if (pointee == nullptr || !allocate_sem_type(arena, result)) {
        if (result != nullptr) {
            *result = nullptr;
        }
        return false;
    }

    (*result)->kind = SemTypeKind::Pointer;
    (*result)->data.pointer.pointee = pointee;
    return true;
}

bool sema_type_make_function(
    Arena* arena,
    SemType* const* parameter_types,
    std::size_t parameter_count,
    SemType* return_type,
    SemType** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (arena == nullptr || return_type == nullptr
        || (parameter_count != 0 && parameter_types == nullptr)) {
        return false;
    }

    for (std::size_t i = 0; i < parameter_count; ++i) {
        if (parameter_types[i] == nullptr) {
            return false;
        }
    }

    SemType** copied_parameters = nullptr;
    if (parameter_count != 0) {
        void* memory = nullptr;
        if (!arena_allocate_array(
                arena,
                parameter_count,
                sizeof(SemType*),
                alignof(SemType*),
                &memory
            )) {
            return false;
        }

        if (memory == nullptr) {
            return false;
        }

        copied_parameters = static_cast<SemType**>(memory);
        for (std::size_t i = 0; i < parameter_count; ++i) {
            copied_parameters[i] = parameter_types[i];
        }
    }

    if (!allocate_sem_type(arena, result)) {
        return false;
    }

    (*result)->kind = SemTypeKind::Function;
    (*result)->data.function.parameter_types = copied_parameters;
    (*result)->data.function.parameter_count = parameter_count;
    (*result)->data.function.return_type = return_type;
    return true;
}

bool sema_type_make_struct(
    Arena* arena,
    std::uint32_t structure_id,
    SemType** result
) {
    if (!allocate_sem_type(arena, result)) {
        return false;
    }

    (*result)->kind = SemTypeKind::Struct;
    (*result)->data.structure.id = structure_id;
    return true;
}

bool sema_type_equal(const SemType* left, const SemType* right) {
    if (left == right) {
        return left != nullptr;
    }

    if (left == nullptr || right == nullptr || left->kind != right->kind) {
        return false;
    }

    switch (left->kind) {
        case SemTypeKind::Primitive:
            return left->data.primitive == right->data.primitive;

        case SemTypeKind::Pointer:
            return sema_type_equal(
                left->data.pointer.pointee,
                right->data.pointer.pointee
            );

        case SemTypeKind::Function: {
            const SemFunctionTypeData& left_function = left->data.function;
            const SemFunctionTypeData& right_function = right->data.function;

            if (left_function.parameter_count != right_function.parameter_count
                || !sema_type_equal(
                    left_function.return_type,
                    right_function.return_type
                )) {
                return false;
            }

            for (std::size_t i = 0; i < left_function.parameter_count; ++i) {
                if (!sema_type_equal(
                        left_function.parameter_types[i],
                        right_function.parameter_types[i]
                    )) {
                    return false;
                }
            }

            return true;
        }

        case SemTypeKind::Struct:
            return left->data.structure.id == right->data.structure.id;
    }

    return false;
}

bool sema_type_is_integer(const SemType* type) {
    if (type == nullptr || type->kind != SemTypeKind::Primitive) {
        return false;
    }

    return is_signed_primitive(type->data.primitive)
        || is_unsigned_primitive(type->data.primitive);
}

bool sema_type_is_signed_integer(const SemType* type) {
    return type != nullptr
        && type->kind == SemTypeKind::Primitive
        && is_signed_primitive(type->data.primitive);
}

bool sema_type_is_unsigned_integer(const SemType* type) {
    return type != nullptr
        && type->kind == SemTypeKind::Primitive
        && is_unsigned_primitive(type->data.primitive);
}

bool sema_type_is_pointer(const SemType* type) {
    return type != nullptr && type->kind == SemTypeKind::Pointer;
}
