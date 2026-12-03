#include "register_allocation.hpp"

#include "arena.hpp"

#include <cstddef>

static void ra_set_error(
    RAFunctionContext* context,
    RAErrorKind kind,
    std::string_view message
) {
    if (context != nullptr && context->error.kind == RAErrorKind::None) {
        context->error.kind = kind;
        context->error.message = message;
    }
}

bool ra_context_init(
    RAFunctionContext* context,
    Arena* arena,
    MachineModule* module,
    MachineFunction* function
) {
    if (context == nullptr) {
        return false;
    }

    context->arena = arena;
    context->module = module;
    context->function = function;
    context->values = nullptr;
    context->value_count = 0U;
    context->blocks = nullptr;
    context->block_count = 0U;
    context->instructions = nullptr;
    context->instruction_count = 0U;
    context->bitset_word_count = 0U;
    context->interference = nullptr;
    context->liveness_computed = false;
    context->interference_computed = false;
    context->register_constraints_computed = false;
    context->register_assignment_computed = false;
    context->spill_slots_computed = false;
    context->spill_code_rewritten = false;
    context->spill_count = 0U;
    context->error = RAError{RAErrorKind::None, {}};
    context->initialized = false;

    if (arena == nullptr || module == nullptr || module->arena != arena
        || function == nullptr) {
        ra_set_error(context, RAErrorKind::InvalidArgument,
            "invalid register-allocation context arguments");
        return false;
    }

    bool belongs_to_module = false;
    for (std::size_t i = 0U; i < module->function_count; ++i) {
        if (module->functions[i] == function) {
            belongs_to_module = true;
            break;
        }
    }
    if (!belongs_to_module) {
        ra_set_error(context, RAErrorKind::FunctionNotInModule,
            "machine function does not belong to the supplied module");
        return false;
    }
    if (function->is_declaration) {
        ra_set_error(context, RAErrorKind::FunctionDeclaration,
            "register allocation requires a function definition");
        return false;
    }

    if (function->virtual_register_count != 0U) {
        void* memory = nullptr;
        if (!arena_allocate_array(arena, function->virtual_register_count,
                sizeof(RAValue), alignof(RAValue), &memory)) {
            ra_set_error(context, RAErrorKind::AllocationFailure,
                "unable to allocate virtual-register allocation records");
            return false;
        }
        context->values = static_cast<RAValue*>(memory);
        context->value_count = function->virtual_register_count;
        for (std::size_t i = 0U; i < function->virtual_register_count; ++i) {
            const MachineVirtualRegister& machine_register =
                function->virtual_registers[i];
            RAValue value{};
            value.virtual_register_id = machine_register.id;
            value.type = machine_register.type;
            value.width = machine_register.width;
            value.location_kind = RAValueLocationKind::Unassigned;
            value.physical_register = MachinePhysicalRegister::X0;
            value.spill_slot = MachineFrameIndex{0U};
            value.allowed_register_mask = 0U;
            value.live_across_call = false;
            value.spill_required = false;
            context->values[i] = value;
        }
    }

    context->initialized = true;
    return true;
}

RAValue* ra_context_find_value(
    RAFunctionContext* context,
    std::uint32_t virtual_register_id
) {
    if (context == nullptr || !context->initialized) {
        return nullptr;
    }
    for (std::size_t i = 0U; i < context->value_count; ++i) {
        if (context->values[i].virtual_register_id == virtual_register_id) {
            return &context->values[i];
        }
    }
    if (context->error.kind == RAErrorKind::None) {
        ra_set_error(context, RAErrorKind::UnknownVirtualRegister,
            "virtual register is not present in the allocation context");
    }
    return nullptr;
}

const RAValue* ra_context_find_value_const(
    const RAFunctionContext* context,
    std::uint32_t virtual_register_id
) {
    if (context == nullptr || !context->initialized) {
        return nullptr;
    }
    for (std::size_t i = 0U; i < context->value_count; ++i) {
        if (context->values[i].virtual_register_id == virtual_register_id) {
            return &context->values[i];
        }
    }
    return nullptr;
}

const RAError* ra_context_error(const RAFunctionContext* context) {
    return context == nullptr ? nullptr : &context->error;
}

static bool ra_set_allocate(
    RAFunctionContext* context,
    RABitSet* set
) {
    set->words = nullptr;
    set->word_count = context->bitset_word_count;
    if (set->word_count == 0U) {
        return true;
    }
    void* memory = nullptr;
    if (!arena_allocate_array(context->arena, set->word_count,
            sizeof(std::uint64_t), alignof(std::uint64_t), &memory)) {
        return false;
    }
    set->words = static_cast<std::uint64_t*>(memory);
    for (std::size_t i = 0U; i < set->word_count; ++i) {
        set->words[i] = 0U;
    }
    return true;
}

static void ra_set_copy(RABitSet* destination, const RABitSet* source) {
    for (std::size_t i = 0U; i < destination->word_count; ++i) {
        destination->words[i] = source->words[i];
    }
}

static bool ra_set_equal(const RABitSet* left, const RABitSet* right) {
    for (std::size_t i = 0U; i < left->word_count; ++i) {
        if (left->words[i] != right->words[i]) {
            return false;
        }
    }
    return true;
}

static void ra_set_union(RABitSet* destination, const RABitSet* source) {
    for (std::size_t i = 0U; i < destination->word_count; ++i) {
        destination->words[i] |= source->words[i];
    }
}

static void ra_set_add(RABitSet* set, std::size_t index) {
    set->words[index / 64U] |= (std::uint64_t{1U} << (index % 64U));
}

static bool ra_set_has(const RABitSet* set, std::size_t index) {
    return (set->words[index / 64U]
        & (std::uint64_t{1U} << (index % 64U))) != 0U;
}

static std::size_t ra_value_index(
    const RAFunctionContext* context,
    std::uint32_t id
) {
    for (std::size_t i = 0U; i < context->value_count; ++i) {
        if (context->values[i].virtual_register_id == id) {
            return i;
        }
    }
    return context->value_count;
}

static bool ra_opcode_defines_operand_zero(MachineOpcode opcode) {
    switch (opcode) {
        case MachineOpcode::ARG:
        case MachineOpcode::MOV:
        case MachineOpcode::MOVZ:
        case MachineOpcode::MOVK:
        case MachineOpcode::MOVN:
        case MachineOpcode::ADD:
        case MachineOpcode::ADDS:
        case MachineOpcode::SUB:
        case MachineOpcode::SUBS:
        case MachineOpcode::MUL:
        case MachineOpcode::SDIV:
        case MachineOpcode::UDIV:
        case MachineOpcode::MADD:
        case MachineOpcode::MSUB:
        case MachineOpcode::NEG:
        case MachineOpcode::AND:
        case MachineOpcode::ORR:
        case MachineOpcode::EOR:
        case MachineOpcode::MVN:
        case MachineOpcode::LSL:
        case MachineOpcode::LSR:
        case MachineOpcode::ASR:
        case MachineOpcode::LDRB:
        case MachineOpcode::LDRH:
        case MachineOpcode::LDR:
        case MachineOpcode::LDRSB:
        case MachineOpcode::LDRSH:
        case MachineOpcode::LDRSW:
        case MachineOpcode::CSET:
        case MachineOpcode::CSEL:
        case MachineOpcode::LEA:
            return true;
        default:
            return false;
    }
}

