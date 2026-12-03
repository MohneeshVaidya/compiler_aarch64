#include "machine_aarch64_emitter.hpp"
#include "arena.hpp"
#include "register_allocation.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {
int tests = 0;
int failures = 0;
std::string all_assembly;

void check(bool condition, const char* name) {
    ++tests;
    if (condition) std::printf("[PASS] %s\n", name);
    else { std::printf("[FAIL] %s\n", name); ++failures; }
}

bool emit_to_string(Arena* arena, MachineModule* module, std::string* text,
    MachineAArch64EmissionError* error) {
    FILE* file = std::tmpfile();
    if (file == nullptr) return false;
    const bool ok = machine_aarch64_emit_module(file, arena, module, error);
    if (ok && std::fseek(file, 0L, SEEK_END) == 0) {
        const long length = std::ftell(file);
        if (length >= 0L && std::fseek(file, 0L, SEEK_SET) == 0) {
            text->resize(static_cast<std::size_t>(length));
            if (!text->empty()) {
                const std::size_t read = std::fread(text->data(), 1U, text->size(), file);
                if (read != text->size()) { std::fclose(file); return false; }
            }
        }
    }
    std::fclose(file);
    if (ok) all_assembly += *text;
    return ok;
}

bool contains(const std::string& text, const char* needle) {
    return text.find(needle) != std::string::npos;
}

bool make_module(Arena* arena, MachineModule* module, MachineFunction** function,
    MachineBasicBlock** block, MachineType return_type, const char* name) {
    return machine_module_init(module, arena)
        && machine_module_add_function(module, name, return_type, nullptr, 0U, function)
        && machine_function_create_block(module, *function, "entry", block);
}

bool append(MachineModule* module, MachineBasicBlock* block,
    MachineOpcode opcode, const MachineOperand* operands, std::uint8_t count) {
    const MachineInstruction instruction = machine_instruction(opcode, operands, count);
    return machine_block_append_instruction(module, block, &instruction);
}

bool terminate(MachineModule* module, MachineBasicBlock* block,
    MachineOpcode opcode, const MachineOperand* operands, std::uint8_t count) {
    const MachineInstruction instruction = machine_terminator(opcode, operands, count);
    return machine_block_set_terminator(module, block, &instruction);
}

void test_minimal_function_and_prologue() {
    Arena arena{}; MachineModule module{}; MachineFunction* fn = nullptr; MachineBasicBlock* bb = nullptr;
    const bool setup = arena_init(&arena) && make_module(&arena, &module, &fn, &bb,
        MachineType::I32, "minimal") && (fn->registers_allocated = true, true);
    const MachineOperand ret[] = {machine_operand_preg(MachinePhysicalRegister::W0)};
    const bool built = setup && terminate(&module, bb, MachineOpcode::RETURN, ret, 1U);
    std::string text; MachineAArch64EmissionError error{};
    const bool emitted = built && emit_to_string(&arena, &module, &text, &error);
    check(emitted, "minimal allocated function emits successfully");
    check(contains(text, "stp x29, x30, [sp, #-16]!")
        && contains(text, "ldp x29, x30, [sp], #16")
        && contains(text, "ret"), "function prologue and epilogue preserve frame record");
    check(contains(text, ".global minimal") && contains(text, ".type minimal, %function"),
        "function symbol directives are emitted");
    arena_destroy(&arena);
}

void test_integer_opcode_families() {
    Arena arena{}; MachineModule module{}; MachineFunction* fn = nullptr; MachineBasicBlock* bb = nullptr;
    bool ok = arena_init(&arena) && make_module(&arena, &module, &fn, &bb,
        MachineType::I32, "integer_ops");
    fn->registers_allocated = true;
    const MachineOperand movz[] = {machine_operand_preg(MachinePhysicalRegister::W0), machine_operand_immediate(7)};
    const MachineOperand movn[] = {machine_operand_preg(MachinePhysicalRegister::W1), machine_operand_immediate(1)};
    const MachineOperand movk[] = {machine_operand_preg(MachinePhysicalRegister::W1), machine_operand_immediate(2), machine_operand_immediate(16)};
    const MachineOperand addi[] = {machine_operand_preg(MachinePhysicalRegister::W2), machine_operand_preg(MachinePhysicalRegister::W0), machine_operand_immediate(12)};
    const MachineOperand tri[] = {machine_operand_preg(MachinePhysicalRegister::W3), machine_operand_preg(MachinePhysicalRegister::W0), machine_operand_preg(MachinePhysicalRegister::W1)};
    const MachineOperand quad[] = {machine_operand_preg(MachinePhysicalRegister::W4), machine_operand_preg(MachinePhysicalRegister::W0), machine_operand_preg(MachinePhysicalRegister::W1), machine_operand_preg(MachinePhysicalRegister::W2)};
    const MachineOperand unary[] = {machine_operand_preg(MachinePhysicalRegister::W5), machine_operand_preg(MachinePhysicalRegister::W0)};
    ok = ok && append(&module, bb, MachineOpcode::MOVZ, movz, 2U)
        && append(&module, bb, MachineOpcode::MOVN, movn, 2U)
        && append(&module, bb, MachineOpcode::MOVK, movk, 3U)
        && append(&module, bb, MachineOpcode::ADD, addi, 3U)
        && append(&module, bb, MachineOpcode::SUB, tri, 3U)
        && append(&module, bb, MachineOpcode::ADDS, tri, 3U)
        && append(&module, bb, MachineOpcode::SUBS, tri, 3U)
        && append(&module, bb, MachineOpcode::MUL, tri, 3U)
        && append(&module, bb, MachineOpcode::SDIV, tri, 3U)
        && append(&module, bb, MachineOpcode::UDIV, tri, 3U)
        && append(&module, bb, MachineOpcode::AND, tri, 3U)
        && append(&module, bb, MachineOpcode::ORR, tri, 3U)
        && append(&module, bb, MachineOpcode::EOR, tri, 3U)
        && append(&module, bb, MachineOpcode::LSL, tri, 3U)
        && append(&module, bb, MachineOpcode::LSR, tri, 3U)
        && append(&module, bb, MachineOpcode::ASR, tri, 3U)
        && append(&module, bb, MachineOpcode::MADD, quad, 4U)
        && append(&module, bb, MachineOpcode::MSUB, quad, 4U)
        && append(&module, bb, MachineOpcode::NEG, unary, 2U)
        && append(&module, bb, MachineOpcode::MVN, unary, 2U);
    const MachineOperand ret[] = {machine_operand_preg(MachinePhysicalRegister::W0)};
    ok = ok && terminate(&module, bb, MachineOpcode::RETURN, ret, 1U);
    std::string text; MachineAArch64EmissionError error{};
    const bool emitted = ok && emit_to_string(&arena, &module, &text, &error);
    check(emitted, "integer arithmetic, logical, shift and constant opcodes emit");
    check(contains(text, "movz w0, #7") && contains(text, "movn w1, #1")
        && contains(text, "movk w1, #2, lsl #16"), "constant materialization forms emit");
    check(contains(text, "madd w4, w0, w1, w2") && contains(text, "msub w4, w0, w1, w2")
        && contains(text, "sdiv w3, w0, w1") && contains(text, "asr w3, w0, w1"),
        "multiply-accumulate, division and variable shifts emit");
    arena_destroy(&arena);
}

