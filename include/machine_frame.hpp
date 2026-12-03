#ifndef MACHINE_FRAME_HPP
#define MACHINE_FRAME_HPP

#include "machine_ir.hpp"

#include <cstddef>
#include <cstdint>

struct Arena;

struct MachineFrameObjectLayout {
    MachineFrameIndex frame_index;
    std::uint64_t stack_pointer_offset;
    std::uint64_t size;
    std::uint32_t alignment;
};

struct MachineIncomingArgumentLayout {
    std::uint32_t parameter_index;
    bool passed_in_register;
    MachinePhysicalRegister required_register;
    std::uint64_t entry_stack_pointer_offset;
};

struct MachineFrameRegisterSaveLayout {
    MachinePhysicalRegister register_view;
    std::uint64_t stack_pointer_offset;
};

struct MachineFrameLayout {
    MachineFrameObjectLayout* objects;
    std::size_t object_count;
    MachineIncomingArgumentLayout* incoming_arguments;
    std::size_t incoming_argument_count;
    MachineFrameRegisterSaveLayout* callee_saved_registers;
    std::size_t callee_saved_register_count;
    std::uint64_t outgoing_stack_argument_size;
    std::uint64_t incoming_stack_argument_size;
    std::uint64_t callee_saved_gpr_save_size;
    std::uint64_t local_frame_size;
    std::uint64_t saved_frame_record_size;
    std::uint64_t total_frame_size;
    std::uint64_t callee_saved_gpr_mask;
};

enum class MachineFrameErrorKind : std::uint8_t {
    None,
    InvalidArgument,
    FunctionNotAllocated,
    FunctionDeclaration,
    InvalidStackObject,
    InvalidCallMetadata,
    ArithmeticOverflow,
    AllocationFailure
};

struct MachineFrameError {
    MachineFrameErrorKind kind;
    std::string_view message;
};

// Computes layout metadata without mutating Machine IR. Object offsets are
// measured upward from SP after the local frame allocation. Incoming stack
// argument offsets are measured from SP at function entry. The outgoing
// argument area occupies the low-address portion of the local frame.
[[nodiscard]] bool machine_frame_layout_compute(
    Arena* arena,
    const MachineFunction* function,
    MachineFrameLayout* result,
    MachineFrameError* error
);

#endif
