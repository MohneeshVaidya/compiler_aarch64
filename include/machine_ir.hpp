#ifndef MACHINE_IR_HPP
#define MACHINE_IR_HPP

#include "sema_types.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

struct Arena;

enum class MachineType : std::uint8_t {
    I8, I16, I32, I64,
    U8, U16, U32, U64,
    Bool, Ptr, Void
};

[[nodiscard]] bool machine_type_from_semantic(
    const SemType* semantic_type,
    MachineType* result
);
[[nodiscard]] std::uint8_t machine_type_width(MachineType type);
[[nodiscard]] bool machine_type_is_integer(MachineType type);
[[nodiscard]] bool machine_type_is_signed(MachineType type);

enum class MachinePhysicalRegister : std::uint8_t {
    X0 = 0, X1, X2, X3, X4, X5, X6, X7, X8, X9,
    X10, X11, X12, X13, X14, X15, X16, X17, X18, X19,
    X20, X21, X22, X23, X24, X25, X26, X27, X28, X29, X30,
    W0, W1, W2, W3, W4, W5, W6, W7, W8, W9,
    W10, W11, W12, W13, W14, W15, W16, W17, W18, W19,
    W20, W21, W22, W23, W24, W25, W26, W27, W28, W29, W30,
    SP, WSP, XZR, WZR
};

[[nodiscard]] bool machine_physical_register_valid(MachinePhysicalRegister reg);
[[nodiscard]] std::uint8_t machine_physical_register_alias(
    MachinePhysicalRegister reg
);
[[nodiscard]] bool machine_physical_register_is_64_bit(
    MachinePhysicalRegister reg
);

struct MachineVirtualRegister {
    std::uint32_t id;
    MachineType type;
    std::uint8_t width;
};

struct MachineRegisterOperand {
    std::uint32_t virtual_register_id;
    MachinePhysicalRegister physical_register;
    bool is_virtual;
};

struct MachineFrameIndex {
    std::uint32_t id;
};

enum class MachineMemoryBaseKind : std::uint8_t {
    Register, FrameIndex
};

enum class MachineMemoryOffsetKind : std::uint8_t {
    None, Immediate, Register
};

enum class MachineAddressingMode : std::uint8_t {
    Offset, PreIndexed, PostIndexed
};

struct MachineMemoryOperand {
    MachineMemoryBaseKind base_kind;
    MachineRegisterOperand base;
    MachineFrameIndex frame_index;
    MachineMemoryOffsetKind offset_kind;
    std::int64_t immediate_offset;
    MachineRegisterOperand register_offset;
    MachineAddressingMode addressing_mode;
};

enum class MachineOperandKind : std::uint8_t {
    VirtualRegister, PhysicalRegister, Immediate, Memory,
    BasicBlock, Symbol, FrameIndex
};

struct MachineOperand {
    MachineOperandKind kind;
    union {
        MachineRegisterOperand reg;
        std::int64_t immediate;
        MachineMemoryOperand memory;
        std::uint32_t block_id;
        std::string_view symbol;
        MachineFrameIndex frame_index;
    } data;
};

enum class MachineCondition : std::uint8_t {
    EQ, NE, LT, LE, GT, GE, LO, LS, HI, HS
};

enum class MachineOpcode : std::uint8_t {
    ARG, RETURN,
    MOV, MOVZ, MOVK, MOVN,
    ADD, ADDS, SUB, SUBS, MUL, SDIV, UDIV, MADD, MSUB, NEG,
    AND, ORR, EOR, MVN, LSL, LSR, ASR,
    LDRB, LDRH, LDR, LDRSB, LDRSH, LDRSW, STRB, STRH, STR,
    CMP, CMN, TST, CSET, CSEL,
    B, BCond, CBZ, CBNZ, TBZ, TBNZ,
    BL, BLR, RET, BR,
    // Machine-IR pseudo instruction: materialize an address from FI, symbol, or PTR base.
    LEA
};

struct MachineInstruction;

struct MachineCallArgument {
    std::uint32_t virtual_register_id;
    std::uint32_t argument_index;
    MachinePhysicalRegister required_register;
    std::uint32_t stack_argument_index;
    bool passed_in_register;
    MachinePhysicalRegister assigned_source_register;
    bool source_register_assigned;
};

