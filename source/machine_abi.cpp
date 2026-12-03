#include "machine_abi.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>

static void abi_set_error(
    MachineABIError* error,
    MachineABIErrorKind kind,
    std::string_view message
) {
    if (error != nullptr) {
        error->kind = kind;
        error->message = message;
    }
}

static bool abi_is_gpr(MachinePhysicalRegister reg) {
    const std::uint8_t value = static_cast<std::uint8_t>(reg);

    return value <= static_cast<std::uint8_t>(
            MachinePhysicalRegister::X30)
        || (value >= static_cast<std::uint8_t>(
                MachinePhysicalRegister::W0)
            && value <= static_cast<std::uint8_t>(
                MachinePhysicalRegister::W30));
}

static MachinePhysicalRegister abi_argument_register(
    std::uint32_t index,
    MachineType type
) {
    const std::uint8_t first = machine_type_width(type) > 32U
        ? static_cast<std::uint8_t>(MachinePhysicalRegister::X0)
        : static_cast<std::uint8_t>(MachinePhysicalRegister::W0);

    return static_cast<MachinePhysicalRegister>(
        first + static_cast<std::uint8_t>(index)
    );
}

static std::uint64_t abi_type_size(MachineType type) {
    switch (type) {
        case MachineType::I8:
        case MachineType::U8:
            return 1U;

        case MachineType::I16:
        case MachineType::U16:
            return 2U;

        case MachineType::I32:
        case MachineType::U32:
            return 4U;

        case MachineType::Bool:
            return 1U;

        case MachineType::I64:
        case MachineType::U64:
        case MachineType::Ptr:
            return 8U;

        case MachineType::Void:
            return 0U;
    }

    return 0U;
}

static MachineOpcode abi_stack_load_opcode(MachineType type) {
    switch (type) {
        case MachineType::I8:
            return MachineOpcode::LDRSB;

        case MachineType::U8:
            return MachineOpcode::LDRB;

        case MachineType::I16:
            return MachineOpcode::LDRSH;

        case MachineType::U16:
            return MachineOpcode::LDRH;

        case MachineType::Bool:
            return MachineOpcode::LDRB;

        case MachineType::I32:
        case MachineType::U32:
        case MachineType::I64:
        case MachineType::U64:
        case MachineType::Ptr:
            return MachineOpcode::LDR;

        case MachineType::Void:
            break;
    }

    return MachineOpcode::ARG;
}

static bool abi_stack_offset_encodable(
    std::uint64_t offset,
    std::uint64_t access_size
) {
    if (access_size == 0U || offset % access_size != 0U) {
        return false;
    }

    const std::uint64_t scaled_offset = offset / access_size;

    return scaled_offset <= 4095U
        && offset <= static_cast<std::uint64_t>(
            (std::numeric_limits<std::int64_t>::max)());
}

static const MachineIncomingArgumentLayout*
abi_get_incoming_layout(
    const MachineFrameLayout* frame,
    std::uint32_t parameter_index
) {
    if (frame == nullptr || frame->incoming_arguments == nullptr) {
        return nullptr;
    }

    for (std::size_t i = 0U; i < frame->incoming_argument_count; ++i) {
        if (frame->incoming_arguments[i].parameter_index
                == parameter_index) {
            return &frame->incoming_arguments[i];
        }
    }

    return nullptr;
}