static bool ra_instruction_defines(
    const MachineInstruction* instruction,
    std::uint32_t id
) {
    if (ra_opcode_defines_operand_zero(instruction->opcode)
        && instruction->operand_count != 0U
        && instruction->operands[0].kind == MachineOperandKind::VirtualRegister
        && instruction->operands[0].data.reg.virtual_register_id == id) {
        return true;
    }
    return (instruction->opcode == MachineOpcode::BL
            || instruction->opcode == MachineOpcode::BLR)
        && instruction->call_info != nullptr
        && instruction->call_info->has_result
        && instruction->call_info->result_virtual_register_id == id;
}

static bool ra_instruction_uses(
    const MachineInstruction* instruction,
    std::uint32_t id
) {
    const bool has_operand_zero_definition =
        ra_opcode_defines_operand_zero(instruction->opcode);
    for (std::uint8_t i = 0U; i < instruction->operand_count; ++i) {
        const MachineOperand& operand = instruction->operands[i];
        const bool read_modify_write = instruction->opcode == MachineOpcode::MOVK
            && i == 0U;
        if (operand.kind == MachineOperandKind::VirtualRegister
            && (!(has_operand_zero_definition && i == 0U) || read_modify_write)
            && operand.data.reg.virtual_register_id == id) {
            return true;
        }
        if (operand.kind == MachineOperandKind::Memory) {
            const MachineMemoryOperand& memory = operand.data.memory;
            if (memory.base_kind == MachineMemoryBaseKind::Register
                && memory.base.is_virtual
                && memory.base.virtual_register_id == id) {
                return true;
            }
            if (memory.offset_kind == MachineMemoryOffsetKind::Register
                && memory.register_offset.is_virtual
                && memory.register_offset.virtual_register_id == id) {
                return true;
            }
        }
    }
    if (instruction->call_info != nullptr) {
        for (std::size_t i = 0U;
             i < instruction->call_info->argument_count; ++i) {
            if (instruction->call_info->arguments[i].virtual_register_id == id) {
                return true;
            }
        }
    }
    return false;
}

static bool ra_instruction_effects(
    const RAFunctionContext* context,
    const MachineInstruction* instruction,
    RABitSet* uses,
    RABitSet* definitions
) {
    for (std::size_t i = 0U; i < context->value_count; ++i) {
        const std::uint32_t id = context->values[i].virtual_register_id;
        if (ra_instruction_uses(instruction, id)) {
            ra_set_add(uses, i);
        }
        if (ra_instruction_defines(instruction, id)) {
            ra_set_add(definitions, i);
        }
    }
    return true;
}

static std::size_t ra_block_index(
    const RAFunctionContext* context,
    std::uint32_t block_id
) {
    for (std::size_t i = 0U; i < context->block_count; ++i) {
        if (context->blocks[i].block_id == block_id) {
            return i;
        }
    }
    return context->block_count;
}

static RAInstructionLiveness* ra_find_instruction_mutable(
    RAFunctionContext* context,
    std::uint32_t block_id,
    std::size_t instruction_index,
    bool is_terminator
) {
    for (std::size_t i = 0U; i < context->instruction_count; ++i) {
        RAInstructionLiveness* item = &context->instructions[i];
        if (item->block_id == block_id
            && item->instruction_index == instruction_index
            && item->is_terminator == is_terminator) {
            return item;
        }
    }
    return nullptr;
}

static bool ra_allocate_liveness_storage(RAFunctionContext* context) {
    context->block_count = context->function->basic_block_count;
    context->blocks = nullptr;
    context->instruction_count = 0U;
    context->instructions = nullptr;
    for (std::size_t i = 0U; i < context->block_count; ++i) {
        const MachineBasicBlock* block = context->function->basic_blocks[i];
        context->instruction_count += block->instruction_count;
        if (block->terminator != nullptr) {
            ++context->instruction_count;
        }
    }
    if (context->block_count != 0U) {
        void* memory = nullptr;
        if (!arena_allocate_array(context->arena, context->block_count,
                sizeof(RABlockLiveness), alignof(RABlockLiveness), &memory)) {
            return false;
        }
        context->blocks = static_cast<RABlockLiveness*>(memory);
    }
    if (context->instruction_count != 0U) {
        void* memory = nullptr;
        if (!arena_allocate_array(context->arena, context->instruction_count,
                sizeof(RAInstructionLiveness), alignof(RAInstructionLiveness),
                &memory)) {
            return false;
        }
        context->instructions = static_cast<RAInstructionLiveness*>(memory);
    }
    std::size_t instruction_cursor = 0U;
    for (std::size_t i = 0U; i < context->block_count; ++i) {
        const MachineBasicBlock* block = context->function->basic_blocks[i];
        RABlockLiveness* info = &context->blocks[i];
        info->block_id = block->id;
        if (!ra_set_allocate(context, &info->use)
            || !ra_set_allocate(context, &info->def)
            || !ra_set_allocate(context, &info->live_in)
            || !ra_set_allocate(context, &info->live_out)) {
            return false;
        }
        for (std::size_t j = 0U; j < block->instruction_count; ++j) {
            RAInstructionLiveness* item =
                &context->instructions[instruction_cursor++];
            item->block_id = block->id;
            item->instruction_index = j;
            item->is_terminator = false;
            if (!ra_set_allocate(context, &item->live_before)
                || !ra_set_allocate(context, &item->live_after)) {
                return false;
            }
        }
        if (block->terminator != nullptr) {
            RAInstructionLiveness* item =
                &context->instructions[instruction_cursor++];
            item->block_id = block->id;
            item->instruction_index = block->instruction_count;
            item->is_terminator = true;
            if (!ra_set_allocate(context, &item->live_before)
                || !ra_set_allocate(context, &item->live_after)) {
                return false;
            }
        }
    }
    return true;
}