struct MachineCallInfo {
    MachineCallArgument* arguments;
    std::size_t argument_count;
    MachineType* parameter_types;
    std::size_t parameter_count;
    MachineType return_type;
    MachinePhysicalRegister result_register;
    std::uint32_t result_virtual_register_id;
    MachinePhysicalRegister result_destination_register;
    bool result_destination_assigned;
    bool has_result;
    bool is_indirect;
    std::uint64_t caller_saved_gpr_mask;
};

struct MachineInstruction {
    MachineOpcode opcode;
    MachineOperand operands[4];
    std::uint8_t operand_count;
    MachineCondition condition;
    bool defines_condition_flags;
    bool uses_condition_flags;
    MachineCallInfo* call_info;
};

enum class MachineStackObjectKind : std::uint8_t {
    Local, Temporary, Structure, Spill
};

struct MachineStackObject {
    MachineFrameIndex frame_index;
    std::uint64_t size;
    std::uint32_t alignment;
    MachineStackObjectKind kind;
};

struct MachineBasicBlock {
    std::uint32_t id;
    std::string_view name;
    MachineInstruction* instructions;
    std::size_t instruction_count;
    std::size_t instruction_capacity;
    MachineInstruction* terminator;
    std::uint32_t* successors;
    std::size_t successor_count;
    std::size_t successor_capacity;
};

enum class MachineCallingConvention : std::uint8_t {
    AAPCS64
};

struct MachineFunctionParameter {
    std::string_view name;
    MachineType type;
    std::uint32_t virtual_register_id;
    std::uint32_t index;
    MachinePhysicalRegister required_register;
    std::uint32_t stack_argument_index;
    bool passed_in_register;
    MachinePhysicalRegister assigned_source_register;
    bool source_register_assigned;
};

struct MachineFunction {
    std::string_view name;
    MachineType return_type;
    MachineCallingConvention calling_convention;
    MachineFunctionParameter* parameters;
    std::size_t parameter_count;
    std::size_t parameter_capacity;
    MachineType* signature_parameter_types;
    std::size_t signature_parameter_count;
    std::size_t signature_parameter_capacity;
    bool signature_is_explicit;
    MachineVirtualRegister* virtual_registers;
    std::size_t virtual_register_count;
    std::size_t virtual_register_capacity;
    MachineStackObject* stack_objects;
    std::size_t stack_object_count;
    std::size_t stack_object_capacity;
    MachineBasicBlock** basic_blocks;
    std::size_t basic_block_count;
    std::size_t basic_block_capacity;
    std::uint32_t next_virtual_register_id;
    std::uint32_t next_frame_index;
    std::uint32_t next_block_id;
    std::uint32_t entry_block_id;
    bool has_entry_block;
    bool is_declaration;
    bool registers_allocated;
};

struct MachineGlobal {
    std::string_view name;
    MachineType type;
    std::uint64_t size;
    std::uint32_t alignment;
    std::uint64_t initial_value;
    bool is_mutable;
    bool zero_initialized;
    bool is_aggregate;
};

struct MachineModule {
    Arena* arena;
    MachineFunction** functions;
    std::size_t function_count;
    std::size_t function_capacity;
    MachineGlobal* globals;
    std::size_t global_count;
    std::size_t global_capacity;
};

enum class MachineIRErrorKind : std::uint8_t {
    None, InvalidArgument, AllocationFailure, InvalidType,
    DuplicateFunction, DuplicateGlobal, DuplicateRegister,
    InvalidRegister, InvalidOperand, InvalidOpcode, InvalidInstruction,
    InvalidBlock, MissingTerminator, InstructionAfterTerminator,
    InvalidBranchTarget, InvalidSuccessor, InvalidDefinition,
    MultipleDefinitions, InvalidMemoryOperand, InvalidFrameIndex,
    InvalidCall, InvalidReturn, InvalidConditionFlags,
    InvalidFunctionSignature
};

struct MachineIRError {
    MachineIRErrorKind kind;
    std::uint32_t function_index;
    std::uint32_t block_id;
    std::size_t instruction_index;
    std::string_view message;
};

