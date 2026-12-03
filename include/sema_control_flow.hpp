#ifndef SEMA_CONTROL_FLOW_HPP
#define SEMA_CONTROL_FLOW_HPP

#include "sema_declarations.hpp"

#include <cstdint>
#include <string_view>

enum class SemControlFlowErrorKind : std::uint8_t {
    None,
    InvalidArgument,
    ConstRequiresInitializer,
    BreakOutsideLoop,
    ContinueOutsideLoop,
    ReturnOutsideFunction,
    VoidFunctionReturnsValue,
    NonVoidFunctionMissingReturn,
    AllocationFailure
};

struct SemControlFlowError {
    SemControlFlowErrorKind kind;
    SourceLocation location;
    std::string_view message;
};

[[nodiscard]] bool sema_validate_control_flow(
    SemDeclarationContext* declarations,
    const Program* program,
    SemControlFlowError* error
);

#endif