bool ra_liveness_compute(RAFunctionContext* context) {
    if (context == nullptr || !context->initialized || context->function == nullptr) {
        return false;
    }
    if (context->liveness_computed) {
        return true;
    }
    context->bitset_word_count = (context->value_count + 63U) / 64U;
    if (!ra_allocate_liveness_storage(context)) {
        ra_set_error(context, RAErrorKind::AllocationFailure,
            "unable to allocate liveness analysis storage");
        return false;
    }

    RABitSet instruction_uses{};
    RABitSet instruction_definitions{};
    if (!ra_set_allocate(context, &instruction_uses)
        || !ra_set_allocate(context, &instruction_definitions)) {
        ra_set_error(context, RAErrorKind::AllocationFailure,
            "unable to allocate temporary liveness sets");
        return false;
    }

    for (std::size_t b = 0U; b < context->block_count; ++b) {
        const MachineBasicBlock* block = context->function->basic_blocks[b];
        RABlockLiveness* block_info = &context->blocks[b];
        for (std::size_t j = 0U; j <= block->instruction_count; ++j) {
            const MachineInstruction* instruction = j < block->instruction_count
                ? &block->instructions[j] : block->terminator;
            if (instruction == nullptr) {
                continue;
            }
            for (std::size_t w = 0U; w < context->bitset_word_count; ++w) {
                instruction_uses.words[w] = 0U;
                instruction_definitions.words[w] = 0U;
            }
            (void)ra_instruction_effects(context, instruction,
                &instruction_uses, &instruction_definitions);
            for (std::size_t v = 0U; v < context->value_count; ++v) {
                if (ra_set_has(&instruction_uses, v)
                    && !ra_set_has(&block_info->def, v)) {
                    ra_set_add(&block_info->use, v);
                }
                if (ra_set_has(&instruction_definitions, v)) {
                    ra_set_add(&block_info->def, v);
                }
            }
        }
    }

    RABitSet new_out{};
    RABitSet new_in{};
    if (!ra_set_allocate(context, &new_out)
        || !ra_set_allocate(context, &new_in)) {
        ra_set_error(context, RAErrorKind::AllocationFailure,
            "unable to allocate liveness iteration sets");
        return false;
    }
    bool changed = true;
    while (changed) {
        changed = false;
        for (std::size_t reverse = context->block_count; reverse > 0U; --reverse) {
            const std::size_t b = reverse - 1U;
            const MachineBasicBlock* block = context->function->basic_blocks[b];
            RABlockLiveness* info = &context->blocks[b];
            for (std::size_t w = 0U; w < context->bitset_word_count; ++w) {
                new_out.words[w] = 0U;
                new_in.words[w] = 0U;
            }
            for (std::size_t s = 0U; s < block->successor_count; ++s) {
                const std::size_t successor_index =
                    ra_block_index(context, block->successors[s]);
                if (successor_index == context->block_count) {
                    ra_set_error(context, RAErrorKind::InvalidArgument,
                        "control-flow graph contains an unknown successor");
                    return false;
                }
                ra_set_union(&new_out, &context->blocks[successor_index].live_in);
            }
            for (std::size_t w = 0U; w < context->bitset_word_count; ++w) {
                new_in.words[w] = info->use.words[w]
                    | (new_out.words[w] & ~info->def.words[w]);
            }
            if (!ra_set_equal(&new_out, &info->live_out)
                || !ra_set_equal(&new_in, &info->live_in)) {
                ra_set_copy(&info->live_out, &new_out);
                ra_set_copy(&info->live_in, &new_in);
                changed = true;
            }
        }
    }

    for (std::size_t b = 0U; b < context->block_count; ++b) {
        const MachineBasicBlock* block = context->function->basic_blocks[b];
        RABitSet live{};
        if (!ra_set_allocate(context, &live)) {
            ra_set_error(context, RAErrorKind::AllocationFailure,
                "unable to allocate per-instruction liveness set");
            return false;
        }
        ra_set_copy(&live, &context->blocks[b].live_out);
        for (std::size_t reverse = block->instruction_count + 1U;
             reverse > 0U; --reverse) {
            const std::size_t j = reverse - 1U;
            const bool is_terminator = j == block->instruction_count;
            const MachineInstruction* instruction = is_terminator
                ? block->terminator : &block->instructions[j];
            if (instruction == nullptr) {
                continue;
            }
            RAInstructionLiveness* item = ra_find_instruction_mutable(
                context, block->id, j, is_terminator);
            if (item == nullptr) {
                ra_set_error(context, RAErrorKind::InvalidArgument,
                    "instruction liveness record is missing");
                return false;
            }
            ra_set_copy(&item->live_after, &live);
            for (std::size_t w = 0U; w < context->bitset_word_count; ++w) {
                instruction_uses.words[w] = 0U;
                instruction_definitions.words[w] = 0U;
            }
            (void)ra_instruction_effects(context, instruction,
                &instruction_uses, &instruction_definitions);
            for (std::size_t w = 0U; w < context->bitset_word_count; ++w) {
                live.words[w] = (live.words[w] & ~instruction_definitions.words[w])
                    | instruction_uses.words[w];
            }
            ra_set_copy(&item->live_before, &live);
        }
    }
    context->liveness_computed = true;
    return true;
}

const RABlockLiveness* ra_liveness_find_block(
    const RAFunctionContext* context,
    std::uint32_t block_id
) {
    if (context == nullptr || !context->liveness_computed) {
        return nullptr;
    }
    for (std::size_t i = 0U; i < context->block_count; ++i) {
        if (context->blocks[i].block_id == block_id) {
            return &context->blocks[i];
        }
    }
    return nullptr;
}

const RAInstructionLiveness* ra_liveness_find_instruction(
    const RAFunctionContext* context,
    std::uint32_t block_id,
    std::size_t instruction_index,
    bool is_terminator
) {
    if (context == nullptr || !context->liveness_computed) {
        return nullptr;
    }
    for (std::size_t i = 0U; i < context->instruction_count; ++i) {
        const RAInstructionLiveness* item = &context->instructions[i];
        if (item->block_id == block_id
            && item->instruction_index == instruction_index
            && item->is_terminator == is_terminator) {
            return item;
        }
    }
    return nullptr;
}

bool ra_liveness_contains(
    const RAFunctionContext* context,
    const RABitSet* set,
    std::uint32_t virtual_register_id
) {
    if (context == nullptr || !context->liveness_computed || set == nullptr) {
        return false;
    }
    const std::size_t index = ra_value_index(context, virtual_register_id);
    return index != context->value_count && ra_set_has(set, index);
}


static void ra_interference_add_edge(
    RAFunctionContext* context,
    std::size_t left,
    std::size_t right
) {
    if (left == right) {
        return;
    }
    ra_set_add(&context->interference[left], right);
    ra_set_add(&context->interference[right], left);
}

static void ra_interference_add_clique(
    RAFunctionContext* context,
    const RABitSet* live
) {
    for (std::size_t left = 0U; left < context->value_count; ++left) {
        if (!ra_set_has(live, left)) {
            continue;
        }
        for (std::size_t right = left + 1U;
             right < context->value_count; ++right) {
            if (ra_set_has(live, right)) {
                ra_interference_add_edge(context, left, right);
            }
        }
    }
}

