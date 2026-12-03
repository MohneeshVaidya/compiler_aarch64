#ifndef REGISTER_ALLOCATION_HPP
#define REGISTER_ALLOCATION_HPP

#include "machine_ir.hpp"

#include <cstddef>
#include <cstdint>

struct Arena;

enum class RAValueLocationKind : std::uint8_t {
    Unassigned,
    PhysicalRegister,
    SpillSlot
};

struct RAValue {
    std::uint32_t virtual_register_id;
    MachineType type;
    std::uint8_t width;
    RAValueLocationKind location_kind;
    MachinePhysicalRegister physical_register;
    MachineFrameIndex spill_slot;
    std::uint64_t allowed_register_mask;
    bool live_across_call;
    bool spill_required;
};

enum class RAErrorKind : std::uint8_t {
    None,
    InvalidArgument,
    FunctionNotInModule,
    FunctionDeclaration,
    AllocationFailure,
    UnknownVirtualRegister,
    LivenessNotComputed,
    RegisterConstraintsNotComputed,
    InterferenceNotComputed,
    RegisterAssignmentNotComputed,
    SpillSlotsNotComputed,
    SpillCodeAlreadyRewritten,
    ConvergenceLimitExceeded,
    MachineIRVerificationFailed
};

struct RAError {
    RAErrorKind kind;
    std::string_view message;
};

struct RABitSet {
    std::uint64_t* words;
    std::size_t word_count;
};

struct RABlockLiveness {
    std::uint32_t block_id;
    RABitSet use;
    RABitSet def;
    RABitSet live_in;
    RABitSet live_out;
};

struct RAInstructionLiveness {
    std::uint32_t block_id;
    std::size_t instruction_index;
    bool is_terminator;
    RABitSet live_before;
    RABitSet live_after;
};

struct RARegisterInfo {
    MachinePhysicalRegister x_view;
    MachinePhysicalRegister w_view;
    std::uint8_t architectural_index;
    bool allocatable;
    bool caller_saved;
    bool callee_saved;
    bool reserved;
};

struct RAFunctionContext {
    Arena* arena;
    MachineModule* module;
    MachineFunction* function;
    RAValue* values;
    std::size_t value_count;
    RABlockLiveness* blocks;
    std::size_t block_count;
    RAInstructionLiveness* instructions;
    std::size_t instruction_count;
    std::size_t bitset_word_count;
    RABitSet* interference;
    bool liveness_computed;
    bool interference_computed;
    bool register_constraints_computed;
    bool register_assignment_computed;
    bool spill_slots_computed;
    bool spill_code_rewritten;
    bool physical_registers_applied;
    std::size_t spill_count;
    RAError error;
    bool initialized;
};

struct RAFunctionAllocationResult {
    RAFunctionContext final_context;
    std::size_t iteration_count;
    bool converged;
    RAError error;
};

[[nodiscard]] bool ra_context_init(
    RAFunctionContext* context,
    Arena* arena,
    MachineModule* module,
    MachineFunction* function
);

[[nodiscard]] RAValue* ra_context_find_value(
    RAFunctionContext* context,
    std::uint32_t virtual_register_id
);

[[nodiscard]] const RAValue* ra_context_find_value_const(
    const RAFunctionContext* context,
    std::uint32_t virtual_register_id
);

[[nodiscard]] bool ra_liveness_compute(RAFunctionContext* context);

[[nodiscard]] bool ra_interference_build(RAFunctionContext* context);

[[nodiscard]] const RABitSet* ra_interference_neighbors(
    const RAFunctionContext* context,
    std::uint32_t virtual_register_id
);

[[nodiscard]] bool ra_interference_has_edge(
    const RAFunctionContext* context,
    std::uint32_t left_virtual_register_id,
    std::uint32_t right_virtual_register_id
);

[[nodiscard]] std::size_t ra_interference_degree(
    const RAFunctionContext* context,
    std::uint32_t virtual_register_id
);

[[nodiscard]] bool ra_register_info(
    MachinePhysicalRegister reg,
    RARegisterInfo* result
);

[[nodiscard]] bool ra_register_is_allocatable(MachinePhysicalRegister reg);
[[nodiscard]] bool ra_register_is_caller_saved(MachinePhysicalRegister reg);
[[nodiscard]] bool ra_register_is_callee_saved(MachinePhysicalRegister reg);

[[nodiscard]] bool ra_register_view_for_type(
    MachinePhysicalRegister reg,
    MachineType type,
    MachinePhysicalRegister* result
);

[[nodiscard]] bool ra_register_constraints_compute(RAFunctionContext* context);

[[nodiscard]] bool ra_register_assignment_compute(RAFunctionContext* context);

[[nodiscard]] bool ra_spill_slots_allocate(RAFunctionContext* context);

[[nodiscard]] bool ra_spill_code_rewrite(RAFunctionContext* context);

[[nodiscard]] bool ra_apply_physical_registers(RAFunctionContext* context);

// Runs the complete per-function allocation cycle. max_iterations counts
// complete coloring attempts, including the final no-spill attempt.
[[nodiscard]] bool ra_allocate_function(
    Arena* arena,
    MachineModule* module,
    MachineFunction* function,
    std::size_t max_iterations,
    RAFunctionAllocationResult* result
);

[[nodiscard]] std::uint64_t ra_value_allowed_register_mask(
    const RAFunctionContext* context,
    std::uint32_t virtual_register_id
);

[[nodiscard]] bool ra_value_live_across_call(
    const RAFunctionContext* context,
    std::uint32_t virtual_register_id
);

[[nodiscard]] const RABlockLiveness* ra_liveness_find_block(
    const RAFunctionContext* context,
    std::uint32_t block_id
);

[[nodiscard]] const RAInstructionLiveness* ra_liveness_find_instruction(
    const RAFunctionContext* context,
    std::uint32_t block_id,
    std::size_t instruction_index,
    bool is_terminator
);

[[nodiscard]] bool ra_liveness_contains(
    const RAFunctionContext* context,
    const RABitSet* set,
    std::uint32_t virtual_register_id
);

[[nodiscard]] const RAError* ra_context_error(
    const RAFunctionContext* context
);

#endif