[[nodiscard]] bool machine_module_init(MachineModule* module, Arena* arena);
[[nodiscard]] bool machine_module_add_function(
    MachineModule* module,
    std::string_view name,
    MachineType return_type,
    const MachineType* parameter_types,
    std::size_t parameter_count,
    MachineFunction** result
);
[[nodiscard]] bool machine_module_add_global(
    MachineModule* module,
    const MachineGlobal* global
);
[[nodiscard]] bool machine_function_add_parameter(
    MachineModule* module,
    MachineFunction* function,
    std::string_view name,
    MachineType type,
    MachineFunctionParameter* result
);
[[nodiscard]] bool machine_function_create_virtual_register(
    MachineModule* module,
    MachineFunction* function,
    MachineType type,
    std::uint32_t* result_id
);
[[nodiscard]] MachineVirtualRegister* machine_function_get_virtual_register(
    MachineFunction* function,
    std::uint32_t id
);
[[nodiscard]] bool machine_function_create_block(
    MachineModule* module,
    MachineFunction* function,
    std::string_view name,
    MachineBasicBlock** result
);
[[nodiscard]] MachineBasicBlock* machine_function_get_block(
    MachineFunction* function,
    std::uint32_t id
);
[[nodiscard]] bool machine_block_append_instruction(
    MachineModule* module,
    MachineBasicBlock* block,
    const MachineInstruction* instruction
);
[[nodiscard]] bool machine_block_set_terminator(
    MachineModule* module,
    MachineBasicBlock* block,
    const MachineInstruction* instruction
);
[[nodiscard]] bool machine_block_add_successor(
    MachineModule* module,
    MachineBasicBlock* block,
    std::uint32_t successor_id
);
[[nodiscard]] bool machine_function_add_stack_object(
    MachineModule* module,
    MachineFunction* function,
    std::uint64_t size,
    std::uint32_t alignment,
    MachineStackObjectKind kind,
    MachineFrameIndex* result
);
[[nodiscard]] bool machine_call_info_init(
    MachineModule* module,
    MachineType return_type,
    const MachineType* parameter_types,
    std::size_t parameter_count,
    bool is_indirect,
    MachineCallInfo** result
);
[[nodiscard]] bool machine_call_info_set_argument(
    MachineCallInfo* call,
    std::size_t argument_index,
    std::uint32_t virtual_register_id
);
[[nodiscard]] bool machine_call_info_set_result(
    MachineCallInfo* call,
    std::uint32_t virtual_register_id
);

[[nodiscard]] MachineOperand machine_operand_vreg(std::uint32_t id);
[[nodiscard]] MachineOperand machine_operand_preg(MachinePhysicalRegister reg);
[[nodiscard]] MachineOperand machine_operand_immediate(std::int64_t value);
[[nodiscard]] MachineOperand machine_operand_block(std::uint32_t block_id);
[[nodiscard]] MachineOperand machine_operand_symbol(std::string_view symbol);
[[nodiscard]] MachineOperand machine_operand_frame_index(std::uint32_t id);
[[nodiscard]] MachineOperand machine_operand_memory(
    MachineRegisterOperand base,
    MachineMemoryOffsetKind offset_kind,
    std::int64_t immediate_offset,
    MachineRegisterOperand register_offset,
    MachineAddressingMode addressing_mode
);
[[nodiscard]] MachineOperand machine_operand_memory_frame_index(
    std::uint32_t frame_index,
    MachineMemoryOffsetKind offset_kind,
    std::int64_t immediate_offset,
    MachineRegisterOperand register_offset,
    MachineAddressingMode addressing_mode
);
[[nodiscard]] MachineRegisterOperand machine_register_vreg(std::uint32_t id);
[[nodiscard]] MachineRegisterOperand machine_register_preg(
    MachinePhysicalRegister reg
);
[[nodiscard]] MachineInstruction machine_instruction(
    MachineOpcode opcode,
    const MachineOperand* operands,
    std::uint8_t operand_count
);
[[nodiscard]] MachineInstruction machine_terminator(
    MachineOpcode opcode,
    const MachineOperand* operands,
    std::uint8_t operand_count
);

[[nodiscard]] bool machine_verify_module(
    const MachineModule* module,
    MachineIRError* error
);

#endif
