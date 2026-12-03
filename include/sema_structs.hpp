#ifndef SEMA_STRUCTS_HPP
#define SEMA_STRUCTS_HPP

#include "sema_aliases.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

struct SemStructField {
    std::string_view name;
    SemType* type;
    std::size_t offset;
};

struct SemStructLayout {
    SemType* type;
    SemStructField* fields;
    std::size_t field_count;
    std::size_t size;
    std::size_t alignment;
    bool defined;
    bool resolving;
};

struct SemStructContext {
    SemTypeContext* types;
    SemStructLayout* layouts;
    std::size_t layout_count;
    std::size_t layout_capacity;
};

enum class SemStructErrorKind : std::uint8_t {
    None,
    InvalidArgument,
    UnknownStructure,
    DuplicateField,
    InvalidFieldType,
    RecursiveValueType,
    LayoutOverflow,
    AllocationFailure
};

struct SemStructError {
    SemStructErrorKind kind;
    SourceLocation location;
    std::string_view message;
};

[[nodiscard]] bool sema_struct_context_init(
    SemStructContext* context,
    SemTypeContext* types
);

[[nodiscard]] bool sema_struct_define(
    SemStructContext* context,
    const StructDeclData* declaration,
    SemStructError* error
);

[[nodiscard]] const SemStructLayout* sema_struct_lookup(
    const SemStructContext* context,
    const SemType* type
);

[[nodiscard]] const SemStructField* sema_struct_lookup_field(
    const SemStructContext* context,
    const SemType* type,
    std::string_view field_name
);

[[nodiscard]] bool sema_struct_get_layout(
    SemStructContext* context,
    SemType* type,
    std::size_t* size,
    std::size_t* alignment,
    SemStructError* error
);

#endif
