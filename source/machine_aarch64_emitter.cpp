#include "machine_aarch64_emitter.hpp"

#include "machine_abi.hpp"
#include "arena.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdarg>
#include <limits>

namespace {

struct EmitContext {
    FILE* output;
    const MachineModule* module;
    const MachineFunction* function;
    const MachineFrameLayout* frame;
    MachineAArch64EmissionError* error;
    std::uint32_t function_index;
    std::uint32_t block_id;
    std::size_t instruction_index;
};

void fail(EmitContext* c, std::string_view message) {
    if (c == nullptr || c->error == nullptr || !c->error->message.empty()) return;
    c->error->message = message;
    c->error->function_index = c->function_index;
    c->error->block_id = c->block_id;
    c->error->instruction_index = c->instruction_index;
}

bool out(EmitContext* c, const char* format, ...) {
    if (c == nullptr || c->output == nullptr) return false;
    va_list args;
    va_start(args, format);
    const int result = std::vfprintf(c->output, format, args);
    va_end(args);
    if (result < 0) {
        fail(c, "failed while writing AArch64 assembly");
        return false;
    }
    return true;
}

bool write_name(EmitContext* c, std::string_view name) {
    if (name.empty() || name.find('\0') != std::string_view::npos) {
        fail(c, "empty or invalid symbol name");
        return false;
    }
    return out(c, "%.*s", static_cast<int>(name.size()), name.data());
}

bool reg_name(EmitContext* c, MachinePhysicalRegister r) {
    if (!machine_physical_register_valid(r)) {
        fail(c, "invalid physical register operand");
        return false;
    }
    const auto v = static_cast<std::uint8_t>(r);
    if (v <= 30U) return out(c, "x%u", static_cast<unsigned>(v));
    if (v <= 61U) return out(c, "w%u", static_cast<unsigned>(v - 31U));
    if (r == MachinePhysicalRegister::SP) return out(c, "sp");
    if (r == MachinePhysicalRegister::WSP) return out(c, "wsp");
    if (r == MachinePhysicalRegister::XZR) return out(c, "xzr");
    return out(c, "wzr");
}

bool operand_reg(EmitContext* c, const MachineOperand& op) {
    if (op.kind != MachineOperandKind::PhysicalRegister) {
        fail(c, "code emission requires allocated physical-register operands");
        return false;
    }
    return reg_name(c, op.data.reg.physical_register);
}

bool reg_alias_view(EmitContext* c, std::uint8_t alias, bool is64) {
    if (alias > 30U) return false;
    return out(c, "%c%u", is64 ? 'x' : 'w', static_cast<unsigned>(alias));
}

const MachineFrameObjectLayout* frame_object(
    const MachineFrameLayout* frame, std::uint32_t id
) {
    if (frame == nullptr) return nullptr;
    for (std::size_t i = 0U; i < frame->object_count; ++i) {
        if (frame->objects[i].frame_index.id == id) return &frame->objects[i];
    }
    return nullptr;
}

bool frame_offset(EmitContext* c, std::uint32_t id, std::uint64_t* offset) {
    const auto* object = frame_object(c->frame, id);
    if (object == nullptr || offset == nullptr) {
        fail(c, "instruction references an unknown frame index");
        return false;
    }
    *offset = object->stack_pointer_offset;
    return true;
}

const MachineIncomingArgumentLayout* incoming_layout(
    const MachineFrameLayout* frame, std::uint32_t index
) {
    if (frame == nullptr) return nullptr;
    for (std::size_t i = 0U; i < frame->incoming_argument_count; ++i) {
        if (frame->incoming_arguments[i].parameter_index == index)
            return &frame->incoming_arguments[i];
    }
    return nullptr;
}

bool emit_materialize_u64(EmitContext* c, MachinePhysicalRegister dst, std::uint64_t value) {
    bool emitted = false;
    for (unsigned shift = 0U; shift < 64U; shift += 16U) {
        const std::uint64_t part = (value >> shift) & UINT64_C(0xffff);
        if (part == 0U && emitted) continue;
        if (!out(c, "    %s ", emitted ? "movk" : "movz")
            || !reg_name(c, dst) || !out(c, ", #%llu", static_cast<unsigned long long>(part))) return false;
        if (shift != 0U && !out(c, ", lsl #%u", shift)) return false;
        if (!out(c, "\n")) return false;
        emitted = true;
    }
    return true;
}

bool emit_add_constant(EmitContext* c, MachinePhysicalRegister dst,
    MachinePhysicalRegister base, std::uint64_t amount, bool subtract) {
    if (amount == 0U) {
        if (dst == base) return true;
        return out(c, "    mov ") && reg_name(c, dst) && out(c, ", ")
            && reg_name(c, base) && out(c, "\n");
    }
    constexpr std::uint64_t maximum_single_immediate = UINT64_C(4095) * UINT64_C(4096);
    if (amount > maximum_single_immediate) {
        if (dst == MachinePhysicalRegister::X30 && base == MachinePhysicalRegister::X30) {
            fail(c, "cannot synthesize a large add when X30 is both source and destination");
            return false;
        }
        const MachinePhysicalRegister scratch = dst == MachinePhysicalRegister::X30
            ? MachinePhysicalRegister::X30
            : (base == MachinePhysicalRegister::X30
                ? MachinePhysicalRegister::X29 : MachinePhysicalRegister::X30);
        if (!emit_materialize_u64(c, scratch, amount)
            || !out(c, "    %s ", subtract ? "sub" : "add")
            || !reg_name(c, dst) || !out(c, ", ") || !reg_name(c, base)
            || !out(c, ", ") || !reg_name(c, scratch) || !out(c, "\n")) return false;
        return true;
    }
    bool first = true;
    while (amount != 0U) {
        std::uint64_t chunk = 0U;
        bool shifted = false;
        if (amount >= 4096U) {
            const std::uint64_t units = amount / 4096U;
            const std::uint64_t take = units > 4095U ? 4095U : units;
            chunk = take;
            amount -= take * 4096U;
            shifted = true;
        } else {
            chunk = amount > 4095U ? 4095U : amount;
            amount -= chunk;
        }
        if (!out(c, "    %s ", subtract ? "sub" : "add")
            || !reg_name(c, dst) || !out(c, ", ")
            || !reg_name(c, first ? base : dst)
            || !out(c, ", #%llu%s\n", static_cast<unsigned long long>(chunk),
                shifted ? ", lsl #12" : "")) return false;
        first = false;
    }
    return true;
}

const char* memory_mnemonic(MachineOpcode opcode, const MachineMemoryOperand& mem) {
    const bool unscaled = mem.base_kind == MachineMemoryBaseKind::Register
        && mem.offset_kind == MachineMemoryOffsetKind::Immediate
        && mem.addressing_mode == MachineAddressingMode::Offset
        && mem.immediate_offset < 0;
    if (!unscaled) {
        switch (opcode) {
            case MachineOpcode::LDRB: return "ldrb"; case MachineOpcode::LDRH: return "ldrh";
            case MachineOpcode::LDR: return "ldr"; case MachineOpcode::LDRSB: return "ldrsb";
            case MachineOpcode::LDRSH: return "ldrsh"; case MachineOpcode::LDRSW: return "ldrsw";
            case MachineOpcode::STRB: return "strb"; case MachineOpcode::STRH: return "strh";
            case MachineOpcode::STR: return "str"; default: return "";
        }
    }
    switch (opcode) {
        case MachineOpcode::LDRB: return "ldurb";
        case MachineOpcode::LDRH: return "ldurh";
        case MachineOpcode::LDR: return "ldur";
        case MachineOpcode::LDRSB: return "ldursb";
        case MachineOpcode::LDRSH: return "ldursh";
        case MachineOpcode::LDRSW: return "ldursw";
        case MachineOpcode::STRB: return "sturb";
        case MachineOpcode::STRH: return "sturh";
        case MachineOpcode::STR: return "stur";
        default: return "";
    }
}

bool emit_memory(EmitContext* c, const MachineMemoryOperand& mem,
    MachineOpcode opcode, MachinePhysicalRegister value_reg) {
    MachinePhysicalRegister base = MachinePhysicalRegister::SP;
    std::uint64_t offset = 0U;
    if (mem.base_kind == MachineMemoryBaseKind::Register) {
        if (mem.base.is_virtual) {
            fail(c, "unallocated virtual memory base reached code emission");
            return false;
        }
        base = mem.base.physical_register;
    } else if (!frame_offset(c, mem.frame_index.id, &offset)) {
        return false;
    }
    const bool frame_base = mem.base_kind == MachineMemoryBaseKind::FrameIndex;
    if (mem.offset_kind == MachineMemoryOffsetKind::Immediate) {
        const std::int64_t delta = mem.immediate_offset;
        if (frame_base) {
            if (delta < 0) {
                const std::uint64_t magnitude = static_cast<std::uint64_t>(-(delta + 1)) + 1U;
                if (magnitude > offset) { fail(c, "frame memory offset underflows"); return false; }
                offset -= magnitude;
            } else {
                const std::uint64_t add = static_cast<std::uint64_t>(delta);
                if (offset > UINT64_MAX - add) { fail(c, "frame memory offset overflows"); return false; }
                offset += add;
            }
        } else if (mem.addressing_mode == MachineAddressingMode::Offset && delta >= 0) {
            offset = static_cast<std::uint64_t>(delta);
        }
    }
    const unsigned access = (opcode == MachineOpcode::LDRB || opcode == MachineOpcode::LDRSB
        || opcode == MachineOpcode::STRB) ? 1U
        : (opcode == MachineOpcode::LDRH || opcode == MachineOpcode::LDRSH
            || opcode == MachineOpcode::STRH) ? 2U
        : (opcode == MachineOpcode::LDRSW) ? 4U
        : (opcode == MachineOpcode::LDR || opcode == MachineOpcode::STR)
            ? (machine_physical_register_is_64_bit(value_reg) ? 8U : 4U) : 0U;
    if (access == 0U) { fail(c, "unsupported memory opcode"); return false; }

    if (mem.offset_kind == MachineMemoryOffsetKind::Register) {
        if (frame_base || mem.register_offset.is_virtual
            || mem.addressing_mode != MachineAddressingMode::Offset) {
            fail(c, "register-offset addressing requires allocated registers and offset mode");
            return false;
        }
        if (!out(c, "[" ) || !reg_name(c, base) || !out(c, ", ")
            || !reg_name(c, mem.register_offset.physical_register)) return false;
        if (!machine_physical_register_is_64_bit(mem.register_offset.physical_register)
            && !out(c, ", uxtw")) return false;
        return out(c, "]");
    }

    if (!out(c, "[")) return false;
    if (frame_base) {
        if (!out(c, "sp")) return false;
        if (offset % access != 0U || offset / access > 4095U) {
            fail(c, "frame memory offset is outside the directly encodable AArch64 scaled range");
            return false;
        }
        if (!out(c, ", #%llu]", static_cast<unsigned long long>(offset))) return false;
        return true;
    }
    if (!reg_name(c, base)) return false;
    if (mem.offset_kind == MachineMemoryOffsetKind::Immediate
        && mem.addressing_mode != MachineAddressingMode::Offset) {
        const std::int64_t delta = mem.immediate_offset;
        if (delta < -256 || delta > 255) {
            fail(c, "pre/post-indexed memory offset is outside the signed imm9 range");
            return false;
        }
        if (mem.addressing_mode == MachineAddressingMode::PostIndexed) {
            return out(c, "], #%lld", static_cast<long long>(delta));
        }
        return out(c, ", #%lld]!", static_cast<long long>(delta));
    }
    if (mem.offset_kind == MachineMemoryOffsetKind::Immediate && mem.immediate_offset < 0) {
        if (mem.immediate_offset < -256) {
            fail(c, "unscaled memory offset is outside the signed imm9 range");
            return false;
        }
        return out(c, ", #%lld]", static_cast<long long>(mem.immediate_offset));
    }
    if (offset % access != 0U || offset / access > 4095U) {
        fail(c, "memory offset is outside the directly encodable AArch64 scaled range");
        return false;
    }
    return out(c, ", #%llu]", static_cast<unsigned long long>(offset));
}

bool emit_condition(EmitContext* c, MachineCondition cond) {
    static constexpr const char* names[] = {
        "eq", "ne", "lt", "le", "gt", "ge", "lo", "ls", "hi", "hs"
    };
    const auto i = static_cast<std::size_t>(cond);
    if (i >= sizeof(names) / sizeof(names[0])) {
        fail(c, "invalid condition code"); return false;
    }
    return out(c, "%s", names[i]);
}

bool emit_block_label(EmitContext* c, std::uint32_t block_id) {
    return out(c, ".L%.*s_%u", static_cast<int>(c->function->name.size()),
        c->function->name.data(), static_cast<unsigned>(block_id));
}

unsigned memory_access_size(MachineOpcode opcode, MachinePhysicalRegister value_reg) {
    if (opcode == MachineOpcode::LDRB || opcode == MachineOpcode::LDRSB || opcode == MachineOpcode::STRB) return 1U;
    if (opcode == MachineOpcode::LDRH || opcode == MachineOpcode::LDRSH || opcode == MachineOpcode::STRH) return 2U;
    if (opcode == MachineOpcode::LDRSW) return 4U;
    if (opcode == MachineOpcode::LDR || opcode == MachineOpcode::STR)
        return machine_physical_register_is_64_bit(value_reg) ? 8U : 4U;
    return 0U;
}

bool prepare_memory_operand(EmitContext* c, MachineOpcode opcode,
    MachinePhysicalRegister value_reg, MachineMemoryOperand* memory) {
    if (memory == nullptr) return false;
    const unsigned access = memory_access_size(opcode, value_reg);
    if (access == 0U) { fail(c, "unsupported memory access width"); return false; }
    if (memory->base_kind == MachineMemoryBaseKind::FrameIndex) {
        std::uint64_t offset = 0U;
        if (!frame_offset(c, memory->frame_index.id, &offset)) return false;
        if (memory->offset_kind == MachineMemoryOffsetKind::Immediate) {
            const std::int64_t delta = memory->immediate_offset;
            if (delta < 0) {
                const std::uint64_t magnitude = static_cast<std::uint64_t>(-(delta + 1)) + 1U;
                if (magnitude > offset) { fail(c, "frame memory offset underflows"); return false; }
                offset -= magnitude;
            } else {
                const std::uint64_t add = static_cast<std::uint64_t>(delta);
                if (offset > UINT64_MAX - add) { fail(c, "frame memory offset overflows"); return false; }
                offset += add;
            }
        }
        if (memory->addressing_mode != MachineAddressingMode::Offset) {
            fail(c, "pre/post-indexed frame-index addressing is not supported"); return false;
        }
        if (offset % access == 0U && offset / access <= 4095U) return true;
        if (!emit_add_constant(c, MachinePhysicalRegister::X30,
                MachinePhysicalRegister::SP, offset, false)) return false;
        memory->base_kind = MachineMemoryBaseKind::Register;
        memory->base = machine_register_preg(MachinePhysicalRegister::X30);
        memory->offset_kind = MachineMemoryOffsetKind::None;
        memory->immediate_offset = 0;
        memory->addressing_mode = MachineAddressingMode::Offset;
        return true;
    }
    if (memory->base_kind != MachineMemoryBaseKind::Register || memory->base.is_virtual) {
        fail(c, "memory base is not a physical register"); return false;
    }
    if (memory->offset_kind != MachineMemoryOffsetKind::Immediate) return true;
    const std::int64_t delta = memory->immediate_offset;
    const bool direct_scaled = delta >= 0
        && static_cast<std::uint64_t>(delta) % access == 0U
        && static_cast<std::uint64_t>(delta) / access <= 4095U;
    const bool direct_unscaled = memory->addressing_mode == MachineAddressingMode::Offset
        && delta >= -256 && delta < 0;
    const bool direct_indexed = memory->addressing_mode != MachineAddressingMode::Offset
        && delta >= -256 && delta <= 255;
    if (direct_scaled || direct_unscaled || direct_indexed) return true;
    const MachinePhysicalRegister base = memory->base.physical_register;
    if (base == MachinePhysicalRegister::X30) {
        fail(c, "large-offset addressing cannot use X30 as both base and reserved scratch");
        return false;
    }
    const bool subtract = delta < 0;
    const std::uint64_t amount = subtract
        ? static_cast<std::uint64_t>(-(delta + 1)) + 1U
        : static_cast<std::uint64_t>(delta);
    if (!emit_add_constant(c, MachinePhysicalRegister::X30, base, amount, subtract)) return false;
    memory->base = machine_register_preg(MachinePhysicalRegister::X30);
    memory->offset_kind = MachineMemoryOffsetKind::None;
    memory->immediate_offset = 0;
    memory->addressing_mode = MachineAddressingMode::Offset;
    return true;
}

bool emit_instruction(EmitContext* c, const MachineInstruction* ins);

bool emit_parallel_call_moves(EmitContext* c, const MachineCallInfo* call,
    MachinePhysicalRegister* indirect_target) {
    struct Move { std::uint8_t src; std::uint8_t dst; bool is64; bool active; } moves[8]{};
    std::size_t count = 0U;
    std::uint32_t used = 0U;
    for (std::size_t i = 0U; i < call->argument_count && i < 8U; ++i) {
        const MachineCallArgument& a = call->arguments[i];
        if (!a.source_register_assigned || !machine_physical_register_valid(a.assigned_source_register)) {
            fail(c, "call argument has no allocated source register"); return false;
        }
        const std::uint8_t src = machine_physical_register_alias(a.assigned_source_register);
        const std::uint8_t dst = static_cast<std::uint8_t>(i);
        const bool is64 = machine_type_width(call->parameter_types[i]) > 32U;
        used |= (UINT32_C(1) << src) | (UINT32_C(1) << dst);
        if (src != dst) moves[count++] = Move{src, dst, is64, true};
    }
    if (indirect_target != nullptr) {
        const std::uint8_t target = machine_physical_register_alias(*indirect_target);
        const bool target_is_overwritten = target < 8U;
        if (target_is_overwritten) {
            std::uint8_t scratch = 0U;
            bool found = false;
            for (std::uint8_t r = 8U; r <= 17U; ++r) {
                if ((used & (UINT32_C(1) << r)) == 0U && r != target) { scratch = r; found = true; break; }
            }
            if (!found) { fail(c, "no scratch register available to preserve indirect call target"); return false; }
            if (!out(c, "    mov x%u, ", static_cast<unsigned>(scratch))
                || !reg_name(c, *indirect_target) || !out(c, "\n")) return false;
            *indirect_target = static_cast<MachinePhysicalRegister>(scratch);
            used |= UINT32_C(1) << scratch;
        }
    }
    while (true) {
        bool remaining = false;
        bool progress = false;
        for (std::size_t i = 0U; i < count; ++i) {
            if (!moves[i].active) continue;
            remaining = true;
            bool dst_is_source = false;
            for (std::size_t j = 0U; j < count; ++j)
                if (moves[j].active && moves[j].src == moves[i].dst) dst_is_source = true;
            if (dst_is_source) continue;
            if (!out(c, "    mov ") || !reg_alias_view(c, moves[i].dst, moves[i].is64)
                || !out(c, ", ") || !reg_alias_view(c, moves[i].src, moves[i].is64)
                || !out(c, "\n")) return false;
            moves[i].active = false; progress = true;
        }
        if (!remaining) break;
        if (progress) continue;
        std::size_t cycle = 0U;
        while (cycle < count && !moves[cycle].active) ++cycle;
        if (cycle == count) break;
        const std::uint8_t saved_alias = moves[cycle].dst;
        std::uint8_t scratch = 0U;
        bool found = false;
        for (std::uint8_t r = 8U; r <= 17U; ++r) {
            if ((used & (UINT32_C(1) << r)) != 0U) continue;
            scratch = r; found = true; break;
        }
        if (!found) {
        }
        if (!found) { fail(c, "no scratch register available for parallel argument-copy cycle"); return false; }
        if (!out(c, "    mov x%u, x%u\n", static_cast<unsigned>(scratch), static_cast<unsigned>(saved_alias))) return false;
        used |= UINT32_C(1) << scratch;
        for (std::size_t j = 0U; j < count; ++j)
            if (moves[j].active && moves[j].src == saved_alias) moves[j].src = scratch;
    }
    return true;
}

bool emit_call(EmitContext* c, const MachineInstruction* ins) {
    const MachineCallInfo* call = ins->call_info;
    if (call == nullptr || call->argument_count != call->parameter_count
        || (call->argument_count != 0U && (call->arguments == nullptr || call->parameter_types == nullptr))) {
        fail(c, "call instruction has incomplete ABI metadata"); return false;
    }
    // Store stack arguments before changing any argument registers.
    for (std::size_t i = 8U; i < call->argument_count; ++i) {
        const auto& a = call->arguments[i];
        if (!a.source_register_assigned) { fail(c, "stack call argument has no assigned source register"); return false; }
        const std::uint64_t offset = static_cast<std::uint64_t>(a.stack_argument_index) * 8U;
        const MachinePhysicalRegister source = a.assigned_source_register;
        const unsigned width = machine_type_width(call->parameter_types[i]);
        const char* opcode = (width <= 8U || call->parameter_types[i] == MachineType::Bool)
            ? "strb" : width <= 16U ? "strh" : "str";
        if (offset > 32760U) {
            if (!emit_add_constant(c, MachinePhysicalRegister::X30,
                    MachinePhysicalRegister::SP, offset, false)
                || !out(c, "    %s ", opcode) || !reg_name(c, source)
                || !out(c, ", [x30]\n")) return false;
        } else if (!out(c, "    %s ", opcode) || !reg_name(c, source)
            || !out(c, ", [sp, #%llu]\n", static_cast<unsigned long long>(offset))) return false;
    }
    MachinePhysicalRegister indirect_target = MachinePhysicalRegister::X0;
    MachinePhysicalRegister* target_ptr = nullptr;
    if (ins->opcode == MachineOpcode::BLR) {
        if (ins->operands[0].kind != MachineOperandKind::PhysicalRegister) { fail(c, "indirect call target is not physically allocated"); return false; }
        indirect_target = ins->operands[0].data.reg.physical_register;
        target_ptr = &indirect_target;
    }
    if (!emit_parallel_call_moves(c, call, target_ptr)) return false;
    if (ins->opcode == MachineOpcode::BL) {
        if (ins->operands[0].kind != MachineOperandKind::Symbol) { fail(c, "direct call target is not a symbol"); return false; }
        if (!out(c, "    bl ") || !write_name(c, ins->operands[0].data.symbol) || !out(c, "\n")) return false;
    } else {
        if (!out(c, "    blr ") || !reg_name(c, indirect_target) || !out(c, "\n")) return false;
    }
    if (call->has_result) {
        if (!call->result_destination_assigned) { fail(c, "call result has no allocated destination register"); return false; }
        const bool is64 = machine_type_width(call->return_type) > 32U;
        const std::uint8_t dst = machine_physical_register_alias(call->result_destination_register);
        if (dst != 0U) {
            if (!out(c, "    mov ") || !reg_alias_view(c, dst, is64)
                || !out(c, ", %c0\n", is64 ? 'x' : 'w')) return false;
        }
    }
    return true;
}

bool emit_lea(EmitContext* c, const MachineInstruction* ins) {
    const MachinePhysicalRegister dst = ins->operands[0].data.reg.physical_register;
    const std::int64_t signed_offset = ins->operands[2].data.immediate;
    if (ins->operands[1].kind == MachineOperandKind::FrameIndex) {
        std::uint64_t base = 0U;
        if (!frame_offset(c, ins->operands[1].data.frame_index.id, &base)) return false;
        std::uint64_t amount = base;
        bool subtract = false;
        if (signed_offset < 0) {
            const std::uint64_t n = static_cast<std::uint64_t>(-(signed_offset + 1)) + 1U;
            if (n > base) { amount = n - base; subtract = true; }
            else amount = base - n;
        } else {
            if (base > UINT64_MAX - static_cast<std::uint64_t>(signed_offset)) { fail(c, "LEA frame offset overflow"); return false; }
            amount = base + static_cast<std::uint64_t>(signed_offset);
        }
        return emit_add_constant(c, dst, MachinePhysicalRegister::SP, amount, subtract);
    }
    if (ins->operands[1].kind == MachineOperandKind::Symbol) {
        if (!out(c, "    adrp ") || !reg_name(c, dst) || !out(c, ", ")
            || !write_name(c, ins->operands[1].data.symbol) || !out(c, "\n    add ")
            || !reg_name(c, dst) || !out(c, ", ") || !reg_name(c, dst)
            || !out(c, ", :lo12:") || !write_name(c, ins->operands[1].data.symbol)
            || !out(c, "\n")) return false;
        if (signed_offset < 0) {
            const std::uint64_t amount = static_cast<std::uint64_t>(-(signed_offset + 1)) + 1U;
            return emit_add_constant(c, dst, dst, amount, true);
        }
        return signed_offset == 0 || emit_add_constant(c, dst, dst,
            static_cast<std::uint64_t>(signed_offset), false);
    }
    if (ins->operands[1].kind == MachineOperandKind::PhysicalRegister) {
        const MachinePhysicalRegister base = ins->operands[1].data.reg.physical_register;
        if (signed_offset < 0) {
            const std::uint64_t amount = static_cast<std::uint64_t>(-(signed_offset + 1)) + 1U;
            return emit_add_constant(c, dst, base, amount, true);
        }
        return emit_add_constant(c, dst, base, static_cast<std::uint64_t>(signed_offset), false);
    }
    fail(c, "unsupported LEA base operand");
    return false;
}

bool emit_instruction(EmitContext* c, const MachineInstruction* ins) {
    if (ins == nullptr) { fail(c, "null instruction encountered during emission"); return false; }
    const auto& o = ins->operands;
    switch (ins->opcode) {
        case MachineOpcode::ARG: {
            const std::int64_t raw = o[1].data.immediate;
            if (raw < 0 || static_cast<std::uint64_t>(raw) >= c->function->parameter_count) { fail(c, "ARG parameter index is invalid"); return false; }
            const std::uint32_t index = static_cast<std::uint32_t>(raw);
            const auto* incoming = incoming_layout(c->frame, index);
            if (incoming == nullptr) { fail(c, "ARG has no frame ABI layout"); return false; }
            const MachinePhysicalRegister dst = o[0].data.reg.physical_register;
            if (incoming->passed_in_register) {
                const bool is64 = machine_type_width(c->function->parameters[index].type) > 32U;
                const std::uint8_t src = static_cast<std::uint8_t>(index);
                if (machine_physical_register_alias(dst) == src) return true;
                return out(c, "    mov ") && reg_name(c, dst) && out(c, ", ")
                    && reg_alias_view(c, src, is64) && out(c, "\n");
            }
            const std::uint64_t offset = c->frame->total_frame_size + incoming->entry_stack_pointer_offset;
            const MachineType type = c->function->parameters[index].type;
            const char* op = type == MachineType::I8 ? "ldrsb"
                : (type == MachineType::U8 || type == MachineType::Bool) ? "ldrb"
                : type == MachineType::I16 ? "ldrsh" : type == MachineType::U16 ? "ldrh" : "ldr";
            if (offset > 32760U) {
                if (!emit_add_constant(c, MachinePhysicalRegister::X30,
                        MachinePhysicalRegister::SP, offset, false)) return false;
                return out(c, "    %s ", op) && reg_name(c, dst) && out(c, ", [x30]\n");
            }
            return out(c, "    %s ", op) && reg_name(c, dst)
                && out(c, ", [sp, #%llu]\n", static_cast<unsigned long long>(offset));
        }
        case MachineOpcode::RETURN:
            if (ins->operand_count == 1U) {
                const MachinePhysicalRegister src = o[0].data.reg.physical_register;
                const bool is64 = machine_type_width(c->function->return_type) > 32U;
                if (machine_physical_register_alias(src) != 0U
                    && (!out(c, "    mov %c0, ", is64 ? 'x' : 'w') || !reg_name(c, src) || !out(c, "\n"))) return false;
            }
            return out(c, "    b .L%.*s_epilogue\n", static_cast<int>(c->function->name.size()), c->function->name.data());
        case MachineOpcode::MOV: case MachineOpcode::MOVZ: case MachineOpcode::MOVK: case MachineOpcode::MOVN:
            if (ins->opcode == MachineOpcode::MOV && o[1].kind == MachineOperandKind::Immediate) {
                const MachinePhysicalRegister dst = o[0].data.reg.physical_register;
                const bool is64 = machine_physical_register_is_64_bit(dst);
                const std::uint64_t bits = static_cast<std::uint64_t>(o[1].data.immediate);
                bool emitted = false;
                const unsigned limit = is64 ? 64U : 32U;
                for (unsigned shift = 0U; shift < limit; shift += 16U) {
                    const std::uint64_t part = (bits >> shift) & UINT64_C(0xffff);
                    if (part == 0U && emitted) continue;
                    if (!out(c, "    %s ", emitted ? "movk" : "movz")
                        || !reg_name(c, dst) || !out(c, ", #%llu", static_cast<unsigned long long>(part))) return false;
                    if (shift != 0U && !out(c, ", lsl #%u", shift)) return false;
                    if (!out(c, "\n")) return false;
                    emitted = true;
                }
                return true;
            }
            if (!out(c, "    %s ", ins->opcode == MachineOpcode::MOV ? "mov" : ins->opcode == MachineOpcode::MOVZ ? "movz" : ins->opcode == MachineOpcode::MOVK ? "movk" : "movn")
                || !operand_reg(c, o[0]) || !out(c, ", ")) return false;
            if (o[1].kind == MachineOperandKind::PhysicalRegister) {
                if (!operand_reg(c, o[1])) return false;
            } else if (o[1].kind == MachineOperandKind::Immediate) {
                if (o[1].data.immediate < 0 || o[1].data.immediate > 65535) {
                    fail(c, "MOVZ/MOVN/MOVK immediate must fit the 16-bit immediate field"); return false;
                }
                if (!out(c, "#%lld", static_cast<long long>(o[1].data.immediate))) return false;
            } else { fail(c, "invalid move source"); return false; }
            if (ins->opcode == MachineOpcode::MOVK && ins->operand_count == 3U) {
                const std::int64_t shift = o[2].data.immediate;
                if (shift < 0 || shift > (machine_physical_register_is_64_bit(o[0].data.reg.physical_register) ? 48 : 16)
                    || shift % 16 != 0) { fail(c, "MOVK shift is not a legal 16-bit lane"); return false; }
                if (!out(c, ", lsl #%lld", static_cast<long long>(shift))) return false;
            }
            return out(c, "\n");
        case MachineOpcode::ADD: case MachineOpcode::ADDS: case MachineOpcode::SUB: case MachineOpcode::SUBS:
        case MachineOpcode::MUL: case MachineOpcode::SDIV: case MachineOpcode::UDIV:
        case MachineOpcode::AND: case MachineOpcode::ORR: case MachineOpcode::EOR:
        case MachineOpcode::LSL: case MachineOpcode::LSR: case MachineOpcode::ASR:
        case MachineOpcode::MADD: case MachineOpcode::MSUB: case MachineOpcode::NEG: case MachineOpcode::MVN:
        case MachineOpcode::CMP: case MachineOpcode::CMN: case MachineOpcode::TST:
        case MachineOpcode::CSEL: {
            const char* name = "";
            switch (ins->opcode) {
                case MachineOpcode::ADD: name="add"; break; case MachineOpcode::ADDS: name="adds"; break;
                case MachineOpcode::SUB: name="sub"; break; case MachineOpcode::SUBS: name="subs"; break;
                case MachineOpcode::MUL: name="mul"; break; case MachineOpcode::SDIV: name="sdiv"; break;
                case MachineOpcode::UDIV: name="udiv"; break; case MachineOpcode::AND: name="and"; break;
                case MachineOpcode::ORR: name="orr"; break; case MachineOpcode::EOR: name="eor"; break;
                case MachineOpcode::LSL: name="lsl"; break; case MachineOpcode::LSR: name="lsr"; break;
                case MachineOpcode::ASR: name="asr"; break; case MachineOpcode::MADD: name="madd"; break;
                case MachineOpcode::MSUB: name="msub"; break; case MachineOpcode::NEG: name="neg"; break;
                case MachineOpcode::MVN: name="mvn"; break; case MachineOpcode::CMP: name="cmp"; break;
                case MachineOpcode::CMN: name="cmn"; break; case MachineOpcode::TST: name="tst"; break;
                case MachineOpcode::CSEL: name="csel"; break; default: break;
            }
            if (!out(c, "    %s ", name)) return false;
            for (std::uint8_t i = 0U; i < ins->operand_count; ++i) {
                if (i != 0U && !out(c, ", ")) return false;
                if (o[i].kind == MachineOperandKind::Immediate) {
                    if (!out(c, "#%lld", static_cast<long long>(o[i].data.immediate))) return false;
                } else if (!operand_reg(c, o[i])) return false;
            }
            if (ins->opcode == MachineOpcode::CSEL) {
                if (!out(c, ", ") || !emit_condition(c, ins->condition)) return false;
            }
            return out(c, "\n");
        }
        case MachineOpcode::LDRB: case MachineOpcode::LDRH: case MachineOpcode::LDR:
        case MachineOpcode::LDRSB: case MachineOpcode::LDRSH: case MachineOpcode::LDRSW:
        case MachineOpcode::STRB: case MachineOpcode::STRH: case MachineOpcode::STR: {
            MachineMemoryOperand prepared = o[1].data.memory;
            if (!prepare_memory_operand(c, ins->opcode,
                    o[0].data.reg.physical_register, &prepared)) return false;
            const char* name = memory_mnemonic(ins->opcode, prepared);
            if (name[0] == '\0') { fail(c, "invalid memory opcode"); return false; }
            if (!out(c, "    %s ", name) || !operand_reg(c, o[0]) || !out(c, ", ")
                || !emit_memory(c, prepared, ins->opcode, o[0].data.reg.physical_register)) return false;
            return out(c, "\n");
        }
        case MachineOpcode::CSET:
            return out(c, "    cset ") && operand_reg(c, o[0]) && out(c, ", ")
                && emit_condition(c, ins->condition) && out(c, "\n");
        case MachineOpcode::B:
            return out(c, "    b ") && emit_block_label(c, o[0].data.block_id) && out(c, "\n");
        case MachineOpcode::BCond:
            return out(c, "    b.") && emit_condition(c, ins->condition) && out(c, " ")
                && emit_block_label(c, o[0].data.block_id) && out(c, "\n");
        case MachineOpcode::CBZ: case MachineOpcode::CBNZ:
            return out(c, "    %s ", ins->opcode == MachineOpcode::CBZ ? "cbz" : "cbnz")
                && operand_reg(c, o[0]) && out(c, ", ") && emit_block_label(c, o[1].data.block_id) && out(c, "\n");
        case MachineOpcode::TBZ: case MachineOpcode::TBNZ:
            return out(c, "    %s ", ins->opcode == MachineOpcode::TBZ ? "tbz" : "tbnz")
                && operand_reg(c, o[0]) && out(c, ", #%lld, ", static_cast<long long>(o[1].data.immediate))
                && emit_block_label(c, o[2].data.block_id) && out(c, "\n");
        case MachineOpcode::BL: case MachineOpcode::BLR:
            return emit_call(c, ins);
        case MachineOpcode::RET:
            return out(c, "    b .L%.*s_epilogue\n", static_cast<int>(c->function->name.size()), c->function->name.data());
        case MachineOpcode::BR:
            return out(c, "    br ") && operand_reg(c, o[0]) && out(c, "\n");
        case MachineOpcode::LEA:
            return emit_lea(c, ins);
    }
    fail(c, "unsupported Machine IR opcode in AArch64 assembly emitter");
    return false;
}

bool emit_stack_adjust(EmitContext* c, std::uint64_t amount, bool subtract) {
    if (amount == 0U) return true;
    constexpr std::uint64_t maximum_single_immediate = UINT64_C(4095) * UINT64_C(4096);
    if (amount > maximum_single_immediate) {
        return emit_materialize_u64(c, MachinePhysicalRegister::X30, amount)
            && out(c, "    %s sp, sp, x30\n", subtract ? "sub" : "add");
    }
    while (amount != 0U) {
        std::uint64_t part = 0U;
        bool shifted = false;
        if (amount >= 4096U) {
            const std::uint64_t units = amount / 4096U;
            part = units > 4095U ? 4095U : units;
            amount -= part * 4096U;
            shifted = true;
        } else {
            part = amount > 4095U ? 4095U : amount;
            amount -= part;
        }
        if (!out(c, "    %s sp, sp, #%llu%s\n", subtract ? "sub" : "add",
                static_cast<unsigned long long>(part), shifted ? ", lsl #12" : "")) return false;
    }
    return true;
}

bool emit_prologue(EmitContext* c) {
    if (!out(c, "    stp x29, x30, [sp, #-16]!\n    mov x29, sp\n")) return false;
    if (!emit_stack_adjust(c, c->frame->local_frame_size, true)) return false;
    for (std::size_t i = 0U; i < c->frame->callee_saved_register_count; ++i) {
        const auto& save = c->frame->callee_saved_registers[i];
        if (save.stack_pointer_offset > 32760U) {
            if (!emit_add_constant(c, MachinePhysicalRegister::X30, MachinePhysicalRegister::SP,
                    save.stack_pointer_offset, false)
                || !out(c, "    str ") || !reg_name(c, save.register_view)
                || !out(c, ", [x30]\n")) return false;
        } else if (!out(c, "    str ") || !reg_name(c, save.register_view)
            || !out(c, ", [sp, #%llu]\n", static_cast<unsigned long long>(save.stack_pointer_offset))) return false;
    }
    return true;
}

bool emit_epilogue(EmitContext* c) {
    for (std::size_t i = c->frame->callee_saved_register_count; i > 0U; --i) {
        const auto& save = c->frame->callee_saved_registers[i - 1U];
        if (save.stack_pointer_offset > 32760U) {
            if (!emit_add_constant(c, MachinePhysicalRegister::X30, MachinePhysicalRegister::SP,
                    save.stack_pointer_offset, false)
                || !out(c, "    ldr ") || !reg_name(c, save.register_view)
                || !out(c, ", [x30]\n")) return false;
        } else if (!out(c, "    ldr ") || !reg_name(c, save.register_view)
            || !out(c, ", [sp, #%llu]\n", static_cast<unsigned long long>(save.stack_pointer_offset))) return false;
    }
    return emit_stack_adjust(c, c->frame->local_frame_size, false)
        && out(c, "    ldp x29, x30, [sp], #16\n    ret\n");
}

bool emit_function(EmitContext* c, const MachineFunction* function) {
    c->function = function;
    if (function->is_declaration) {
        if (!out(c, ".extern ") || !write_name(c, function->name) || !out(c, "\n")) return false;
        return true;
    }
    if (!function->registers_allocated) { fail(c, "function must be register-allocated before code emission"); return false; }
    MachineFrameLayout layout{};
    MachineFrameError frame_error{};
    if (!machine_frame_layout_compute(c->module->arena, function, &layout, &frame_error)) {
        fail(c, frame_error.message.empty() ? "unable to compute function frame" : frame_error.message);
        return false;
    }
    c->frame = &layout;
    if (!out(c, "\n.text\n.p2align 2\n.global ") || !write_name(c, function->name)
        || !out(c, "\n.type ") || !write_name(c, function->name) || !out(c, ", %%function\n")) return false;
    if (!write_name(c, function->name) || !out(c, ":\n")) return false;
    if (!emit_prologue(c)) return false;
    for (std::size_t bi = 0U; bi < function->basic_block_count; ++bi) {
        const MachineBasicBlock* block = function->basic_blocks[bi];
        if (block == nullptr || block->terminator == nullptr) { fail(c, "function contains an unterminated basic block"); return false; }
        c->block_id = block->id;
        if (!emit_block_label(c, block->id) || !out(c, ":\n")) return false;
        for (std::size_t ii = 0U; ii < block->instruction_count; ++ii) {
            c->instruction_index = ii;
            if (!emit_instruction(c, &block->instructions[ii])) return false;
        }
        c->instruction_index = block->instruction_count;
        if (!emit_instruction(c, block->terminator)) return false;
    }
    if (!out(c, ".L%.*s_epilogue:\n", static_cast<int>(function->name.size()), function->name.data())
        || !emit_epilogue(c) || !out(c, ".size ")) return false;
    return write_name(c, function->name) && out(c, ", .-%.*s\n", static_cast<int>(function->name.size()), function->name.data());
}

bool emit_global(EmitContext* c, const MachineGlobal* g) {
    if (g->name.empty() || g->size == 0U || g->alignment == 0U
        || (g->alignment & (g->alignment - 1U)) != 0U) {
        fail(c, "global has invalid name, size, or alignment"); return false;
    }
    if (!g->is_mutable) {
        if (!out(c, "\n.rodata\n")) return false;
    } else if (g->zero_initialized) {
        if (!out(c, "\n.bss\n")) return false;
    } else if (!out(c, "\n.data\n")) return false;
    if (!out(c, ".balign %u\n.global ", g->alignment) || !write_name(c, g->name)
        || !out(c, "\n.type ") || !write_name(c, g->name) || !out(c, ", %%object\n")) return false;
    if (!write_name(c, g->name) || !out(c, ":\n")) return false;
    if (g->zero_initialized || g->is_aggregate) {
        if (!out(c, "    .zero %llu\n", static_cast<unsigned long long>(g->size))) return false;
    } else {
        if (g->size == 1U) { if (!out(c, "    .byte %llu\n", static_cast<unsigned long long>(g->initial_value & 0xffU))) return false; }
        else if (g->size == 2U) { if (!out(c, "    .hword %llu\n", static_cast<unsigned long long>(g->initial_value & 0xffffU))) return false; }
        else if (g->size == 4U) { if (!out(c, "    .word %llu\n", static_cast<unsigned long long>(g->initial_value & UINT64_C(0xffffffff)))) return false; }
        else if (g->size == 8U) { if (!out(c, "    .quad %llu\n", static_cast<unsigned long long>(g->initial_value))) return false; }
        else { fail(c, "scalar global initializer size must be 1, 2, 4 or 8 bytes"); return false; }
    }
    return out(c, ".size ") && write_name(c, g->name)
        && out(c, ", %llu\n", static_cast<unsigned long long>(g->size));
}

} // namespace