bool ra_interference_build(RAFunctionContext* context) {
    if (context == nullptr || !context->initialized
        || context->function == nullptr) {
        return false;
    }
    if (!context->liveness_computed) {
        ra_set_error(context, RAErrorKind::LivenessNotComputed,
            "liveness must be computed before interference construction");
        return false;
    }
    if (context->interference_computed) {
        return true;
    }

    context->interference = nullptr;
    if (context->value_count != 0U) {
        void* memory = nullptr;
        if (!arena_allocate_array(context->arena, context->value_count,
                sizeof(RABitSet), alignof(RABitSet), &memory)) {
            ra_set_error(context, RAErrorKind::AllocationFailure,
                "unable to allocate interference graph rows");
            return false;
        }
        context->interference = static_cast<RABitSet*>(memory);
        for (std::size_t i = 0U; i < context->value_count; ++i) {
            if (!ra_set_allocate(context, &context->interference[i])) {
                ra_set_error(context, RAErrorKind::AllocationFailure,
                    "unable to allocate interference graph adjacency sets");
                return false;
            }
        }
    }

    // Values simultaneously live at an instruction boundary cannot share
    // one physical register. Build cliques for both sides of every instruction.
    for (std::size_t i = 0U; i < context->instruction_count; ++i) {
        const RAInstructionLiveness* live = &context->instructions[i];
        ra_interference_add_clique(context, &live->live_before);
        ra_interference_add_clique(context, &live->live_after);
    }

    // A newly defined value conflicts with every value that remains live
    // after the defining instruction. This also handles call-result vregs.
    for (std::size_t b = 0U; b < context->block_count; ++b) {
        const MachineBasicBlock* block = context->function->basic_blocks[b];
        for (std::size_t j = 0U; j <= block->instruction_count; ++j) {
            const bool is_terminator = j == block->instruction_count;
            const MachineInstruction* instruction = is_terminator
                ? block->terminator : &block->instructions[j];
            if (instruction == nullptr) {
                continue;
            }
            const RAInstructionLiveness* live = ra_liveness_find_instruction(
                context, block->id, j, is_terminator);
            if (live == nullptr) {
                ra_set_error(context, RAErrorKind::InvalidArgument,
                    "instruction liveness record is missing during interference construction");
                return false;
            }
            for (std::size_t definition = 0U;
                 definition < context->value_count; ++definition) {
                const std::uint32_t id =
                    context->values[definition].virtual_register_id;
                if (!ra_instruction_defines(instruction, id)) {
                    continue;
                }
                for (std::size_t live_index = 0U;
                     live_index < context->value_count; ++live_index) {
                    if (ra_set_has(&live->live_after, live_index)) {
                        ra_interference_add_edge(
                            context, definition, live_index);
                    }
                }
            }
        }
    }

    context->interference_computed = true;
    return true;
}

const RABitSet* ra_interference_neighbors(
    const RAFunctionContext* context,
    std::uint32_t virtual_register_id
) {
    if (context == nullptr || !context->interference_computed) {
        return nullptr;
    }
    const std::size_t index = ra_value_index(context, virtual_register_id);
    if (index == context->value_count) {
        return nullptr;
    }
    return &context->interference[index];
}

bool ra_interference_has_edge(
    const RAFunctionContext* context,
    std::uint32_t left_virtual_register_id,
    std::uint32_t right_virtual_register_id
) {
    if (context == nullptr || !context->interference_computed) {
        return false;
    }
    const std::size_t left = ra_value_index(context, left_virtual_register_id);
    const std::size_t right = ra_value_index(context, right_virtual_register_id);
    if (left == context->value_count || right == context->value_count
        || left == right) {
        return false;
    }
    return ra_set_has(&context->interference[left], right);
}

std::size_t ra_interference_degree(
    const RAFunctionContext* context,
    std::uint32_t virtual_register_id
) {
    const RABitSet* neighbors =
        ra_interference_neighbors(context, virtual_register_id);
    if (neighbors == nullptr) {
        return 0U;
    }
    std::size_t degree = 0U;
    for (std::size_t word = 0U; word < neighbors->word_count; ++word) {
        std::uint64_t bits = neighbors->words[word];
        while (bits != 0U) {
            degree += static_cast<std::size_t>(bits & 1U);
            bits >>= 1U;
        }
    }
    return degree;
}


bool ra_register_info(
    MachinePhysicalRegister reg,
    RARegisterInfo* result
) {
    if (result == nullptr) {
        return false;
    }

    const std::uint8_t raw = static_cast<std::uint8_t>(reg);
    std::uint8_t index = 0U;
    if (raw <= static_cast<std::uint8_t>(MachinePhysicalRegister::X30)) {
        index = raw;
    } else if (raw >= static_cast<std::uint8_t>(MachinePhysicalRegister::W0)
        && raw <= static_cast<std::uint8_t>(MachinePhysicalRegister::W30)) {
        index = static_cast<std::uint8_t>(raw
            - static_cast<std::uint8_t>(MachinePhysicalRegister::W0));
    } else {
        return false;
    }

    const bool caller_saved = index <= 18U || index == 30U;
    const bool callee_saved = index >= 19U && index <= 29U;
    const bool allocatable = index <= 17U || (index >= 19U && index <= 28U);
    result->x_view = static_cast<MachinePhysicalRegister>(index);
    result->w_view = static_cast<MachinePhysicalRegister>(
        static_cast<std::uint8_t>(MachinePhysicalRegister::W0) + index);
    result->architectural_index = index;
    result->allocatable = allocatable;
    result->caller_saved = caller_saved;
    result->callee_saved = callee_saved;
    result->reserved = !allocatable;
    return true;
}

bool ra_register_is_allocatable(MachinePhysicalRegister reg) {
    RARegisterInfo info{};
    return ra_register_info(reg, &info) && info.allocatable;
}

bool ra_register_is_caller_saved(MachinePhysicalRegister reg) {
    RARegisterInfo info{};
    return ra_register_info(reg, &info) && info.caller_saved;
}

bool ra_register_is_callee_saved(MachinePhysicalRegister reg) {
    RARegisterInfo info{};
    return ra_register_info(reg, &info) && info.callee_saved;
}

bool ra_register_view_for_type(
    MachinePhysicalRegister reg,
    MachineType type,
    MachinePhysicalRegister* result
) {
    if (result == nullptr || type == MachineType::Void) {
        return false;
    }
    RARegisterInfo info{};
    if (!ra_register_info(reg, &info)) {
        return false;
    }
    *result = machine_type_width(type) <= 32U ? info.w_view : info.x_view;
    return true;
}

static const MachineInstruction* ra_machine_instruction_at(
    const MachineFunction* function,
    const RAInstructionLiveness* liveness
) {
    if (function == nullptr || liveness == nullptr) {
        return nullptr;
    }
    for (std::size_t i = 0U; i < function->basic_block_count; ++i) {
        const MachineBasicBlock* block = function->basic_blocks[i];
        if (block->id != liveness->block_id) {
            continue;
        }
        if (liveness->is_terminator) {
            return block->terminator;
        }
        return liveness->instruction_index < block->instruction_count
            ? &block->instructions[liveness->instruction_index] : nullptr;
    }
    return nullptr;
}

