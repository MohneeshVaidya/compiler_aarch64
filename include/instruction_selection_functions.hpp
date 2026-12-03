#ifndef INSTRUCTION_SELECTION_FUNCTIONS_HPP
#define INSTRUCTION_SELECTION_FUNCTIONS_HPP

#include "instruction_selection_control_flow.hpp"

#include <cstddef>
#include <cstdint>

enum class InstructionSelectionFunctionErrorKind : std::uint8_t {
    None,
    InvalidArgument,
    MissingRegistration,
    InvalidSignature,
    DuplicateFunction,
    ParameterMismatch,
    MachineIRFailure,
    BodySelectionFailure
};

struct InstructionSelectionFunctionError {
    InstructionSelectionFunctionErrorKind kind;
    SourceLocation location;
    std::string_view message;
};

struct InstructionSelectionFunctionContext {
    Arena* arena;
    InstructionSelectionContext* selection;
    InstructionSelectionExpressionContext* expressions;
    InstructionSelectionMemoryContext* memory;
    InstructionSelectionStatementContext* statements;
    SemDeclarationContext* declarations;
    SemResolutionContext* resolution;
    const Program* program;
    bool prepared;
    InstructionSelectionFunctionError error;
};

[[nodiscard]] bool instruction_selection_function_init(
    InstructionSelectionFunctionContext* context,
    Arena* arena,
    InstructionSelectionStatementContext* statements
);

[[nodiscard]] bool instruction_selection_prepare_functions(
    InstructionSelectionFunctionContext* context,
    const Program* program
);

[[nodiscard]] bool instruction_selection_select_program_functions(
    InstructionSelectionFunctionContext* context,
    const Program* program
);

[[nodiscard]] const InstructionSelectionFunctionError*
instruction_selection_function_error(
    const InstructionSelectionFunctionContext* context
);

#endif