static bool abi_validate_argument_instruction(
    const MachineFunction* function,
    const MachineFrameLayout* frame,
    const MachineBasicBlock* block,
    const MachineInstruction* instruction
) {
    if (function == nullptr || frame == nullptr || block == nullptr
        || instruction == nullptr
        || instruction->opcode != MachineOpcode::ARG
        || instruction->operand_count != 2U
        || instruction->operands[0].kind
            != MachineOperandKind::PhysicalRegister
        || instruction->operands[1].kind
            != MachineOperandKind::Immediate) {
        return false;
    }

    const std::int64_t raw_index =
        instruction->operands[1].data.immediate;

    if (raw_index < 0
        || static_cast<std::uint64_t>(raw_index)
            >= static_cast<std::uint64_t>(function->parameter_count)) {
        return false;
    }

    const std::uint32_t index = static_cast<std::uint32_t>(raw_index);
    const MachineFunctionParameter& parameter = function->parameters[index];

    const MachinePhysicalRegister destination =
        instruction->operands[0].data.reg.physical_register;

    if (!abi_is_gpr(destination)
        || !machine_physical_register_valid(destination)
        || machine_physical_register_is_64_bit(destination)
            != (machine_type_width(parameter.type) > 32U)) {
        return false;
    }

    const MachineIncomingArgumentLayout* incoming =
        abi_get_incoming_layout(frame, index);

    if (incoming == nullptr
        || incoming->parameter_index != index
        || incoming->passed_in_register != parameter.passed_in_register) {
        return false;
    }

    if (parameter.passed_in_register) {
        const MachinePhysicalRegister source =
            abi_argument_register(index, parameter.type);

        return machine_physical_register_alias(source)
            == machine_physical_register_alias(parameter.required_register);
    }

    const std::uint64_t access_size = abi_type_size(parameter.type);

    if (access_size == 0U
        || incoming->entry_stack_pointer_offset
            > (std::numeric_limits<std::uint64_t>::max)()
                - frame->total_frame_size) {
        return false;
    }

    const std::uint64_t offset =
        frame->total_frame_size
        + incoming->entry_stack_pointer_offset;

    return abi_stack_offset_encodable(offset, access_size);
}

static bool abi_count_argument(
    const MachineFunction* function,
    std::uint32_t parameter_index,
    std::size_t* count
) {
    if (function == nullptr || count == nullptr) {
        return false;
    }

    *count = 0U;

    for (std::size_t block_index = 0U;
            block_index < function->basic_block_count; ++block_index) {
        const MachineBasicBlock* block =
            function->basic_blocks[block_index];

        if (block == nullptr) {
            return false;
        }

        for (std::size_t i = 0U; i < block->instruction_count; ++i) {
            const MachineInstruction& instruction = block->instructions[i];

            if (instruction.opcode != MachineOpcode::ARG) {
                continue;
            }

            if (instruction.operand_count != 2U
                || instruction.operands[1].kind
                    != MachineOperandKind::Immediate) {
                return false;
            }

            if (instruction.operands[1].data.immediate
                    == static_cast<std::int64_t>(parameter_index)) {
                ++(*count);
            }
        }
    }

    return true;
}

static bool abi_lower_argument(
    const MachineFunction* function,
    const MachineFrameLayout* frame,
    const MachineInstruction* original,
    MachineInstruction* lowered
) {
    if (function == nullptr || frame == nullptr
        || original == nullptr || lowered == nullptr) {
        return false;
    }

    const std::uint32_t index = static_cast<std::uint32_t>(
        original->operands[1].data.immediate
    );

    const MachineFunctionParameter& parameter = function->parameters[index];

    const MachinePhysicalRegister destination =
        original->operands[0].data.reg.physical_register;

    MachineOperand operands[2]{};

    operands[0] = machine_operand_preg(destination);

    if (parameter.passed_in_register) {
        const MachinePhysicalRegister source =
            abi_argument_register(index, parameter.type);

        // The value is already in its allocated destination register.
        if (machine_physical_register_alias(destination)
                == machine_physical_register_alias(source)) {
            lowered->operand_count = 0U;
            return true;
        }

        operands[1] = machine_operand_preg(source);

        *lowered = machine_instruction(
            MachineOpcode::MOV,
            operands,
            2U
        );

        return true;
    }

    const MachineIncomingArgumentLayout* incoming =
        abi_get_incoming_layout(frame, index);

    if (incoming == nullptr) {
        return false;
    }

    const std::uint64_t offset =
        frame->total_frame_size
        + incoming->entry_stack_pointer_offset;

    const MachineRegisterOperand stack_pointer =
        machine_register_preg(MachinePhysicalRegister::SP);

    const MachineOperand memory = machine_operand_memory(
        stack_pointer,
        MachineMemoryOffsetKind::Immediate,
        static_cast<std::int64_t>(offset),
        MachineRegisterOperand{},
        MachineAddressingMode::Offset
    );

    operands[1] = memory;

    *lowered = machine_instruction(
        abi_stack_load_opcode(parameter.type),
        operands,
        2U
    );

    return true;
}

