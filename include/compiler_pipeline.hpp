#ifndef COMPILER_PIPELINE_HPP
#define COMPILER_PIPELINE_HPP

#include <cstdint>
#include <cstdio>
#include <string_view>

enum class CompilerPipelineStage : std::uint8_t {
    None,
    InvalidArgument,
    Lexing,
    Parsing,
    SemanticInitialization,
    DeclarationAnalysis,
    NameResolution,
    TypeAnalysis,
    ControlFlowValidation,
    SemanticVerification,
    InstructionSelection,
    MachineIRVerification,
    RegisterAllocation,
    PhysicalRegisterApplication,
    AssemblyEmission
};

struct CompilerPipelineError {
    CompilerPipelineStage stage;
    std::uint32_t line;
    std::uint32_t column;
    std::string_view message;
};

// Compiles one source-language translation unit to restricted AArch64
// assembly. The caller owns output. The output is flushed before success.
// The source buffer must remain valid for the duration of this call.
[[nodiscard]] bool compiler_compile_source_to_assembly(
    std::string_view source,
    FILE* output,
    CompilerPipelineError* error
);

#endif