static std::uint64_t ra_allocatable_register_mask(void) {
    std::uint64_t mask = 0U;
    for (std::uint8_t index = 0U; index <= 28U; ++index) {
        if (index == 18U) {
            continue;
        }
        mask |= (std::uint64_t{1U} << index);
    }
    return mask;
}

bool ra_register_constraints_compute(RAFunctionContext* context) {
    if (context == nullptr || !context->initialized) {
        return false;
    }
    if (!context->liveness_computed) {
        ra_set_error(context, RAErrorKind::LivenessNotComputed,
            "liveness must be computed before register constraints");
        return false;
    }
    if (context->register_constraints_computed) {
        return true;
    }

    const std::uint64_t allocatable_mask = ra_allocatable_register_mask();
    for (std::size_t value_index = 0U;
            value_index < context->value_count; ++value_index) {
        RAValue& value = context->values[value_index];
        std::uint64_t clobbered_mask = 0U;
        value.live_across_call = false;

        for (std::size_t instruction_index = 0U;
                instruction_index < context->instruction_count;
                ++instruction_index) {
            const RAInstructionLiveness& live =
                context->instructions[instruction_index];
            const MachineInstruction* instruction =
                ra_machine_instruction_at(context->function, &live);
            if (instruction == nullptr
                || (instruction->opcode != MachineOpcode::BL
                    && instruction->opcode != MachineOpcode::BLR)) {
                continue;
            }
            if (instruction->call_info == nullptr) {
                ra_set_error(context, RAErrorKind::InvalidArgument,
                    "call instruction is missing call metadata");
                return false;
            }
            if (ra_liveness_contains(context, &live.live_before,
                    value.virtual_register_id)
                && ra_liveness_contains(context, &live.live_after,
                    value.virtual_register_id)) {
                value.live_across_call = true;
                clobbered_mask |= instruction->call_info->caller_saved_gpr_mask;
            }
        }
        value.allowed_register_mask = allocatable_mask & ~clobbered_mask;
    }

    context->register_constraints_computed = true;
    return true;
}

std::uint64_t ra_value_allowed_register_mask(
    const RAFunctionContext* context,
    std::uint32_t virtual_register_id
) {
    if (context == nullptr || !context->register_constraints_computed) {
        return 0U;
    }
    const RAValue* value = ra_context_find_value_const(
        context, virtual_register_id);
    return value == nullptr ? 0U : value->allowed_register_mask;
}

bool ra_value_live_across_call(
    const RAFunctionContext* context,
    std::uint32_t virtual_register_id
) {
    if (context == nullptr || !context->register_constraints_computed) {
        return false;
    }
    const RAValue* value = ra_context_find_value_const(
        context, virtual_register_id);
    return value != nullptr && value->live_across_call;
}


static std::size_t ra_mask_population_count(std::uint64_t mask) {
    std::size_t count = 0U;
    while (mask != 0U) {
        count += static_cast<std::size_t>(mask & 1U);
        mask >>= 1U;
    }
    return count;
}

static bool ra_value_is_active(
    const bool* removed,
    std::size_t index
) {
    return !removed[index];
}

static std::size_t ra_active_degree(
    const RAFunctionContext* context,
    const bool* removed,
    std::size_t value_index
) {
    std::size_t degree = 0U;
    const RABitSet* neighbors = &context->interference[value_index];
    for (std::size_t i = 0U; i < context->value_count; ++i) {
        if (ra_value_is_active(removed, i) && ra_set_has(neighbors, i)) {
            ++degree;
        }
    }
    return degree;
}

bool ra_register_assignment_compute(RAFunctionContext* context) {
    if (context == nullptr || !context->initialized) {
        return false;
    }
    if (!context->liveness_computed) {
        ra_set_error(context, RAErrorKind::LivenessNotComputed,
            "liveness must be computed before register assignment");
        return false;
    }
    if (!context->interference_computed) {
        ra_set_error(context, RAErrorKind::InterferenceNotComputed,
            "interference graph must be built before register assignment");
        return false;
    }
    if (!context->register_constraints_computed) {
        ra_set_error(context, RAErrorKind::RegisterConstraintsNotComputed,
            "register constraints must be computed before register assignment");
        return false;
    }
    if (context->register_assignment_computed) {
        return true;
    }

    const std::size_t count = context->value_count;
    if (count == 0U) {
        context->register_assignment_computed = true;
        return true;
    }

    void* order_memory = nullptr;
    void* removed_memory = nullptr;
    if (!arena_allocate_array(context->arena, count, sizeof(std::size_t),
            alignof(std::size_t), &order_memory)
        || !arena_allocate_array(context->arena, count, sizeof(bool),
            alignof(bool), &removed_memory)) {
        ra_set_error(context, RAErrorKind::AllocationFailure,
            "unable to allocate graph-coloring work arrays");
        return false;
    }
    std::size_t* order = static_cast<std::size_t*>(order_memory);
    bool* removed = static_cast<bool*>(removed_memory);
    for (std::size_t i = 0U; i < count; ++i) {
        removed[i] = false;
        context->values[i].location_kind = RAValueLocationKind::Unassigned;
        context->values[i].spill_required = false;
    }

    // Simplify: remove a node whose remaining degree is below its
    // individual number of legal colors. If none exists, choose a
    // high-degree potential spill and let the select phase decide.
    for (std::size_t stack_size = 0U; stack_size < count; ++stack_size) {
        std::size_t selected = count;
        std::size_t selected_degree = 0U;
        for (std::size_t i = 0U; i < count; ++i) {
            if (removed[i]) {
                continue;
            }
            const std::size_t degree =
                ra_active_degree(context, removed, i);
            const std::size_t color_count = ra_mask_population_count(
                context->values[i].allowed_register_mask);
            if (degree < color_count) {
                selected = i;
                selected_degree = degree;
                break;
            }
            if (selected == count || degree > selected_degree) {
                selected = i;
                selected_degree = degree;
            }
        }
        if (selected == count) {
            ra_set_error(context, RAErrorKind::InvalidArgument,
                "graph-coloring simplify phase could not select a node");
            return false;
        }
        order[stack_size] = selected;
        removed[selected] = true;
    }

    // Select: assign a legal register not used by an already-colored
    // interfering neighbor. W/X view is chosen from the virtual register type.
    for (std::size_t reverse = count; reverse > 0U; --reverse) {
        const std::size_t value_index = order[reverse - 1U];
        RAValue* value = &context->values[value_index];
        std::uint64_t available = value->allowed_register_mask;
        const RABitSet* neighbors = &context->interference[value_index];
        for (std::size_t neighbor = 0U; neighbor < count; ++neighbor) {
            if (!ra_set_has(neighbors, neighbor)) {
                continue;
            }
            const RAValue* neighbor_value = &context->values[neighbor];
            if (neighbor_value->location_kind
                != RAValueLocationKind::PhysicalRegister) {
                continue;
            }
            RARegisterInfo info{};
            if (!ra_register_info(neighbor_value->physical_register, &info)) {
                ra_set_error(context, RAErrorKind::InvalidArgument,
                    "colored neighbor has an invalid physical register");
                return false;
            }
            available &= ~(std::uint64_t{1U} << info.architectural_index);
        }

        if (available == 0U) {
            value->location_kind = RAValueLocationKind::Unassigned;
            value->spill_required = true;
            ++context->spill_count;
            continue;
        }

        std::uint8_t selected_register = 0U;
        while ((available & (std::uint64_t{1U} << selected_register)) == 0U) {
            ++selected_register;
        }
        const MachinePhysicalRegister x_register =
            static_cast<MachinePhysicalRegister>(selected_register);
        if (!ra_register_view_for_type(x_register, value->type,
                &value->physical_register)) {
            ra_set_error(context, RAErrorKind::InvalidArgument,
                "unable to select a register view for virtual-register type");
            return false;
        }
        value->location_kind = RAValueLocationKind::PhysicalRegister;
    }

    context->register_assignment_computed = true;
    return true;
}