bool machine_abi_lower_incoming_arguments(
    MachineFunction* function,
    const MachineFrameLayout* frame,
    MachineABIError* error
) {
    if (error != nullptr) {
        *error = MachineABIError{MachineABIErrorKind::None, {}};
    }

    if (function == nullptr || frame == nullptr
        || (function->parameter_count != 0U
            && function->parameters == nullptr)
        || (function->basic_block_count != 0U
            && function->basic_blocks == nullptr)) {
        abi_set_error(error, MachineABIErrorKind::InvalidArgument,
            "incoming argument lowering received invalid input");
        return false;
    }

    if (!function->registers_allocated) {
        abi_set_error(error, MachineABIErrorKind::FunctionNotAllocated,
            "incoming argument lowering requires allocated Machine IR");
        return false;
    }

    if (frame->incoming_argument_count != function->parameter_count
        || (frame->incoming_argument_count != 0U
            && frame->incoming_arguments == nullptr)) {
        abi_set_error(error, MachineABIErrorKind::InvalidFrameLayout,
            "frame layout does not describe every function parameter");
        return false;
    }

    if (function->is_declaration) {
        abi_set_error(error, MachineABIErrorKind::InvalidArgument,
            "cannot lower arguments in a function declaration");
        return false;
    }

    // Validate the complete ARG set before modifying any instructions.
    for (std::size_t parameter_index = 0U;
            parameter_index < function->parameter_count; ++parameter_index) {
        std::size_t count = 0U;

        if (!abi_count_argument(
                function,
                static_cast<std::uint32_t>(parameter_index),
                &count)) {
            abi_set_error(error,
                MachineABIErrorKind::InvalidArgumentInstruction,
                "malformed ARG instruction");
            return false;
        }

        if (count == 0U) {
            abi_set_error(error, MachineABIErrorKind::MissingArgument,
                "function parameter has no ARG instruction");
            return false;
        }

        if (count != 1U) {
            abi_set_error(error, MachineABIErrorKind::DuplicateArgument,
                "function parameter has multiple ARG instructions");
            return false;
        }
    }

    // Every ARG must be in the entry block and must match its parameter.
    for (std::size_t block_index = 0U;
            block_index < function->basic_block_count; ++block_index) {
        MachineBasicBlock* block = function->basic_blocks[block_index];

        if (block == nullptr
            || (block->instruction_count != 0U
                && block->instructions == nullptr)) {
            abi_set_error(error, MachineABIErrorKind::InvalidArgument,
                "function contains an invalid basic block");
            return false;
        }

        for (std::size_t i = 0U; i < block->instruction_count; ++i) {
            const MachineInstruction* instruction = &block->instructions[i];

            if (instruction->opcode != MachineOpcode::ARG) {
                continue;
            }

            if (block->id != function->entry_block_id
                || !abi_validate_argument_instruction(
                    function, frame, block, instruction)) {
                abi_set_error(error,
                    MachineABIErrorKind::InvalidArgumentInstruction,
                    "ARG instruction does not match the incoming ABI location");
                return false;
            }
        }
    }

    // Rewrite ARG instructions in place. Each ARG becomes zero or one
    // real instruction, so the existing instruction allocation is enough.
    MachineBasicBlock* entry =
        machine_function_get_block(function, function->entry_block_id);

    if (entry == nullptr) {
        abi_set_error(error, MachineABIErrorKind::InvalidArgument,
            "function entry block does not exist");
        return false;
    }

    std::size_t output_index = 0U;

    for (std::size_t i = 0U; i < entry->instruction_count; ++i) {
        const MachineInstruction original = entry->instructions[i];

        if (original.opcode != MachineOpcode::ARG) {
            entry->instructions[output_index] = original;
            ++output_index;
            continue;
        }

        MachineInstruction lowered{};

        if (!abi_lower_argument(function, frame, &original, &lowered)) {
            abi_set_error(error,
                MachineABIErrorKind::InvalidArgumentInstruction,
                "unable to lower incoming function argument");
            return false;
        }

        // A zero operand count means the allocated register already
        // contains the incoming argument.
        if (lowered.operand_count == 0U) {
            continue;
        }

        entry->instructions[output_index] = lowered;
        ++output_index;
    }

    entry->instruction_count = output_index;

    return true;
}
