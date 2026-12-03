#include "machine_frame.hpp"

#include "arena.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>

static void frame_set_error(
    MachineFrameError* error,
    MachineFrameErrorKind kind,
    std::string_view message
) {
    if (error != nullptr) {
        error->kind = kind;
        error->message = message;
    }
}

static bool frame_align_up(
    std::uint64_t value,
    std::uint32_t alignment,
    std::uint64_t* result
) {
    if (result == nullptr || alignment == 0U
        || (alignment & (alignment - 1U)) != 0U) {
        return false;
    }
    const std::uint64_t mask = static_cast<std::uint64_t>(alignment - 1U);
    if (value > (std::numeric_limits<std::uint64_t>::max)() - mask) {
        return false;
    }
    *result = (value + mask) & ~mask;
    return true;
}

static bool frame_add(
    std::uint64_t left,
    std::uint64_t right,
    std::uint64_t* result
) {
    if (result == nullptr
        || left > (std::numeric_limits<std::uint64_t>::max)() - right) {
        return false;
    }
    *result = left + right;
    return true;
}

static void frame_note_register(
    MachinePhysicalRegister reg,
    std::uint64_t* callee_saved_mask
) {
    if (callee_saved_mask == nullptr || !machine_physical_register_valid(reg)) {
        return;
    }
    const std::uint8_t index = machine_physical_register_alias(reg);
    if (index >= 19U && index <= 28U) {
        *callee_saved_mask |= (std::uint64_t{1} << index);
    }
}

static void frame_note_register_operand(
    const MachineRegisterOperand* reg,
    std::uint64_t* callee_saved_mask
) {
    if (reg != nullptr && !reg->is_virtual) {
        frame_note_register(reg->physical_register, callee_saved_mask);
    }
}

static void frame_note_operand(
    const MachineOperand* operand,
    std::uint64_t* callee_saved_mask
) {
    if (operand == nullptr || callee_saved_mask == nullptr) {
        return;
    }
    if (operand->kind == MachineOperandKind::PhysicalRegister) {
        frame_note_register(operand->data.reg.physical_register,
            callee_saved_mask);
    } else if (operand->kind == MachineOperandKind::Memory) {
        const MachineMemoryOperand* memory = &operand->data.memory;
        if (memory->base_kind == MachineMemoryBaseKind::Register) {
            frame_note_register_operand(&memory->base, callee_saved_mask);
        }
        if (memory->offset_kind == MachineMemoryOffsetKind::Register) {
            frame_note_register_operand(&memory->register_offset,
                callee_saved_mask);
        }
    }
}

static bool frame_scan_instruction(
    const MachineInstruction* instruction,
    std::uint64_t* callee_saved_mask,
    std::uint64_t* outgoing_stack_argument_size
) {
    if (instruction == nullptr || callee_saved_mask == nullptr
        || outgoing_stack_argument_size == nullptr) {
        return false;
    }
    for (std::uint8_t i = 0U; i < instruction->operand_count; ++i) {
        frame_note_operand(&instruction->operands[i], callee_saved_mask);
    }
    const MachineCallInfo* call = instruction->call_info;
    if (call == nullptr) {
        return true;
    }
    if (call->argument_count != call->parameter_count
        || (call->argument_count != 0U && call->arguments == nullptr)) {
        return false;
    }
    for (std::size_t i = 0U; i < call->argument_count; ++i) {
        const MachineCallArgument& argument = call->arguments[i];
        const bool expected_register = i < 8U;
        if (argument.argument_index != i
            || argument.passed_in_register != expected_register
            || !argument.source_register_assigned
            || !machine_physical_register_valid(argument.assigned_source_register)
            || machine_physical_register_is_64_bit(
                argument.assigned_source_register)
                != (machine_type_width(call->parameter_types[i]) > 32U)) {
            return false;
        }
        frame_note_register(argument.assigned_source_register,
            callee_saved_mask);
        if (expected_register) {
            if (machine_physical_register_alias(argument.required_register)
                != static_cast<std::uint8_t>(i)) {
                return false;
            }
        } else {
            if (argument.stack_argument_index
                != static_cast<std::uint32_t>(i - 8U)) {
                return false;
            }
            const std::uint64_t slot_count =
                static_cast<std::uint64_t>(argument.stack_argument_index) + 1U;
            if (slot_count > (std::numeric_limits<std::uint64_t>::max)() / 8U) {
                return false;
            }
            const std::uint64_t required = slot_count * 8U;
            if (required > *outgoing_stack_argument_size) {
                *outgoing_stack_argument_size = required;
            }
        }
    }
    if (call->has_result) {
        if (!call->result_destination_assigned
            || !machine_physical_register_valid(call->result_destination_register)
            || machine_physical_register_is_64_bit(
                call->result_destination_register)
                != (machine_type_width(call->return_type) > 32U)) {
            return false;
        }
        frame_note_register(call->result_destination_register,
            callee_saved_mask);
    }
    return true;
}