void test_memory_and_frame_index() {
    Arena arena{}; MachineModule module{}; MachineFunction* fn = nullptr; MachineBasicBlock* bb = nullptr;
    bool ok = arena_init(&arena) && make_module(&arena, &module, &fn, &bb,
        MachineType::I32, "memory_ops");
    fn->registers_allocated = true;
    MachineFrameIndex fi{};
    ok = ok && machine_function_add_stack_object(&module, fn, 24U, 8U,
        MachineStackObjectKind::Local, &fi);
    const MachineOperand lea[] = {machine_operand_preg(MachinePhysicalRegister::X9),
        machine_operand_frame_index(fi.id), machine_operand_immediate(8)};
    const MachineOperand mem[] = {machine_operand_preg(MachinePhysicalRegister::W0),
        machine_operand_memory(machine_register_preg(MachinePhysicalRegister::X9),
            MachineMemoryOffsetKind::Immediate, 0, MachineRegisterOperand{}, MachineAddressingMode::Offset)};
    const MachineOperand loadb[] = {machine_operand_preg(MachinePhysicalRegister::W1),
        machine_operand_memory(machine_register_preg(MachinePhysicalRegister::X9),
            MachineMemoryOffsetKind::Immediate, 1, MachineRegisterOperand{}, MachineAddressingMode::Offset)};
    const MachineOperand loadh[] = {machine_operand_preg(MachinePhysicalRegister::W2),
        machine_operand_memory(machine_register_preg(MachinePhysicalRegister::X9),
            MachineMemoryOffsetKind::Immediate, 2, MachineRegisterOperand{}, MachineAddressingMode::Offset)};
    const MachineOperand loadsw[] = {machine_operand_preg(MachinePhysicalRegister::X3),
        machine_operand_memory(machine_register_preg(MachinePhysicalRegister::X9),
            MachineMemoryOffsetKind::Immediate, 4, MachineRegisterOperand{}, MachineAddressingMode::Offset)};
    ok = ok && append(&module, bb, MachineOpcode::LEA, lea, 3U)
        && append(&module, bb, MachineOpcode::STR, mem, 2U)
        && append(&module, bb, MachineOpcode::LDRB, loadb, 2U)
        && append(&module, bb, MachineOpcode::LDRH, loadh, 2U)
        && append(&module, bb, MachineOpcode::LDRSW, loadsw, 2U);
    const MachineOperand ret[] = {machine_operand_preg(MachinePhysicalRegister::W0)};
    ok = ok && terminate(&module, bb, MachineOpcode::RETURN, ret, 1U);
    std::string text; MachineAArch64EmissionError error{};
    const bool emitted = ok && emit_to_string(&arena, &module, &text, &error);
    if (!emitted) std::printf("  emitter error: %.*s\n", static_cast<int>(error.message.size()), error.message.data());
    check(emitted, "frame-index LEA and scalar memory instructions emit");
    check(contains(text, "add x9, sp, #8") && contains(text, "str w0, [x9, #0]")
        && contains(text, "ldrb w1, [x9, #1]") && contains(text, "ldrh w2, [x9, #2]")
        && contains(text, "ldrsw x3, [x9, #4]"), "frame offsets and load/store widths are rendered");
    arena_destroy(&arena);
}

