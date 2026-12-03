#include "program_entry.hpp"

static void set_entry_error(
    ProgramEntryError* error,
    ProgramEntryErrorKind kind,
    SourceLocation location,
    std::string_view message
) {
    if (error == nullptr) return;
    error->kind = kind;
    error->location = location;
    error->message = message;
}

bool program_entry_validate(
    const Program* program,
    const SemDeclarationContext* declarations,
    ProgramEntryError* error
) {
    if (error != nullptr) *error = ProgramEntryError{};
    if (program == nullptr || declarations == nullptr
        || (program->declaration_count != 0U && program->declarations == nullptr)
        || (declarations->function_count != 0U && declarations->functions == nullptr)) {
        set_entry_error(error, ProgramEntryErrorKind::InvalidArgument,
            SourceLocation{}, "invalid program-entry validation context");
        return false;
    }

    const SemRegisteredFunction* entry = nullptr;
    bool entry_is_in_program = false;
    for (std::size_t i = 0U; i < declarations->function_count; ++i) {
        const SemRegisteredFunction& function = declarations->functions[i];
        if (function.declaration == nullptr
            || function.declaration->kind != DeclKind::Function) {
            set_entry_error(error, ProgramEntryErrorKind::InvalidArgument,
                SourceLocation{}, "registered function has an invalid declaration");
            return false;
        }
        if (function.declaration->data.function.name == "main") {
            entry = &function;
            for (std::size_t j = 0U; j < program->declaration_count; ++j) {
                if (program->declarations[j] == function.declaration) {
                    entry_is_in_program = true;
                    break;
                }
            }
            break;
        }
    }

    if (entry == nullptr || !entry_is_in_program) {
        set_entry_error(error, ProgramEntryErrorKind::MissingEntryPoint,
            SourceLocation{}, "executable program must define fn main() -> i32 or void");
        return false;
    }

    const Decl* declaration = entry->declaration;
    if (entry->parameter_count != 0U
        || declaration->data.function.parameter_count != 0U) {
        set_entry_error(error, ProgramEntryErrorKind::EntryPointHasParameters,
            declaration->location, "entry function main must not have parameters");
        return false;
    }

    if (declaration->data.function.body == nullptr) {
        set_entry_error(error, ProgramEntryErrorKind::EntryPointHasNoDefinition,
            declaration->location, "entry function main must have a definition");
        return false;
    }

    if (entry->return_type == nullptr
        || entry->return_type->kind != SemTypeKind::Primitive
        || (entry->return_type->data.primitive != PrimitiveType::I32
            && entry->return_type->data.primitive != PrimitiveType::Void)) {
        set_entry_error(error, ProgramEntryErrorKind::InvalidEntryPointReturnType,
            declaration->location, "entry function main must return i32 or void");
        return false;
    }

    return true;
}
