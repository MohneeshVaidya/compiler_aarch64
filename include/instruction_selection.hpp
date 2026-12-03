#ifndef INSTRUCTION_SELECTION_HPP
#define INSTRUCTION_SELECTION_HPP

#include "machine_ir.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

struct Arena;
struct Expr;

struct InstructionSelectionValue {
    const Expr* expression;
    std::uint32_t virtual_register_id;
};

enum class InstructionSelectionErrorKind : std::uint8_t {
    None,
    InvalidArgument,
    NoActiveFunction,
    NoActiveBlock,
    InvalidBlock,
    InvalidValue,
    DuplicateValue,
    MachineIRFailure,
    AllocationFailure
};

struct InstructionSelectionError {
    InstructionSelectionErrorKind kind;
    std::string_view message;
};

struct InstructionSelectionContext {
    Arena* arena;
    MachineModule* module;
    MachineFunction* current_function;
    MachineBasicBlock* current_block;
    InstructionSelectionValue* values;
    std::size_t value_count;
    std::size_t value_capacity;
    InstructionSelectionError error;
};

[[nodiscard]] bool instruction_selection_init(
    InstructionSelectionContext* context,
    Arena* arena,
    MachineModule* module
);

[[nodiscard]] bool instruction_selection_begin_function(
    InstructionSelectionContext* context,
    std::string_view name,
    MachineType return_type,
    const MachineType* parameter_types,
    std::size_t parameter_count,
    MachineFunction** result
);

[[nodiscard]] bool instruction_selection_add_parameter(
    InstructionSelectionContext* context,
    std::string_view name,
    MachineType type,
    MachineFunctionParameter* result
);

[[nodiscard]] bool instruction_selection_create_block(
    InstructionSelectionContext* context,
    std::string_view name,
    MachineBasicBlock** result
);

[[nodiscard]] bool instruction_selection_set_insert_point(
    InstructionSelectionContext* context,
    MachineBasicBlock* block
);

[[nodiscard]] bool instruction_selection_create_register(
    InstructionSelectionContext* context,
    MachineType type,
    std::uint32_t* result_id
);

[[nodiscard]] bool instruction_selection_emit(
    InstructionSelectionContext* context,
    MachineOpcode opcode,
    const MachineOperand* operands,
    std::uint8_t operand_count
);

[[nodiscard]] bool instruction_selection_terminate(
    InstructionSelectionContext* context,
    MachineOpcode opcode,
    const MachineOperand* operands,
    std::uint8_t operand_count
);

[[nodiscard]] bool instruction_selection_add_successor(
    InstructionSelectionContext* context,
    std::uint32_t successor_block_id
);

[[nodiscard]] bool instruction_selection_add_stack_object(
    InstructionSelectionContext* context,
    std::uint64_t size,
    std::uint32_t alignment,
    MachineStackObjectKind kind,
    MachineFrameIndex* result
);

[[nodiscard]] bool instruction_selection_bind_value(
    InstructionSelectionContext* context,
    const Expr* expression,
    std::uint32_t virtual_register_id
);

[[nodiscard]] bool instruction_selection_get_value(
    const InstructionSelectionContext* context,
    const Expr* expression,
    std::uint32_t* result_id
);

[[nodiscard]] bool instruction_selection_end_function(
    InstructionSelectionContext* context
);

[[nodiscard]] const InstructionSelectionError* instruction_selection_error(
    const InstructionSelectionContext* context
);

#endif