void test_conditions_and_branches() {
    Arena arena{}; MachineModule module{}; MachineFunction* fn = nullptr; MachineBasicBlock* b0 = nullptr;
    bool ok = arena_init(&arena) && machine_module_init(&module, &arena)
        && machine_module_add_function(&module, "branches", MachineType::Void, nullptr, 0U, &fn)
        && machine_function_create_block(&module, fn, "entry", &b0);
    MachineBasicBlock *b1=nullptr,*b2=nullptr,*b3=nullptr,*b4=nullptr,*b5=nullptr,*b6=nullptr;
    ok = ok && machine_function_create_block(&module, fn, "cond", &b1)
        && machine_function_create_block(&module, fn, "zero", &b2)
        && machine_function_create_block(&module, fn, "bit", &b3)
        && machine_function_create_block(&module, fn, "fallthrough", &b4)
        && machine_function_create_block(&module, fn, "nonzero", &b5)
        && machine_function_create_block(&module, fn, "nonzero_bit", &b6);
    fn->registers_allocated = true;
    const MachineOperand cmp[] = {machine_operand_preg(MachinePhysicalRegister::W0),
        machine_operand_preg(MachinePhysicalRegister::W1)};
    ok = ok && append(&module, b0, MachineOpcode::CMP, cmp, 2U);
    const MachineOperand bcond_target[] = {machine_operand_block(b1->id)};
    MachineInstruction bc = machine_terminator(MachineOpcode::BCond,
        bcond_target, 1U);
    bc.condition = MachineCondition::NE;
    ok = ok && machine_block_set_terminator(&module, b0, &bc)
        && machine_block_add_successor(&module, b0, b1->id)
        && machine_block_add_successor(&module, b0, b2->id);
    const MachineOperand cbz[] = {machine_operand_preg(MachinePhysicalRegister::W0), machine_operand_block(b2->id)};
    ok = ok && terminate(&module, b1, MachineOpcode::CBZ, cbz, 2U)
        && machine_block_add_successor(&module, b1, b2->id)
        && machine_block_add_successor(&module, b1, b3->id);
    const MachineOperand tbz[] = {machine_operand_preg(MachinePhysicalRegister::X1), machine_operand_immediate(7), machine_operand_block(b3->id)};
    ok = ok && terminate(&module, b2, MachineOpcode::TBZ, tbz, 3U)
        && machine_block_add_successor(&module, b2, b3->id)
        && machine_block_add_successor(&module, b2, b4->id);
    const MachineOperand cbnz[] = {machine_operand_preg(MachinePhysicalRegister::W2), machine_operand_block(b5->id)};
    ok = ok && terminate(&module, b3, MachineOpcode::CBNZ, cbnz, 2U)
        && machine_block_add_successor(&module, b3, b5->id)
        && machine_block_add_successor(&module, b3, b4->id);
    const MachineOperand tbnz[] = {machine_operand_preg(MachinePhysicalRegister::X3),
        machine_operand_immediate(5), machine_operand_block(b6->id)};
    ok = ok && terminate(&module, b4, MachineOpcode::TBNZ, tbnz, 3U)
        && machine_block_add_successor(&module, b4, b6->id)
        && machine_block_add_successor(&module, b4, b5->id)
        && terminate(&module, b5, MachineOpcode::RETURN, nullptr, 0U)
        && terminate(&module, b6, MachineOpcode::RETURN, nullptr, 0U);
    std::string text; MachineAArch64EmissionError error{};
    const bool emitted = ok && emit_to_string(&arena, &module, &text, &error);
    if (!emitted) std::printf("  branch emitter error: %.*s\n", static_cast<int>(error.message.size()), error.message.data());
    check(emitted, "conditional, zero-test and bit-test branch blocks emit");
    check(contains(text, "b.ne .Lbranches_1") && contains(text, "cbz w0, .Lbranches_2")
        && contains(text, "tbz x1, #7, .Lbranches_3")
        && contains(text, "cbnz w2, .Lbranches_5")
        && contains(text, "tbnz x3, #5, .Lbranches_6"),
        "B.cond, CBZ, CBNZ, TBZ and TBNZ targets resolve to local labels");
    arena_destroy(&arena);
}

void test_call_and_global_emission() {
    Arena arena{}; MachineModule module{}; MachineFunction* fn = nullptr; MachineBasicBlock* bb = nullptr;
    bool ok = arena_init(&arena) && make_module(&arena, &module, &fn, &bb,
        MachineType::Void, "call_global");
    fn->registers_allocated = true;
    MachineFunction* callee = nullptr;
    MachineBasicBlock* callee_block = nullptr;
    ok = ok && machine_module_add_function(&module, "external_runtime", MachineType::Void,
        nullptr, 0U, &callee)
        && machine_function_create_block(&module, callee, "entry", &callee_block);
    if (callee != nullptr) callee->registers_allocated = true;
    ok = ok && terminate(&module, callee_block, MachineOpcode::RETURN, nullptr, 0U);
    MachineCallInfo* call = nullptr;
    ok = ok && machine_call_info_init(&module, MachineType::Void, nullptr, 0U, false, &call);
    const MachineOperand target[] = {machine_operand_symbol("external_runtime")};
    MachineInstruction bl = machine_instruction(MachineOpcode::BL, target, 1U);
    bl.call_info = call;
    ok = ok && machine_block_append_instruction(&module, bb, &bl)
        && terminate(&module, bb, MachineOpcode::RETURN, nullptr, 0U);
    const MachineGlobal global{"global_counter", MachineType::I32, 4U, 4U, 17U, true, false, false};
    ok = ok && machine_module_add_global(&module, &global);
    std::string text; MachineAArch64EmissionError error{};
    const bool emitted = ok && emit_to_string(&arena, &module, &text, &error);
    if (!emitted) std::printf("  call emitter error: %.*s\n", static_cast<int>(error.message.size()), error.message.data());
    check(emitted, "direct call and initialized global emit");
    check(contains(text, "bl external_runtime") && contains(text, ".data")
        && contains(text, "global_counter:") && contains(text, ".word 17"),
        "external call and global data directives are emitted");
    arena_destroy(&arena);
}