bool machine_frame_layout_compute(
    Arena* arena,
    const MachineFunction* function,
    MachineFrameLayout* result,
    MachineFrameError* error
) {
    if (error != nullptr) {
        *error = MachineFrameError{MachineFrameErrorKind::None, {}};
    }
    if (result == nullptr) {
        frame_set_error(error, MachineFrameErrorKind::InvalidArgument,
            "frame layout result is null");
        return false;
    }
    *result = MachineFrameLayout{};
    if (arena == nullptr || function == nullptr) {
        frame_set_error(error, MachineFrameErrorKind::InvalidArgument,
            "frame layout requires an arena and function");
        return false;
    }
    if (function->is_declaration) {
        frame_set_error(error, MachineFrameErrorKind::FunctionDeclaration,
            "a function declaration has no stack frame");
        return false;
    }
    if (!function->registers_allocated) {
        frame_set_error(error, MachineFrameErrorKind::FunctionNotAllocated,
            "frame layout requires physically allocated Machine IR");
        return false;
    }
    if ((function->stack_object_count != 0U && function->stack_objects == nullptr)
        || (function->parameter_count != 0U && function->parameters == nullptr)
        || (function->basic_block_count != 0U && function->basic_blocks == nullptr)) {
        frame_set_error(error, MachineFrameErrorKind::InvalidArgument,
            "function contains an invalid array descriptor");
        return false;
    }

    MachineFrameObjectLayout* objects = nullptr;
    if (function->stack_object_count != 0U) {
        void* memory = nullptr;
        if (!arena_allocate_array(arena, function->stack_object_count,
                sizeof(MachineFrameObjectLayout), alignof(MachineFrameObjectLayout),
                &memory)) {
            frame_set_error(error, MachineFrameErrorKind::AllocationFailure,
                "unable to allocate frame-object layout records");
            return false;
        }
        objects = static_cast<MachineFrameObjectLayout*>(memory);
    }
    MachineIncomingArgumentLayout* incoming = nullptr;
    if (function->parameter_count != 0U) {
        void* memory = nullptr;
        if (!arena_allocate_array(arena, function->parameter_count,
                sizeof(MachineIncomingArgumentLayout),
                alignof(MachineIncomingArgumentLayout), &memory)) {
            frame_set_error(error, MachineFrameErrorKind::AllocationFailure,
                "unable to allocate incoming-argument layout records");
            return false;
        }
        incoming = static_cast<MachineIncomingArgumentLayout*>(memory);
    }

    std::uint64_t incoming_size = 0U;
    for (std::size_t i = 0U; i < function->parameter_count; ++i) {
        const MachineFunctionParameter& parameter = function->parameters[i];
        if (parameter.index != i || parameter.type == MachineType::Void) {
            frame_set_error(error, MachineFrameErrorKind::InvalidArgument,
                "function parameter metadata is inconsistent");
            return false;
        }
        const bool expected_register = i < 8U;
        if (parameter.passed_in_register != expected_register
            || (expected_register
                && machine_physical_register_alias(parameter.required_register)
                    != static_cast<std::uint8_t>(i))
            || (!expected_register
                && parameter.stack_argument_index
                    != static_cast<std::uint32_t>(i - 8U))) {
            frame_set_error(error, MachineFrameErrorKind::InvalidArgument,
                "function parameter ABI location is inconsistent");
            return false;
        }
        MachineIncomingArgumentLayout entry{};
        entry.parameter_index = parameter.index;
        entry.passed_in_register = parameter.passed_in_register;
        entry.required_register = parameter.required_register;
        entry.entry_stack_pointer_offset = 0U;
        if (!parameter.passed_in_register) {
            entry.entry_stack_pointer_offset =
                static_cast<std::uint64_t>(parameter.stack_argument_index) * 8U;
            const std::uint64_t end = entry.entry_stack_pointer_offset + 8U;
            if (end < entry.entry_stack_pointer_offset) {
                frame_set_error(error, MachineFrameErrorKind::ArithmeticOverflow,
                    "incoming stack argument size overflows");
                return false;
            }
            if (end > incoming_size) {
                incoming_size = end;
            }
        }
        incoming[i] = entry;
    }

    std::uint64_t outgoing_size = 0U;
    std::uint64_t callee_saved_mask = 0U;
    for (std::size_t block_index = 0U;
            block_index < function->basic_block_count; ++block_index) {
        const MachineBasicBlock* block = function->basic_blocks[block_index];
        if (block == nullptr || (block->instruction_count != 0U
                && block->instructions == nullptr) || block->terminator == nullptr) {
            frame_set_error(error, MachineFrameErrorKind::InvalidArgument,
                "function contains an invalid basic block");
            return false;
        }
        for (std::size_t i = 0U; i < block->instruction_count; ++i) {
            if (!frame_scan_instruction(&block->instructions[i],
                    &callee_saved_mask, &outgoing_size)) {
                frame_set_error(error, MachineFrameErrorKind::InvalidCallMetadata,
                    "call metadata is incomplete or invalid for frame layout");
                return false;
            }
        }
        if (!frame_scan_instruction(block->terminator,
                &callee_saved_mask, &outgoing_size)) {
            frame_set_error(error, MachineFrameErrorKind::InvalidCallMetadata,
                "terminator call metadata is incomplete or invalid");
            return false;
        }
    }

    std::uint64_t cursor = outgoing_size;
    for (std::size_t i = 0U; i < function->stack_object_count; ++i) {
        const MachineStackObject& object = function->stack_objects[i];
        if (object.size == 0U || object.alignment == 0U
            || (object.alignment & (object.alignment - 1U)) != 0U) {
            frame_set_error(error, MachineFrameErrorKind::InvalidStackObject,
                "stack object has invalid size or alignment");
            return false;
        }
        if (!frame_align_up(cursor, object.alignment, &cursor)) {
            frame_set_error(error, MachineFrameErrorKind::ArithmeticOverflow,
                "stack object alignment overflows frame size");
            return false;
        }
        objects[i] = MachineFrameObjectLayout{
            object.frame_index, cursor, object.size, object.alignment
        };
        if (!frame_add(cursor, object.size, &cursor)) {
            frame_set_error(error, MachineFrameErrorKind::ArithmeticOverflow,
                "stack object extends beyond representable frame size");
            return false;
        }
    }

    std::size_t callee_saved_count = 0U;
    for (std::uint8_t index = 19U; index <= 28U; ++index) {
        if ((callee_saved_mask & (std::uint64_t{1} << index)) != 0U) {
            ++callee_saved_count;
        }
    }
    MachineFrameRegisterSaveLayout* saved_registers = nullptr;
    if (callee_saved_count != 0U) {
        void* memory = nullptr;
        if (!arena_allocate_array(arena, callee_saved_count,
                sizeof(MachineFrameRegisterSaveLayout),
                alignof(MachineFrameRegisterSaveLayout), &memory)) {
            frame_set_error(error, MachineFrameErrorKind::AllocationFailure,
                "unable to allocate callee-saved register layout records");
            return false;
        }
        saved_registers = static_cast<MachineFrameRegisterSaveLayout*>(memory);
    }
    if (!frame_align_up(cursor, 8U, &cursor)) {
        frame_set_error(error, MachineFrameErrorKind::ArithmeticOverflow,
            "callee-saved register area alignment overflows");
        return false;
    }
    std::size_t save_index = 0U;
    for (std::uint8_t index = 19U; index <= 28U; ++index) {
        if ((callee_saved_mask & (std::uint64_t{1} << index)) == 0U) {
            continue;
        }
        saved_registers[save_index] = MachineFrameRegisterSaveLayout{
            static_cast<MachinePhysicalRegister>(index), cursor
        };
        ++save_index;
        if (!frame_add(cursor, 8U, &cursor)) {
            frame_set_error(error, MachineFrameErrorKind::ArithmeticOverflow,
                "callee-saved register area overflows frame size");
            return false;
        }
    }
    std::uint64_t callee_saved_save_size = 0U;
    if (!frame_align_up(static_cast<std::uint64_t>(callee_saved_count) * 8U,
            16U, &callee_saved_save_size)) {
        frame_set_error(error, MachineFrameErrorKind::ArithmeticOverflow,
            "callee-saved register save area size overflows");
        return false;
    }
    std::uint64_t local_frame_size = 0U;
    if (!frame_align_up(cursor, 16U, &local_frame_size)) {
        frame_set_error(error, MachineFrameErrorKind::ArithmeticOverflow,
            "16-byte local frame alignment overflows");
        return false;
    }
    constexpr std::uint64_t saved_frame_record_size = 16U;
    std::uint64_t total_frame_size = 0U;
    if (!frame_add(local_frame_size, saved_frame_record_size,
            &total_frame_size)
        || !frame_align_up(total_frame_size, 16U, &total_frame_size)) {
        frame_set_error(error, MachineFrameErrorKind::ArithmeticOverflow,
            "total AAPCS64 frame size overflows");
        return false;
    }

    result->objects = objects;
    result->object_count = function->stack_object_count;
    result->incoming_arguments = incoming;
    result->incoming_argument_count = function->parameter_count;
    result->callee_saved_registers = saved_registers;
    result->callee_saved_register_count = callee_saved_count;
    result->outgoing_stack_argument_size = outgoing_size;
    result->incoming_stack_argument_size = incoming_size;
    result->callee_saved_gpr_save_size = callee_saved_save_size;
    result->local_frame_size = local_frame_size;
    result->saved_frame_record_size = saved_frame_record_size;
    result->total_frame_size = total_frame_size;
    result->callee_saved_gpr_mask = callee_saved_mask;
    return true;
}
