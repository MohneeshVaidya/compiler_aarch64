#ifndef SEMA_ALIASES_HPP
#define SEMA_ALIASES_HPP

#include "ast.hpp"
#include "sema_types.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

struct Arena;

enum class SemTypeNameKind : std::uint8_t {
    Alias,
    Struct
};

enum class SemTypeAliasState : std::uint8_t {
    Resolving,
    Resolved
};

struct SemTypeNameEntry {
    std::string_view name;
    SemTypeNameKind kind;
    SemTypeAliasState state;
    TypeNode* alias_target;
    SemType* type;
};

struct SemTypeContext {
    Arena* arena;
    SemTypeNameEntry* entries;
    std::size_t entry_count;
    std::size_t entry_capacity;
    std::uint32_t next_struct_id;
};

enum class SemTypeErrorKind : std::uint8_t {
    None,
    InvalidArgument,
    DuplicateTypeName,
    UnknownTypeName,
    CircularTypeAlias,
    AllocationFailure
};

struct SemTypeError {
    SemTypeErrorKind kind;
    SourceLocation location;
    std::string_view message;
};

[[nodiscard]] bool sema_type_context_init(
    SemTypeContext* context,
    Arena* arena
);

[[nodiscard]] bool sema_type_register_struct(
    SemTypeContext* context,
    std::string_view name,
    SemType** result,
    SemTypeError* error
);

[[nodiscard]] bool sema_type_register_alias(
    SemTypeContext* context,
    std::string_view name,
    TypeNode* target,
    SemType** result,
    SemTypeError* error
);

[[nodiscard]] bool sema_type_resolve(
    SemTypeContext* context,
    TypeNode* syntax_type,
    SemType** result,
    SemTypeError* error
);

[[nodiscard]] const SemTypeNameEntry* sema_type_lookup_name(
    const SemTypeContext* context,
    std::string_view name
);

#endif