void test_callee_saved_registers() {
    Arena arena{}; MachineModule module{}; MachineFunction* fn = nullptr; MachineBasicBlock* bb = nullptr;
    bool ok = arena_init(&arena) && make_module(&arena, &module, &fn, &bb,
        MachineType::I64, "callee_saved");
    fn->registers_allocated = true;
    const MachineOperand mov[] = {machine_operand_preg(MachinePhysicalRegister::X19), machine_operand_preg(MachinePhysicalRegister::X0)};
    const MachineOperand ret[] = {machine_operand_preg(MachinePhysicalRegister::X19)};
    ok = ok && append(&module, bb, MachineOpcode::MOV, mov, 2U)
        && terminate(&module, bb, MachineOpcode::RETURN, ret, 1U);
    std::string text; MachineAArch64EmissionError error{};
    const bool emitted = ok && emit_to_string(&arena, &module, &text, &error);
    check(emitted, "callee-saved register function emits");
    check(contains(text, "str x19, [sp, #0]") && contains(text, "ldr x19, [sp, #0]"),
        "callee-saved registers are preserved in the computed frame");
    arena_destroy(&arena);
}


void test_outgoing_stack_arguments_and_incoming_stack_arguments() {
    Arena arena{}; MachineModule module{};
    bool ok = arena_init(&arena) && machine_module_init(&module, &arena);
    MachineType parameter_types[11] = {
        MachineType::I8, MachineType::U8, MachineType::I16,
        MachineType::U16, MachineType::I32, MachineType::U32,
        MachineType::Bool, MachineType::I64, MachineType::I16,
        MachineType::I64, MachineType::Bool
    };
    MachineFunction* callee = nullptr;
    ok = ok && machine_module_add_function(&module, "eleven_mixed_args", MachineType::Void,
        parameter_types, 11U, &callee);
    MachineBasicBlock* callee_entry = nullptr;
    ok = ok && machine_function_create_block(&module, callee, "entry", &callee_entry);
    for (std::size_t i = 0U; i < 11U && ok; ++i) {
        MachineFunctionParameter parameter{};
        ok = machine_function_add_parameter(&module, callee, "p", parameter_types[i], &parameter);
        const MachineOperand arg_ops[] = {machine_operand_vreg(parameter.virtual_register_id),
            machine_operand_immediate(static_cast<std::int64_t>(i))};
        ok = ok && append(&module, callee_entry, MachineOpcode::ARG, arg_ops, 2U);
    }
    ok = ok && terminate(&module, callee_entry, MachineOpcode::RETURN, nullptr, 0U);

    MachineFunction* caller = nullptr; MachineBasicBlock* caller_entry = nullptr;
    ok = ok && machine_module_add_function(&module, "call_eleven_mixed", MachineType::Void,
        nullptr, 0U, &caller)
        && machine_function_create_block(&module, caller, "entry", &caller_entry);
    std::uint32_t held_value = 0U;
    ok = ok && machine_function_create_virtual_register(&module, caller, MachineType::I64, &held_value);
    const MachineOperand held_constant[] = {machine_operand_vreg(held_value), machine_operand_immediate(777)};
    ok = ok && append(&module, caller_entry, MachineOpcode::MOVZ, held_constant, 2U);
    MachineFrameIndex local_slot{};
    ok = ok && machine_function_add_stack_object(&module, caller, 8U, 8U,
        MachineStackObjectKind::Local, &local_slot);
    std::uint32_t values[11]{};
    for (std::size_t i = 0U; i < 11U && ok; ++i) {
        ok = machine_function_create_virtual_register(&module, caller, parameter_types[i], &values[i]);
        const MachineOperand constant[] = {machine_operand_vreg(values[i]),
            machine_operand_immediate(static_cast<std::int64_t>(100U + i))};
        ok = ok && append(&module, caller_entry, MachineOpcode::MOVZ, constant, 2U);
    }
    MachineCallInfo* call = nullptr;
    ok = ok && machine_call_info_init(&module, MachineType::Void, parameter_types,
        11U, false, &call);
    for (std::size_t i = 0U; i < 11U && ok; ++i)
        ok = machine_call_info_set_argument(call, i, values[i]);
    const MachineOperand target[] = {machine_operand_symbol("eleven_mixed_args")};
    MachineInstruction bl = machine_instruction(MachineOpcode::BL, target, 1U);
    bl.call_info = call;
    ok = ok && machine_block_append_instruction(&module, caller_entry, &bl);
    std::uint32_t after_call = 0U;
    ok = ok && machine_function_create_virtual_register(&module, caller, MachineType::I64, &after_call);
    const MachineOperand add_after_call[] = {machine_operand_vreg(after_call),
        machine_operand_vreg(held_value), machine_operand_immediate(1)};
    const MachineOperand store_after_call[] = {machine_operand_vreg(after_call),
        machine_operand_memory_frame_index(local_slot.id, MachineMemoryOffsetKind::None,
            0, MachineRegisterOperand{}, MachineAddressingMode::Offset)};
    ok = ok && append(&module, caller_entry, MachineOpcode::ADD, add_after_call, 3U)
        && append(&module, caller_entry, MachineOpcode::STR, store_after_call, 2U)
        && terminate(&module, caller_entry, MachineOpcode::RETURN, nullptr, 0U);

    RAFunctionAllocationResult callee_allocation{};
    RAFunctionAllocationResult caller_allocation{};
    ok = ok && ra_allocate_function(&arena, &module, callee, 8U, &callee_allocation)
        && ra_apply_physical_registers(&callee_allocation.final_context)
        && ra_allocate_function(&arena, &module, caller, 8U, &caller_allocation)
        && ra_apply_physical_registers(&caller_allocation.final_context);
    std::string text; MachineAArch64EmissionError error{};
    const bool emitted = ok && emit_to_string(&arena, &module, &text, &error);
    if (!emitted) std::printf("  ABI emitter error: %.*s\\n", static_cast<int>(error.message.size()), error.message.data());
    check(emitted, "AAPCS64 eleven-argument mixed-width caller and callee emit after real register allocation");
    check(contains(text, "strh w") && contains(text, "[sp, #0]")
        && contains(text, "str x") && contains(text, "[sp, #8]")
        && contains(text, "ldrsh w") && contains(text, "[sp, #16]")
        && contains(text, "ldr x") && contains(text, "[sp, #24]")
        && contains(text, "strb w") && contains(text, "[sp, #16]")
        && contains(text, "ldrb w") && contains(text, "[sp, #32]"),
        "outgoing and incoming stack arguments use 8-byte slots and correct narrow, boolean and wide access widths");
    check(contains(text, "str x19") || contains(text, "str x20") || contains(text, "str x21")
        || contains(text, "str x22") || contains(text, "str x23") || contains(text, "str x24")
        || contains(text, "str x25") || contains(text, "str x26") || contains(text, "str x27")
        || contains(text, "str x28"), "live-across-call value uses a preserved callee-saved register");
    check(contains(text, "mov x11, x3") || contains(text, "mov x12, x4")
        || contains(text, "mov x13, x5"),
        "parallel argument-copy cycles are broken with a reserved scratch register");
    arena_destroy(&arena);
}