bool ra_spill_slots_allocate(RAFunctionContext* context) {
    if (context == nullptr || !context->initialized) {
        return false;
    }
    if (!context->register_assignment_computed) {
        ra_set_error(context, RAErrorKind::RegisterAssignmentNotComputed,
            "register assignment must be computed before spill slots are allocated");
        return false;
    }
    if (context->spill_slots_computed) {
        return true;
    }

    std::size_t required_spills = 0U;
    for (std::size_t i = 0U; i < context->value_count; ++i) {
        const RAValue& value = context->values[i];
        if (value.spill_required) {
            if (value.width == 0U || value.width > 64U
                || (value.width % 8U) != 0U) {
                ra_set_error(context, RAErrorKind::InvalidArgument,
                    "spilled value has an unsupported width");
                return false;
            }
            ++required_spills;
        }
    }
    if (required_spills != context->spill_count) {
        ra_set_error(context, RAErrorKind::InvalidArgument,
            "spill count does not match the number of spill-required values");
        return false;
    }

    for (std::size_t i = 0U; i < context->value_count; ++i) {
        RAValue* value = &context->values[i];
        if (!value->spill_required) {
            continue;
        }
        const std::uint64_t size =
            static_cast<std::uint64_t>(value->width / 8U);
        const std::uint32_t alignment =
            static_cast<std::uint32_t>(size);
        MachineFrameIndex frame_index{};
        if (!machine_function_add_stack_object(context->module,
                context->function, size, alignment,
                MachineStackObjectKind::Spill, &frame_index)) {
            ra_set_error(context, RAErrorKind::AllocationFailure,
                "unable to allocate a stack spill object");
            return false;
        }
        value->spill_slot = frame_index;
        value->location_kind = RAValueLocationKind::SpillSlot;
    }

    context->spill_slots_computed = true;
    return true;
}


struct RASpillRewriteEntry {
    std::uint32_t original_id;
    std::uint32_t temporary_id;
    const RAValue* value;
    bool uses;
    bool defines;
    bool replace_definition;
};

static MachineOpcode ra_spill_load_opcode(MachineType type) {
    switch (type) {
        case MachineType::I8: return MachineOpcode::LDRSB;
        case MachineType::U8:
        case MachineType::Bool: return MachineOpcode::LDRB;
        case MachineType::I16: return MachineOpcode::LDRSH;
        case MachineType::U16: return MachineOpcode::LDRH;
        case MachineType::I32:
        case MachineType::U32:
        case MachineType::I64:
        case MachineType::U64:
        case MachineType::Ptr: return MachineOpcode::LDR;
        case MachineType::Void: return MachineOpcode::RET;
    }
    return MachineOpcode::RET;
}

static MachineOpcode ra_spill_store_opcode(MachineType type) {
    switch (type) {
        case MachineType::I8:
        case MachineType::U8:
        case MachineType::Bool: return MachineOpcode::STRB;
        case MachineType::I16:
        case MachineType::U16: return MachineOpcode::STRH;
        case MachineType::I32:
        case MachineType::U32:
        case MachineType::I64:
        case MachineType::U64:
        case MachineType::Ptr: return MachineOpcode::STR;
        case MachineType::Void: return MachineOpcode::RET;
    }
    return MachineOpcode::RET;
}

static bool ra_spill_rewrite_register(
    MachineRegisterOperand* reg,
    const RASpillRewriteEntry* entries,
    std::size_t entry_count
) {
    if (!reg->is_virtual) {
        return true;
    }
    for (std::size_t i = 0U; i < entry_count; ++i) {
        if (entries[i].original_id == reg->virtual_register_id) {
            reg->virtual_register_id = entries[i].temporary_id;
            return true;
        }
    }
    return true;
}

static bool ra_spill_rewrite_operand(
    MachineOperand* operand,
    const RASpillRewriteEntry* entries,
    std::size_t entry_count
) {
    if (operand->kind == MachineOperandKind::VirtualRegister) {
        for (std::size_t i = 0U; i < entry_count; ++i) {
            if (entries[i].original_id == operand->data.reg.virtual_register_id) {
                operand->data.reg.virtual_register_id = entries[i].temporary_id;
                return true;
            }
        }
    } else if (operand->kind == MachineOperandKind::Memory) {
        MachineMemoryOperand* memory = &operand->data.memory;
        if (memory->base_kind == MachineMemoryBaseKind::Register
            && !ra_spill_rewrite_register(&memory->base, entries, entry_count)) {
            return false;
        }
        if (memory->offset_kind == MachineMemoryOffsetKind::Register
            && !ra_spill_rewrite_register(&memory->register_offset,
                entries, entry_count)) {
            return false;
        }
    }
    return true;
}

