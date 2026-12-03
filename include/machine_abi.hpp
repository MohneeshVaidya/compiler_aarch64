#ifndef MACHINE_ABI_HPP
#define MACHINE_ABI_HPP

#include "machine_frame.hpp"

#include <cstdint>
#include <string_view>

enum class MachineABIErrorKind : std::uint8_t {
    None,
    InvalidArgument,
    FunctionNotAllocated,
    InvalidFrameLayout,
    InvalidParameter,
    MissingArgument,
    DuplicateArgument,
    InvalidArgumentInstruction,
    UnsupportedStackOffset
};

struct MachineABIError {
    MachineABIErrorKind kind;
    std::string_view message;
};

// Must run after register allocation and frame-layout computation.
// Replaces incoming ARG pseudo-instructions with MOV or LDR instructions.
[[nodiscard]] bool machine_abi_lower_incoming_arguments(
    MachineFunction* function,
    const MachineFrameLayout* frame,
    MachineABIError* error
);

#endif