void test_all_memory_forms_and_flag_ops() {
    Arena arena{}; MachineModule module{}; MachineFunction* fn = nullptr; MachineBasicBlock* bb = nullptr;
    bool ok = arena_init(&arena) && make_module(&arena, &module, &fn, &bb,
        MachineType::I32, "memory_flags");
    fn->registers_allocated = true;
    const MachineOperand cmp[] = {machine_operand_preg(MachinePhysicalRegister::W0), machine_operand_preg(MachinePhysicalRegister::W1)};
    const MachineOperand set[] = {machine_operand_preg(MachinePhysicalRegister::W2)};
    const MachineOperand csel[] = {machine_operand_preg(MachinePhysicalRegister::W3), machine_operand_preg(MachinePhysicalRegister::W0), machine_operand_preg(MachinePhysicalRegister::W1)};
    ok = ok && append(&module, bb, MachineOpcode::CMP, cmp, 2U)
        && append(&module, bb, MachineOpcode::CMN, cmp, 2U)
        && append(&module, bb, MachineOpcode::TST, cmp, 2U);
    MachineInstruction cset = machine_instruction(MachineOpcode::CSET, set, 1U);
    cset.condition = MachineCondition::LT;
    MachineInstruction select = machine_instruction(MachineOpcode::CSEL, csel, 3U);
    select.condition = MachineCondition::GE;
    ok = ok && machine_block_append_instruction(&module, bb, &cset)
        && machine_block_append_instruction(&module, bb, &select);
    for (std::uint8_t condition = 0U; condition < 10U && ok; ++condition) {
        const MachineOperand condition_destination[] = {
            machine_operand_preg(static_cast<MachinePhysicalRegister>(
                static_cast<std::uint8_t>(MachinePhysicalRegister::W10) + condition))
        };
        MachineInstruction condition_set = machine_instruction(
            MachineOpcode::CSET, condition_destination, 1U);
        condition_set.condition = static_cast<MachineCondition>(condition);
        ok = machine_block_append_instruction(&module, bb, &condition_set);
    }
    const auto memory = [](MachinePhysicalRegister base, std::int64_t offset,
        MachineAddressingMode mode) {
        return machine_operand_memory(machine_register_preg(base),
            MachineMemoryOffsetKind::Immediate, offset, MachineRegisterOperand{}, mode);
    };
    const MachineOperand ldrsb[] = {machine_operand_preg(MachinePhysicalRegister::W4), memory(MachinePhysicalRegister::X5, 1, MachineAddressingMode::Offset)};
    const MachineOperand ldrsh[] = {machine_operand_preg(MachinePhysicalRegister::W6), memory(MachinePhysicalRegister::X5, 2, MachineAddressingMode::Offset)};
    const MachineOperand ldr[] = {machine_operand_preg(MachinePhysicalRegister::W7), memory(MachinePhysicalRegister::X5, 4, MachineAddressingMode::PreIndexed)};
    const MachineOperand ldrb[] = {machine_operand_preg(MachinePhysicalRegister::W8), memory(MachinePhysicalRegister::X5, 1, MachineAddressingMode::PostIndexed)};
    const MachineOperand strb[] = {machine_operand_preg(MachinePhysicalRegister::W0), memory(MachinePhysicalRegister::X5, 1, MachineAddressingMode::Offset)};
    const MachineOperand strh[] = {machine_operand_preg(MachinePhysicalRegister::W0), memory(MachinePhysicalRegister::X5, 2, MachineAddressingMode::Offset)};
    const MachineOperand str[] = {machine_operand_preg(MachinePhysicalRegister::W0), memory(MachinePhysicalRegister::X5, 4, MachineAddressingMode::Offset)};
    const MachineOperand ldrsw[] = {machine_operand_preg(MachinePhysicalRegister::X9), memory(MachinePhysicalRegister::X5, 4, MachineAddressingMode::Offset)};
    const MachineOperand ldur_negative[] = {machine_operand_preg(MachinePhysicalRegister::W10), memory(MachinePhysicalRegister::X5, -1, MachineAddressingMode::Offset)};
    ok = ok && append(&module, bb, MachineOpcode::LDRSB, ldrsb, 2U)
        && append(&module, bb, MachineOpcode::LDRSH, ldrsh, 2U)
        && append(&module, bb, MachineOpcode::LDR, ldr, 2U)
        && append(&module, bb, MachineOpcode::LDRB, ldrb, 2U)
        && append(&module, bb, MachineOpcode::LDRSW, ldrsw, 2U)
        && append(&module, bb, MachineOpcode::LDRSB, ldur_negative, 2U)
        && append(&module, bb, MachineOpcode::STRB, strb, 2U)
        && append(&module, bb, MachineOpcode::STRH, strh, 2U)
        && append(&module, bb, MachineOpcode::STR, str, 2U);
    const MachineOperand ret[] = {machine_operand_preg(MachinePhysicalRegister::W0)};
    ok = ok && terminate(&module, bb, MachineOpcode::RETURN, ret, 1U);
    std::string text; MachineAArch64EmissionError error{};
    const bool emitted = ok && emit_to_string(&arena, &module, &text, &error);
    if (!emitted) std::printf("  memory/flags error: %.*s\\n", static_cast<int>(error.message.size()), error.message.data());
    check(emitted, "all signed/unsigned scalar loads, stores, flag and conditional-select forms emit");
    check(contains(text, "ldrsb w4") && contains(text, "ldrsh w6")
        && contains(text, "ldr w7, [x5, #4]!") && contains(text, "ldrb w8, [x5], #1")
        && contains(text, "ldursb w10, [x5, #-1]")
        && contains(text, "strb w0") && contains(text, "strh w0") && contains(text, "str w0")
        && contains(text, "cset w2, lt") && contains(text, "cset w10, eq")
        && contains(text, "cset w19, hs") && contains(text, "csel w3, w0, w1, ge"),
        "memory addressing modes and condition-code suffixes render correctly");
    arena_destroy(&arena);
}