static bool ra_spill_rewrite_one_instruction(
    RAFunctionContext* context,
    MachineBasicBlock* block,
    const MachineInstruction* original,
    MachineInstruction* output,
    std::size_t* output_count,
    bool is_terminator
) {
    RASpillRewriteEntry* entries = nullptr;
    if (context->value_count != 0U) {
        void* memory = nullptr;
        if (!arena_allocate_array(context->arena, context->value_count,
                sizeof(RASpillRewriteEntry), alignof(RASpillRewriteEntry),
                &memory)) {
            return false;
        }
        entries = static_cast<RASpillRewriteEntry*>(memory);
    }
    std::size_t entry_count = 0U;
    for (std::size_t i = 0U; i < context->value_count; ++i) {
        const RAValue* value = &context->values[i];
        if (!value->spill_required) {
            continue;
        }
        const bool uses = ra_instruction_uses(original,
            value->virtual_register_id);
        const bool defines = ra_instruction_defines(original,
            value->virtual_register_id);
        if (!uses && !defines) {
            continue;
        }
        std::uint32_t temporary_id = value->virtual_register_id;
        const bool arg_definition = original->opcode == MachineOpcode::ARG
            && defines && !uses;
        if (!arg_definition
            && !machine_function_create_virtual_register(context->module,
                context->function, value->type, &temporary_id)) {
            return false;
        }
        entries[entry_count] = RASpillRewriteEntry{
            value->virtual_register_id, temporary_id, value, uses, defines,
            !arg_definition && defines
        };
        ++entry_count;
    }

    for (std::size_t i = 0U; i < entry_count; ++i) {
        if (!entries[i].uses) {
            continue;
        }
        const MachineOperand load_operands[] = {
            machine_operand_vreg(entries[i].temporary_id),
            machine_operand_memory_frame_index(entries[i].value->spill_slot.id,
                MachineMemoryOffsetKind::None, 0, MachineRegisterOperand{},
                MachineAddressingMode::Offset)
        };
        const MachineInstruction load = machine_instruction(
            ra_spill_load_opcode(entries[i].value->type), load_operands, 2U);
        if (!machine_block_append_instruction(context->module, block, &load)) {
            return false;
        }
        ++(*output_count);
    }

    MachineInstruction rewritten = *original;
    for (std::uint8_t i = 0U; i < rewritten.operand_count; ++i) {
        if (!ra_spill_rewrite_operand(&rewritten.operands[i], entries,
                entry_count)) {
            return false;
        }
    }
    if (rewritten.call_info != nullptr) {
        for (std::size_t i = 0U; i < rewritten.call_info->argument_count; ++i) {
            for (std::size_t j = 0U; j < entry_count; ++j) {
                if (rewritten.call_info->arguments[i].virtual_register_id
                    == entries[j].original_id) {
                    rewritten.call_info->arguments[i].virtual_register_id =
                        entries[j].temporary_id;
                    break;
                }
            }
        }
        for (std::size_t j = 0U; j < entry_count; ++j) {
            if (rewritten.call_info->has_result
                && rewritten.call_info->result_virtual_register_id
                    == entries[j].original_id) {
                rewritten.call_info->result_virtual_register_id =
                    entries[j].temporary_id;
                break;
            }
        }
    }

    if (is_terminator) {
        // Terminators cannot define values in the current Machine IR.
        *output = rewritten;
        return true;
    }
    if (!machine_block_append_instruction(context->module, block, &rewritten)) {
        return false;
    }
    ++(*output_count);

    for (std::size_t i = 0U; i < entry_count; ++i) {
        if (!entries[i].defines) {
            continue;
        }
        const MachineOperand store_operands[] = {
            machine_operand_vreg(entries[i].temporary_id),
            machine_operand_memory_frame_index(entries[i].value->spill_slot.id,
                MachineMemoryOffsetKind::None, 0, MachineRegisterOperand{},
                MachineAddressingMode::Offset)
        };
        const MachineInstruction store = machine_instruction(
            ra_spill_store_opcode(entries[i].value->type), store_operands, 2U);
        if (!machine_block_append_instruction(context->module, block, &store)) {
            return false;
        }
        ++(*output_count);
    }
    return true;
}

bool ra_spill_code_rewrite(RAFunctionContext* context) {
    if (context == nullptr || !context->initialized
        || context->module == nullptr || context->function == nullptr) {
        return false;
    }
    if (context->spill_code_rewritten) {
        ra_set_error(context, RAErrorKind::SpillCodeAlreadyRewritten,
            "spill code has already been rewritten for this allocation context");
        return false;
    }
    if (!context->spill_slots_computed) {
        ra_set_error(context, RAErrorKind::SpillSlotsNotComputed,
            "spill slots must be allocated before spill-code rewriting");
        return false;
    }
    for (std::size_t i = 0U; i < context->value_count; ++i) {
        if (context->values[i].spill_required
            && context->values[i].location_kind != RAValueLocationKind::SpillSlot) {
            ra_set_error(context, RAErrorKind::InvalidArgument,
                "spilled virtual register has no allocated spill slot");
            return false;
        }
    }

    // Rebuild each block's instruction array in place through the arena-backed
    // Machine IR append API. Original arrays remain valid until arena teardown.
    for (std::size_t b = 0U; b < context->function->basic_block_count; ++b) {
        MachineBasicBlock* block = context->function->basic_blocks[b];
        MachineInstruction* original_instructions = block->instructions;
        const std::size_t original_count = block->instruction_count;
        MachineInstruction* original_terminator = block->terminator;
        block->instructions = nullptr;
        block->instruction_count = 0U;
        block->instruction_capacity = 0U;
        block->terminator = nullptr;
        for (std::size_t i = 0U; i < original_count; ++i) {
            MachineInstruction ignored{};
            std::size_t emitted = 0U;
            if (!ra_spill_rewrite_one_instruction(context, block,
                    &original_instructions[i], &ignored, &emitted, false)) {
                return false;
            }
        }
        if (original_terminator != nullptr) {
            MachineInstruction rewritten{};
            std::size_t emitted = 0U;
            // Reloads for terminator uses are appended before installing the
            // terminator; a terminator itself is never moved or replaced by a block.
            if (!ra_spill_rewrite_one_instruction(context, block,
                    original_terminator, &rewritten, &emitted, true)
                || !machine_block_set_terminator(context->module, block,
                    &rewritten)) {
                return false;
            }
        }
    }
    // Non-parameter spilled values are now represented exclusively by
    // instruction-local temporaries and their spill slots. Remove their dead
    // original virtual-register declarations so Machine IR verification does
    // not require definitions for values that no longer occur in the IR.
    std::size_t retained_register_count = 0U;
    for (std::size_t i = 0U; i < context->function->virtual_register_count; ++i) {
        const MachineVirtualRegister value =
            context->function->virtual_registers[i];
        const RAValue* allocation = ra_context_find_value_const(context, value.id);
        bool still_referenced = false;
        if (allocation != nullptr && allocation->spill_required) {
            for (std::size_t b = 0U;
                 b < context->function->basic_block_count; ++b) {
                const MachineBasicBlock* block =
                    context->function->basic_blocks[b];
                for (std::size_t j = 0U; j <= block->instruction_count; ++j) {
                    const MachineInstruction* instruction =
                        j == block->instruction_count
                            ? block->terminator : &block->instructions[j];
                    if (instruction != nullptr
                        && (ra_instruction_uses(instruction, value.id)
                            || ra_instruction_defines(instruction, value.id))) {
                        still_referenced = true;
                        break;
                    }
                }
                if (still_referenced) {
                    break;
                }
            }
        } else {
            still_referenced = true;
        }
        if (still_referenced) {
            context->function->virtual_registers[retained_register_count] = value;
            ++retained_register_count;
        }
    }
    context->function->virtual_register_count = retained_register_count;

    context->spill_code_rewritten = true;
    // Liveness, interference, and colors describe the pre-rewrite function.
    // Discard this context and initialize a fresh one before the next allocation.
    return true;
}