bool machine_aarch64_emit_module(FILE* output, Arena* arena,
    const MachineModule* module, MachineAArch64EmissionError* error) {
    if (error != nullptr) *error = MachineAArch64EmissionError{};
    if (output == nullptr || arena == nullptr || module == nullptr
        || module->arena != arena
        || (module->function_count != 0U && module->functions == nullptr)
        || (module->global_count != 0U && module->globals == nullptr)) {
        if (error != nullptr) error->message = "invalid module-emission arguments";
        return false;
    }
    MachineIRError verify_error{};
    if (!machine_verify_module(module, &verify_error)) {
        if (error != nullptr) error->message = verify_error.message;
        return false;
    }
    EmitContext c{output, module, nullptr, nullptr, error, 0U, 0U, 0U};
    if (!out(&c, ".arch armv8-a\n")) return false;
    for (std::size_t i = 0U; i < module->global_count; ++i) {
        c.function_index = 0U;
        if (!emit_global(&c, &module->globals[i])) return false;
    }
    for (std::size_t i = 0U; i < module->function_count; ++i) {
        c.function_index = static_cast<std::uint32_t>(i);
        if (module->functions[i] == nullptr) { fail(&c, "module contains a null function"); return false; }
        if (!emit_function(&c, module->functions[i])) return false;
    }
    return out(&c, "\n.section .note.GNU-stack,\"\", %%progbits\n")
        && std::fflush(output) == 0;
}