void test_remaining_opcodes_and_global_sections() {
    Arena arena{}; MachineModule module{}; MachineFunction* fn = nullptr; MachineBasicBlock* bb = nullptr;
    bool ok = arena_init(&arena) && make_module(&arena, &module, &fn, &bb,
        MachineType::Void, "remaining_ops");
    fn->registers_allocated = true;
    const MachineGlobal data{"global_storage", MachineType::I64, 8U, 8U, 0x1234U, true, false, false};
    const MachineGlobal bss{"zero_global", MachineType::I32, 4U, 4U, 0U, true, true, false};
    const MachineGlobal aggregate{"aggregate_global", MachineType::Void, 16U, 8U, 0U, true, true, true};
    const MachineGlobal boolean_constant{"flag_constant", MachineType::Bool, 1U, 1U, 1U, false, false, false};
    ok = ok && machine_module_add_global(&module, &data)
        && machine_module_add_global(&module, &bss)
        && machine_module_add_global(&module, &aggregate)
        && machine_module_add_global(&module, &boolean_constant);
    const MachineOperand mov_imm[] = {machine_operand_preg(MachinePhysicalRegister::X11),
        machine_operand_immediate(static_cast<std::int64_t>(UINT64_C(0x123456789abcdef0)))};
    const MachineOperand lea_symbol[] = {machine_operand_preg(MachinePhysicalRegister::X10),
        machine_operand_symbol("global_storage"), machine_operand_immediate(4)};
    const MachineOperand reg_offset[] = {machine_operand_preg(MachinePhysicalRegister::X12),
        machine_operand_memory(machine_register_preg(MachinePhysicalRegister::X1),
            MachineMemoryOffsetKind::Register, 0,
            machine_register_preg(MachinePhysicalRegister::W2), MachineAddressingMode::Offset)};
    ok = ok && append(&module, bb, MachineOpcode::MOV, mov_imm, 2U)
        && append(&module, bb, MachineOpcode::LEA, lea_symbol, 3U)
        && append(&module, bb, MachineOpcode::LDR, reg_offset, 2U)
        && terminate(&module, bb, MachineOpcode::RETURN, nullptr, 0U);
    std::string text; MachineAArch64EmissionError error{};
    const bool emitted = ok && emit_to_string(&arena, &module, &text, &error);
    if (!emitted) std::printf("  remaining opcode error: %.*s\\n", static_cast<int>(error.message.size()), error.message.data());
    check(emitted, "wide MOV immediate, symbol LEA, register-offset memory and globals emit");
    check(contains(text, "movz x11, #57072") && contains(text, "movk x11, #39612, lsl #16")
        && contains(text, "adrp x10, global_storage") && contains(text, ":lo12:global_storage")
        && contains(text, "ldr x12, [x1, w2, uxtw]") && contains(text, ".bss")
        && contains(text, "zero_global:") && contains(text, ".zero 16")
        && contains(text, ".rodata") && contains(text, "flag_constant:")
        && contains(text, ".byte 1"),
        "large constants, PC-relative symbols, register offsets and zero-filled globals render");
    arena_destroy(&arena);
}

