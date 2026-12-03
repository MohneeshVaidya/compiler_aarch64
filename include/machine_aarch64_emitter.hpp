#ifndef MACHINE_AARCH64_EMITTER_HPP
#define MACHINE_AARCH64_EMITTER_HPP

#include "machine_frame.hpp"

#include <cstdio>
#include <cstdint>
#include <string_view>

struct MachineAArch64EmissionError {
    std::string_view message;
    std::uint32_t function_index;
    std::uint32_t block_id;
    std::size_t instruction_index;
};

// Emits GNU/LLVM-compatible AArch64 assembly for the project's restricted
// integer A64 subset. The caller owns the FILE and must assemble/link the .s
// output with an AArch64 toolchain. The input Machine IR is not modified.
[[nodiscard]] bool machine_aarch64_emit_module(
    FILE* output,
    Arena* arena,
    const MachineModule* module,
    MachineAArch64EmissionError* error
);

#endif