static bool ra_apply_register_operand(
    RAFunctionContext* context,
    MachineOperand* operand
) {
    if (operand->kind == MachineOperandKind::VirtualRegister) {
        const RAValue* value = ra_context_find_value_const(
            context, operand->data.reg.virtual_register_id);
        if (value == nullptr
            || value->location_kind != RAValueLocationKind::PhysicalRegister
            || !machine_physical_register_valid(value->physical_register)) {
            ra_set_error(context, RAErrorKind::RegisterAssignmentNotComputed,
                "virtual-register operand has no final physical-register assignment");
            return false;
        }
        operand->kind = MachineOperandKind::PhysicalRegister;
        operand->data.reg = machine_register_preg(value->physical_register);
        return true;
    }
    if (operand->kind == MachineOperandKind::Memory) {
        MachineMemoryOperand* memory = &operand->data.memory;
        if (memory->base_kind == MachineMemoryBaseKind::Register
            && memory->base.is_virtual) {
            MachineOperand base{};
            base.kind = MachineOperandKind::VirtualRegister;
            base.data.reg = memory->base;
            if (!ra_apply_register_operand(context, &base)) {
                return false;
            }
            memory->base = base.data.reg;
        }
        if (memory->offset_kind == MachineMemoryOffsetKind::Register
            && memory->register_offset.is_virtual) {
            MachineOperand offset{};
            offset.kind = MachineOperandKind::VirtualRegister;
            offset.data.reg = memory->register_offset;
            if (!ra_apply_register_operand(context, &offset)) {
                return false;
            }
            memory->register_offset = offset.data.reg;
        }
    }
    return true;
}

bool ra_apply_physical_registers(RAFunctionContext* context) {
    if (context == nullptr || !context->initialized) {
        return false;
    }
    if (!context->register_assignment_computed || context->spill_count != 0U) {
        ra_set_error(context, RAErrorKind::RegisterAssignmentNotComputed,
            "a converged, spill-free register assignment is required");
        return false;
    }
    if (context->physical_registers_applied) {
        return true;
    }
    if (context->function->registers_allocated) {
        ra_set_error(context, RAErrorKind::InvalidArgument,
            "Machine IR function already has physical register assignments applied");
        return false;
    }
    for (std::size_t i = 0U; i < context->value_count; ++i) {
        if (context->values[i].location_kind
                != RAValueLocationKind::PhysicalRegister
            || context->values[i].spill_required) {
            ra_set_error(context, RAErrorKind::RegisterAssignmentNotComputed,
                "not every virtual register has a physical register assignment");
            return false;
        }
    }

    for (std::size_t block_index = 0U;
            block_index < context->function->basic_block_count; ++block_index) {
        MachineBasicBlock* block = context->function->basic_blocks[block_index];
        for (std::size_t instruction_index = 0U;
                instruction_index <= block->instruction_count; ++instruction_index) {
            MachineInstruction* instruction = instruction_index
                    == block->instruction_count
                ? block->terminator : &block->instructions[instruction_index];
            for (std::uint8_t operand_index = 0U;
                    operand_index < instruction->operand_count; ++operand_index) {
                if (!ra_apply_register_operand(context,
                        &instruction->operands[operand_index])) {
                    return false;
                }
            }
            if (instruction->call_info != nullptr) {
                MachineCallInfo* call = instruction->call_info;
                for (std::size_t argument_index = 0U;
                        argument_index < call->argument_count; ++argument_index) {
                    MachineCallArgument& argument = call->arguments[argument_index];
                    const RAValue* value = ra_context_find_value_const(
                        context, argument.virtual_register_id);
                    if (value == nullptr
                        || value->location_kind
                            != RAValueLocationKind::PhysicalRegister) {
                        ra_set_error(context,
                            RAErrorKind::RegisterAssignmentNotComputed,
                            "call argument has no final physical-register assignment");
                        return false;
                    }
                    argument.assigned_source_register = value->physical_register;
                    argument.source_register_assigned = true;
                }
                if (call->has_result) {
                    const RAValue* value = ra_context_find_value_const(
                        context, call->result_virtual_register_id);
                    if (value == nullptr
                        || value->location_kind
                            != RAValueLocationKind::PhysicalRegister) {
                        ra_set_error(context,
                            RAErrorKind::RegisterAssignmentNotComputed,
                            "call result has no final physical-register assignment");
                        return false;
                    }
                    call->result_destination_register = value->physical_register;
                    call->result_destination_assigned = true;
                }
            }
        }
    }

    context->function->registers_allocated = true;
    MachineIRError verify_error{};
    if (!machine_verify_module(context->module, &verify_error)) {
        context->function->registers_allocated = false;
        ra_set_error(context, RAErrorKind::MachineIRVerificationFailed,
            verify_error.message);
        return false;
    }
    context->physical_registers_applied = true;
    return true;
}


bool ra_allocate_function(
    Arena* arena,
    MachineModule* module,
    MachineFunction* function,
    std::size_t max_iterations,
    RAFunctionAllocationResult* result
) {
    if (result == nullptr) {
        return false;
    }
    result->final_context = RAFunctionContext{};
    result->iteration_count = 0U;
    result->converged = false;
    result->error = RAError{RAErrorKind::None, {}};

    if (arena == nullptr || module == nullptr || function == nullptr
        || max_iterations == 0U) {
        result->error = RAError{RAErrorKind::InvalidArgument,
            "invalid allocation driver arguments or zero iteration limit"};
        return false;
    }

    for (std::size_t attempt = 0U; attempt < max_iterations; ++attempt) {
        const std::size_t iteration = attempt + 1U;
        RAFunctionContext context{};
        if (!ra_context_init(&context, arena, module, function)) {
            result->error = context.error;
            return false;
        }
        if (!ra_liveness_compute(&context)
            || !ra_interference_build(&context)
            || !ra_register_constraints_compute(&context)
            || !ra_register_assignment_compute(&context)) {
            result->error = context.error;
            return false;
        }
        result->iteration_count = iteration;

        if (context.spill_count == 0U) {
            result->final_context = context;
            result->converged = true;
            return true;
        }

        if (iteration == max_iterations) {
            result->error = RAError{RAErrorKind::ConvergenceLimitExceeded,
                "register allocation reached its iteration limit with spills remaining"};
            return false;
        }

        if (!ra_spill_slots_allocate(&context)
            || !ra_spill_code_rewrite(&context)) {
            result->error = context.error;
            return false;
        }

        MachineIRError verify_error{};
        if (!machine_verify_module(module, &verify_error)) {
            result->error = RAError{RAErrorKind::MachineIRVerificationFailed,
                verify_error.message};
            return false;
        }
    }

    result->error = RAError{RAErrorKind::ConvergenceLimitExceeded,
        "register allocation did not converge"};
    return false;
}