void test_direct_call_result_and_indirect_call() {
    Arena arena{}; MachineModule module{};
    bool ok = arena_init(&arena) && machine_module_init(&module, &arena);
    MachineFunction* callee = nullptr; MachineBasicBlock* callee_block = nullptr;
    ok = ok && machine_module_add_function(&module, "return_value", MachineType::I64,
        nullptr, 0U, &callee)
        && machine_function_create_block(&module, callee, "entry", &callee_block);
    callee->registers_allocated = true;
    const MachineOperand return_x0[] = {machine_operand_preg(MachinePhysicalRegister::X0)};
    ok = ok && terminate(&module, callee_block, MachineOpcode::RETURN, return_x0, 1U);

    MachineFunction* caller = nullptr; MachineBasicBlock* caller_block = nullptr;
    ok = ok && machine_module_add_function(&module, "call_result", MachineType::I64,
        nullptr, 0U, &caller)
        && machine_function_create_block(&module, caller, "entry", &caller_block);
    std::uint32_t result_id = 0U;
    ok = ok && machine_function_create_virtual_register(&module, caller, MachineType::I64, &result_id);
    MachineCallInfo* direct_info = nullptr;
    ok = ok && machine_call_info_init(&module, MachineType::I64, nullptr, 0U, false, &direct_info)
        && machine_call_info_set_result(direct_info, result_id);
    const MachineOperand direct_target[] = {machine_operand_symbol("return_value")};
    MachineInstruction direct = machine_instruction(MachineOpcode::BL, direct_target, 1U);
    direct.call_info = direct_info;
    const MachineOperand call_result_return[] = {machine_operand_vreg(result_id)};
    ok = ok && machine_block_append_instruction(&module, caller_block, &direct)
        && terminate(&module, caller_block, MachineOpcode::RETURN,
            call_result_return, 1U);
    RAFunctionAllocationResult allocation{};
    ok = ok && ra_allocate_function(&arena, &module, caller, 8U, &allocation)
        && ra_apply_physical_registers(&allocation.final_context);
    if (ok) {
        // Force a legal non-X0 post-call destination to exercise the ABI copy path.
        direct_info->result_destination_register = MachinePhysicalRegister::X19;
        caller_block->terminator->operands[0] = machine_operand_preg(MachinePhysicalRegister::X19);
    }
    std::string text; MachineAArch64EmissionError error{};
    const bool emitted = ok && emit_to_string(&arena, &module, &text, &error);
    if (!emitted) std::printf("  call result error: %.*s\\n", static_cast<int>(error.message.size()), error.message.data());
    check(emitted, "direct call return-value metadata lowers and emits after allocation");
    check(contains(text, "bl return_value") && contains(text, "mov x19, x0")
        && contains(text, "mov x0, x19") && contains(text, "call_result_epilogue"),
        "call result is copied from ABI X0 into its assigned destination before return");
    arena_destroy(&arena);

    Arena arena2{}; MachineModule module2{}; MachineFunction* target_fn = nullptr; MachineBasicBlock* target_bb = nullptr;
    ok = arena_init(&arena2) && make_module(&arena2, &module2, &target_fn, &target_bb,
        MachineType::Void, "indirect_target");
    MachineFunction* indirect_callee = nullptr; MachineBasicBlock* indirect_callee_bb = nullptr;
    ok = ok && machine_module_add_function(&module2, "void_target", MachineType::Void,
        nullptr, 0U, &indirect_callee)
        && machine_function_create_block(&module2, indirect_callee, "entry", &indirect_callee_bb);
    indirect_callee->registers_allocated = true;
    ok = ok && terminate(&module2, indirect_callee_bb, MachineOpcode::RETURN, nullptr, 0U);
    std::uint32_t function_pointer = 0U;
    ok = ok && machine_function_create_virtual_register(&module2, target_fn, MachineType::Ptr, &function_pointer);
    const MachineOperand address[] = {machine_operand_vreg(function_pointer),
        machine_operand_symbol("void_target"), machine_operand_immediate(0)};
    ok = ok && append(&module2, target_bb, MachineOpcode::LEA, address, 3U);
    MachineCallInfo* indirect_info = nullptr;
    ok = ok && machine_call_info_init(&module2, MachineType::Void, nullptr, 0U, true, &indirect_info);
    const MachineOperand indirect_target[] = {machine_operand_vreg(function_pointer)};
    MachineInstruction indirect = machine_instruction(MachineOpcode::BLR, indirect_target, 1U);
    indirect.call_info = indirect_info;
    ok = ok && machine_block_append_instruction(&module2, target_bb, &indirect)
        && terminate(&module2, target_bb, MachineOpcode::RETURN, nullptr, 0U);
    RAFunctionAllocationResult indirect_allocation{};
    ok = ok && ra_allocate_function(&arena2, &module2, target_fn, 8U, &indirect_allocation)
        && ra_apply_physical_registers(&indirect_allocation.final_context);
    text.clear(); error = MachineAArch64EmissionError{};
    const bool indirect_emitted = ok && emit_to_string(&arena2, &module2, &text, &error);
    if (!indirect_emitted) std::printf("  indirect call error: %.*s\\n", static_cast<int>(error.message.size()), error.message.data());
    check(indirect_emitted && contains(text, "mov x8, x0") && contains(text, "blr x8"),
        "indirect call target in an argument register is preserved before BLR");
    arena_destroy(&arena2);
}

void test_unconditional_branch_and_indirect_branch() {
    Arena arena{}; MachineModule module{}; MachineFunction* fn = nullptr; MachineBasicBlock* b0 = nullptr;
    bool ok = arena_init(&arena) && machine_module_init(&module, &arena)
        && machine_module_add_function(&module, "unconditional", MachineType::Void, nullptr, 0U, &fn)
        && machine_function_create_block(&module, fn, "entry", &b0);
    MachineBasicBlock* b1 = nullptr;
    ok = ok && machine_function_create_block(&module, fn, "target", &b1);
    fn->registers_allocated = true;
    const MachineOperand target[] = {machine_operand_block(b1->id)};
    ok = ok && terminate(&module, b0, MachineOpcode::B, target, 1U)
        && machine_block_add_successor(&module, b0, b1->id)
        && terminate(&module, b1, MachineOpcode::RET, nullptr, 0U);
    std::string text; MachineAArch64EmissionError error{};
    const bool emitted = ok && emit_to_string(&arena, &module, &text, &error);
    check(emitted && contains(text, "b .Lunconditional_1"),
        "unconditional basic-block branch resolves to its label");
    arena_destroy(&arena);

    Arena arena2{}; MachineModule module2{}; MachineFunction* branch_fn = nullptr; MachineBasicBlock* branch_bb = nullptr;
    ok = arena_init(&arena2) && make_module(&arena2, &module2, &branch_fn, &branch_bb,
        MachineType::Void, "indirect_branch");
    branch_fn->registers_allocated = true;
    const MachineOperand branch_target[] = {machine_operand_preg(MachinePhysicalRegister::X16)};
    ok = ok && terminate(&module2, branch_bb, MachineOpcode::BR, branch_target, 1U);
    text.clear(); error = MachineAArch64EmissionError{};
    const bool branch_emitted = ok && emit_to_string(&arena2, &module2, &text, &error);
    check(branch_emitted && contains(text, "br x16"), "indirect branch emits BR with physical target");
    arena_destroy(&arena2);
}


