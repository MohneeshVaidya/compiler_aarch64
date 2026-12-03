#ifndef SEMA_TYPES_HPP
#define SEMA_TYPES_HPP

#include "ast.hpp"

#include <cstddef>
#include <cstdint>

struct Arena;

enum class SemTypeKind : std::uint8_t {
    Primitive,
    Pointer,
    Function,
    Struct
};

struct SemType;

struct SemPointerTypeData {
    SemType* pointee;
};

struct SemFunctionTypeData {
    SemType** parameter_types;
    std::size_t parameter_count;
    SemType* return_type;
};

struct SemStructTypeData {
    std::uint32_t id;
};

union SemTypeData {
    PrimitiveType primitive;
    SemPointerTypeData pointer;
    SemFunctionTypeData function;
    SemStructTypeData structure;

    SemTypeData() : primitive(PrimitiveType::I8) {}
};

struct SemType {
    SemTypeKind kind;
    SemTypeData data;
};

[[nodiscard]] bool sema_type_make_primitive(
    Arena* arena,
    PrimitiveType primitive,
    SemType** result
);

[[nodiscard]] bool sema_type_make_pointer(
    Arena* arena,
    SemType* pointee,
    SemType** result
);

[[nodiscard]] bool sema_type_make_function(
    Arena* arena,
    SemType* const* parameter_types,
    std::size_t parameter_count,
    SemType* return_type,
    SemType** result
);

[[nodiscard]] bool sema_type_make_struct(
    Arena* arena,
    std::uint32_t structure_id,
    SemType** result
);

[[nodiscard]] bool sema_type_equal(
    const SemType* left,
    const SemType* right
);

[[nodiscard]] bool sema_type_is_integer(const SemType* type);
[[nodiscard]] bool sema_type_is_signed_integer(const SemType* type);
[[nodiscard]] bool sema_type_is_unsigned_integer(const SemType* type);
[[nodiscard]] bool sema_type_is_pointer(const SemType* type);

#endif
