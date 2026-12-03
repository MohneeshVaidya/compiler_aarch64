#ifndef PROGRAM_ENTRY_HPP
#define PROGRAM_ENTRY_HPP

#include "sema_declarations.hpp"

#include <cstdint>
#include <string_view>

enum class ProgramEntryErrorKind : std::uint8_t {
    None,
    InvalidArgument,
    MissingEntryPoint,
    EntryPointHasParameters,
    InvalidEntryPointReturnType,
    EntryPointHasNoDefinition
};

struct ProgramEntryError {
    ProgramEntryErrorKind kind;
    SourceLocation location;
    std::string_view message;
};

[[nodiscard]] bool program_entry_validate(
    const Program* program,
    const SemDeclarationContext* declarations,
    ProgramEntryError* error
);

#endif