void test_large_stack_frames_and_offsets() {
    Arena arena{}; MachineModule module{}; MachineFunction* fn = nullptr; MachineBasicBlock* bb = nullptr;
    bool ok = arena_init(&arena) && make_module(&arena, &module, &fn, &bb,
        MachineType::I64, "large_frame");
    fn->registers_allocated = true;
    MachineFrameIndex large_object{}; MachineFrameIndex tail_object{};
    ok = ok && machine_function_add_stack_object(&module, fn, 40000U, 8U,
        MachineStackObjectKind::Local, &large_object)
        && machine_function_add_stack_object(&module, fn, 8U, 8U,
            MachineStackObjectKind::Local, &tail_object);
    const MachineOperand touch_callee_saved[] = {machine_operand_preg(MachinePhysicalRegister::X19),
        machine_operand_preg(MachinePhysicalRegister::X0)};
    const MachineOperand large_store[] = {machine_operand_preg(MachinePhysicalRegister::X19),
        machine_operand_memory_frame_index(tail_object.id, MachineMemoryOffsetKind::None,
            0, MachineRegisterOperand{}, MachineAddressingMode::Offset)};
    const MachineOperand ret[] = {machine_operand_preg(MachinePhysicalRegister::X19)};
    ok = ok && append(&module, bb, MachineOpcode::MOV, touch_callee_saved, 2U)
        && append(&module, bb, MachineOpcode::STR, large_store, 2U)
        && terminate(&module, bb, MachineOpcode::RETURN, ret, 1U);
    std::string text; MachineAArch64EmissionError error{};
    const bool emitted = ok && emit_to_string(&arena, &module, &text, &error);
    if (!emitted) std::printf("  large frame error: %.*s\\n", static_cast<int>(error.message.size()), error.message.data());
    check(emitted, "large stack frame, large frame-index offset and distant callee-save slot emit");
    check(contains(text, "sub sp, sp, #9, lsl #12")
        && contains(text, "add x30, sp, #9, lsl #12")
        && contains(text, "str x19, [x30]") && contains(text, "ldr x19, [x30]"),
        "large frame adjustments and distant frame objects use synthesized addresses");
    arena_destroy(&arena);
}

void test_rejects_unallocated_and_synthesizes_large_memory_offset() {
    Arena arena{}; MachineModule module{}; MachineFunction* fn = nullptr; MachineBasicBlock* bb = nullptr;
    bool ok = arena_init(&arena) && make_module(&arena, &module, &fn, &bb,
        MachineType::Void, "bad_emit");
    ok = ok && terminate(&module, bb, MachineOpcode::RETURN, nullptr, 0U);
    std::string text; MachineAArch64EmissionError error{};
    check(ok && !emit_to_string(&arena, &module, &text, &error),
        "emitter rejects a function that has not undergone register allocation");
    arena_destroy(&arena);

    Arena arena2{}; MachineModule module2{}; MachineFunction* fn2 = nullptr; MachineBasicBlock* bb2 = nullptr;
    ok = arena_init(&arena2) && make_module(&arena2, &module2, &fn2, &bb2,
        MachineType::Void, "bad_offset");
    fn2->registers_allocated = true;
    const MachineOperand load[] = {machine_operand_preg(MachinePhysicalRegister::W0),
        machine_operand_memory(machine_register_preg(MachinePhysicalRegister::X1),
            MachineMemoryOffsetKind::Immediate, 16384, MachineRegisterOperand{}, MachineAddressingMode::Offset)};
    ok = ok && append(&module2, bb2, MachineOpcode::LDR, load, 2U)
        && terminate(&module2, bb2, MachineOpcode::RETURN, nullptr, 0U);
    error = MachineAArch64EmissionError{};
    const bool large_offset_emitted = ok && emit_to_string(&arena2, &module2, &text, &error);
    check(large_offset_emitted && contains(text, "add x30, x1, #4, lsl #12")
        && contains(text, "ldr w0, [x30, #0]"),
        "emitter synthesizes an address for out-of-range scaled memory offsets");
    arena_destroy(&arena2);
}

} // namespace

int main() {
    test_minimal_function_and_prologue();
    test_integer_opcode_families();
    test_memory_and_frame_index();
    test_conditions_and_branches();
    test_call_and_global_emission();
    test_callee_saved_registers();
    test_outgoing_stack_arguments_and_incoming_stack_arguments();
    test_all_memory_forms_and_flag_ops();
    test_remaining_opcodes_and_global_sections();
    test_direct_call_result_and_indirect_call();
    test_unconditional_branch_and_indirect_branch();
    test_large_stack_frames_and_offsets();
    test_rejects_unallocated_and_synthesizes_large_memory_offset();
    FILE* assembly = std::fopen("phase5_emitter_validation.s", "wb");
    if (assembly != nullptr) {
        (void)std::fwrite(all_assembly.data(), 1U, all_assembly.size(), assembly);
        (void)std::fclose(assembly);
    }
    std::printf("\n%u tests, %u failures\n", static_cast<unsigned>(tests), static_cast<unsigned>(failures));
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
