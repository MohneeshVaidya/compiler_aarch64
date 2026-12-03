#include "machine_ir.hpp"

#include "arena.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>

template <typename T>
static bool grow_array(
    Arena* arena,
    T** items,
    std::size_t count,
    std::size_t* capacity
) {
    if (arena == nullptr || items == nullptr || capacity == nullptr) {
        return false;
    }
    if (count < *capacity) {
        return true;
    }
    std::size_t new_capacity = (*capacity == 0U) ? 4U : *capacity * 2U;
    if (new_capacity < *capacity
        || new_capacity > (std::numeric_limits<std::size_t>::max)() / sizeof(T)) {
        return false;
    }
    void* memory = nullptr;
    if (!arena_allocate_array(arena, new_capacity, sizeof(T), alignof(T), &memory)) {
        return false;
    }
    T* new_items = static_cast<T*>(memory);
    for (std::size_t i = 0; i < count; ++i) {
        new_items[i] = (*items)[i];
    }
    *items = new_items;
    *capacity = new_capacity;
    return true;
}

static bool valid_machine_type(MachineType type) {
    return static_cast<std::uint8_t>(type)
        <= static_cast<std::uint8_t>(MachineType::Void);
}

bool machine_type_from_semantic(
    const SemType* semantic_type,
    MachineType* result
) {
    if (semantic_type == nullptr || result == nullptr) {
        return false;
    }
    if (semantic_type->kind == SemTypeKind::Pointer) {
        *result = MachineType::Ptr;
        return true;
    }
    if (semantic_type->kind != SemTypeKind::Primitive) {
        return false;
    }
    switch (semantic_type->data.primitive) {
        case PrimitiveType::I8: *result = MachineType::I8; return true;
        case PrimitiveType::I16: *result = MachineType::I16; return true;
        case PrimitiveType::I32: *result = MachineType::I32; return true;
        case PrimitiveType::I64: *result = MachineType::I64; return true;
        case PrimitiveType::U8: *result = MachineType::U8; return true;
        case PrimitiveType::U16: *result = MachineType::U16; return true;
        case PrimitiveType::U32: *result = MachineType::U32; return true;
        case PrimitiveType::U64: *result = MachineType::U64; return true;
        case PrimitiveType::Bool: *result = MachineType::Bool; return true;
        case PrimitiveType::Void: *result = MachineType::Void; return true;
    }
    return false;
}

std::uint8_t machine_type_width(MachineType type) {
    switch (type) {
        case MachineType::I8:
        case MachineType::U8: return 8U;
        case MachineType::I16:
        case MachineType::U16: return 16U;
        case MachineType::I32:
        case MachineType::U32:
        case MachineType::Bool: return 32U;
        case MachineType::I64:
        case MachineType::U64:
        case MachineType::Ptr: return 64U;
        case MachineType::Void: return 0U;
    }
    return 0U;
}

bool machine_type_is_integer(MachineType type) {
    return type >= MachineType::I8 && type <= MachineType::U64;
}

bool machine_type_is_signed(MachineType type) {
    return type >= MachineType::I8 && type <= MachineType::I64;
}

bool machine_physical_register_valid(MachinePhysicalRegister reg) {
    return static_cast<std::uint8_t>(reg)
        <= static_cast<std::uint8_t>(MachinePhysicalRegister::WZR);
}

std::uint8_t machine_physical_register_alias(MachinePhysicalRegister reg) {
    const std::uint8_t value = static_cast<std::uint8_t>(reg);
    if (value <= 30U) {
        return value;
    }
    if (value >= 31U && value <= 61U) {
        return static_cast<std::uint8_t>(value - 31U);
    }
    if (reg == MachinePhysicalRegister::SP || reg == MachinePhysicalRegister::WSP) {
        return 31U;
    }
    if (reg == MachinePhysicalRegister::XZR || reg == MachinePhysicalRegister::WZR) {
        return 32U;
    }
    return 255U;
}

bool machine_physical_register_is_64_bit(MachinePhysicalRegister reg) {
    const std::uint8_t value = static_cast<std::uint8_t>(reg);
    return value <= 30U
        || reg == MachinePhysicalRegister::SP
        || reg == MachinePhysicalRegister::XZR;
}

static void set_machine_error(
    MachineIRError* error,
    MachineIRErrorKind kind,
    std::uint32_t function_index,
    std::uint32_t block_id,
    std::size_t instruction_index,
    std::string_view message
) {
    if (error == nullptr || error->kind != MachineIRErrorKind::None) {
        return;
    }
    error->kind = kind;
    error->function_index = function_index;
    error->block_id = block_id;
    error->instruction_index = instruction_index;
    error->message = message;
}

bool machine_module_init(MachineModule* module, Arena* arena) {
    if (module == nullptr || arena == nullptr) {
        return false;
    }
    module->arena = arena;
    module->functions = nullptr;
    module->function_count = 0U;
    module->function_capacity = 0U;
    module->globals = nullptr;
    module->global_count = 0U;
    module->global_capacity = 0U;
    return true;
}

bool machine_module_add_function(
    MachineModule* module,
    std::string_view name,
    MachineType return_type,
    const MachineType* parameter_types,
    std::size_t parameter_count,
    MachineFunction** result
) {
    if (module == nullptr || module->arena == nullptr || result == nullptr
        || name.empty() || !valid_machine_type(return_type)
        || (parameter_count != 0U && parameter_types == nullptr)
        || parameter_count > static_cast<std::size_t>(
            (std::numeric_limits<std::uint32_t>::max)())) {
        return false;
    }
    for (std::size_t i = 0; i < module->function_count; ++i) {
        if (module->functions[i]->name == name) {
            return false;
        }
    }
    for (std::size_t i = 0; i < parameter_count; ++i) {
        if (!valid_machine_type(parameter_types[i])
            || parameter_types[i] == MachineType::Void) {
            return false;
        }
    }
    if (!grow_array(module->arena, &module->functions, module->function_count,
            &module->function_capacity)) {
        return false;
    }
    void* memory = nullptr;
    if (!arena_allocate(module->arena, sizeof(MachineFunction),
            alignof(MachineFunction), &memory)) {
        return false;
    }
    MachineFunction* function = static_cast<MachineFunction*>(memory);
    function->name = name;
    function->return_type = return_type;
    function->calling_convention = MachineCallingConvention::AAPCS64;
    function->parameters = nullptr;
    function->parameter_count = 0U;
    function->parameter_capacity = 0U;
    function->signature_parameter_types = nullptr;
    function->signature_parameter_count = 0U;
    function->signature_parameter_capacity = 0U;
    function->signature_is_explicit =
        parameter_types != nullptr || parameter_count != 0U;
    if (parameter_count != 0U) {
        void* parameter_memory = nullptr;
        if (!arena_allocate_array(module->arena, parameter_count,
                sizeof(MachineType), alignof(MachineType), &parameter_memory)) {
            return false;
        }
        function->signature_parameter_types =
            static_cast<MachineType*>(parameter_memory);
        for (std::size_t i = 0; i < parameter_count; ++i) {
            function->signature_parameter_types[i] = parameter_types[i];
        }
        function->signature_parameter_count = parameter_count;
        function->signature_parameter_capacity = parameter_count;
    }
    function->virtual_registers = nullptr;
    function->virtual_register_count = 0U;
    function->virtual_register_capacity = 0U;
    function->stack_objects = nullptr;
    function->stack_object_count = 0U;
    function->stack_object_capacity = 0U;
    function->basic_blocks = nullptr;
    function->basic_block_count = 0U;
    function->basic_block_capacity = 0U;
    function->next_virtual_register_id = 0U;
    function->next_frame_index = 0U;
    function->next_block_id = 0U;
    function->entry_block_id = 0U;
    function->has_entry_block = false;
    function->is_declaration = false;
    function->registers_allocated = false;
    module->functions[module->function_count] = function;
    ++module->function_count;
    *result = function;
    return true;
}

bool machine_module_add_global(
    MachineModule* module,
    const MachineGlobal* global
) {
    if (module == nullptr || module->arena == nullptr || global == nullptr
        || global->name.empty() || !valid_machine_type(global->type)
        || (global->type == MachineType::Void && !global->is_aggregate)
        || (global->type != MachineType::Void && global->is_aggregate)
        || global->size == 0U || global->alignment == 0U
        || (global->alignment & (global->alignment - 1U)) != 0U) {
        return false;
    }
    for (std::size_t i = 0; i < module->global_count; ++i) {
        if (module->globals[i].name == global->name) {
            return false;
        }
    }
    if (!grow_array(module->arena, &module->globals, module->global_count,
            &module->global_capacity)) {
        return false;
    }
    module->globals[module->global_count] = *global;
    ++module->global_count;
    return true;
}

MachineVirtualRegister* machine_function_get_virtual_register(
    MachineFunction* function,
    std::uint32_t id
) {
    if (function == nullptr) {
        return nullptr;
    }
    for (std::size_t i = 0; i < function->virtual_register_count; ++i) {
        if (function->virtual_registers[i].id == id) {
            return &function->virtual_registers[i];
        }
    }
    return nullptr;
}

bool machine_function_create_virtual_register(
    MachineModule* module,
    MachineFunction* function,
    MachineType type,
    std::uint32_t* result_id
) {
    if (module == nullptr || module->arena == nullptr || function == nullptr
        || result_id == nullptr || !valid_machine_type(type)
        || type == MachineType::Void
        || function->next_virtual_register_id
            == (std::numeric_limits<std::uint32_t>::max)()) {
        return false;
    }
    if (!grow_array(module->arena, &function->virtual_registers,
            function->virtual_register_count,
            &function->virtual_register_capacity)) {
        return false;
    }
    MachineVirtualRegister reg{};
    reg.id = function->next_virtual_register_id;
    reg.type = type;
    reg.width = machine_type_width(type);
    function->virtual_registers[function->virtual_register_count] = reg;
    ++function->virtual_register_count;
    ++function->next_virtual_register_id;
    *result_id = reg.id;
    return true;
}

bool machine_function_add_parameter(
    MachineModule* module,
    MachineFunction* function,
    std::string_view name,
    MachineType type,
    MachineFunctionParameter* result
) {
    if (module == nullptr || function == nullptr || result == nullptr
        || name.empty() || type == MachineType::Void) {
        return false;
    }
    if (function->signature_is_explicit) {
        if (function->parameter_count >= function->signature_parameter_count
            || function->signature_parameter_types[function->parameter_count] != type) {
            return false;
        }
    } else {
        if (!grow_array(module->arena, &function->signature_parameter_types,
                function->signature_parameter_count,
                &function->signature_parameter_capacity)) {
            return false;
        }
    }
    std::uint32_t id = 0U;
    if (!machine_function_create_virtual_register(module, function, type, &id)
        || !grow_array(module->arena, &function->parameters,
            function->parameter_count, &function->parameter_capacity)) {
        return false;
    }
    MachineFunctionParameter parameter{};
    parameter.name = name;
    parameter.type = type;
    parameter.virtual_register_id = id;
    parameter.index = static_cast<std::uint32_t>(function->parameter_count);
    parameter.passed_in_register = function->parameter_count < 8U;
    parameter.stack_argument_index = function->parameter_count < 8U
        ? 0U : static_cast<std::uint32_t>(function->parameter_count - 8U);
    parameter.required_register = function->parameter_count < 8U
        ? static_cast<MachinePhysicalRegister>(
            static_cast<std::uint8_t>(MachinePhysicalRegister::X0)
            + static_cast<std::uint8_t>(function->parameter_count))
        : MachinePhysicalRegister::X0;
    if (!function->signature_is_explicit) {
        function->signature_parameter_types[function->signature_parameter_count] = type;
        ++function->signature_parameter_count;
    }
    function->parameters[function->parameter_count] = parameter;
    ++function->parameter_count;
    *result = parameter;
    return true;
}

bool machine_function_create_block(
    MachineModule* module,
    MachineFunction* function,
    std::string_view name,
    MachineBasicBlock** result
) {
    if (module == nullptr || module->arena == nullptr || function == nullptr
        || result == nullptr || name.empty()
        || function->next_block_id == (std::numeric_limits<std::uint32_t>::max)()) {
        return false;
    }
    for (std::size_t i = 0; i < function->basic_block_count; ++i) {
        if (function->basic_blocks[i]->name == name) {
            return false;
        }
    }
    if (!grow_array(module->arena, &function->basic_blocks,
            function->basic_block_count, &function->basic_block_capacity)) {
        return false;
    }
    void* block_memory = nullptr;
    if (!arena_allocate(module->arena, sizeof(MachineBasicBlock),
            alignof(MachineBasicBlock), &block_memory)) {
        return false;
    }
    MachineBasicBlock* block = static_cast<MachineBasicBlock*>(block_memory);
    block->id = function->next_block_id;
    block->name = name;
    block->instructions = nullptr;
    block->instruction_count = 0U;
    block->instruction_capacity = 0U;
    block->terminator = nullptr;
    block->successors = nullptr;
    block->successor_count = 0U;
    block->successor_capacity = 0U;
    function->basic_blocks[function->basic_block_count] = block;
    ++function->basic_block_count;
    ++function->next_block_id;
    if (!function->has_entry_block) {
        function->entry_block_id = block->id;
        function->has_entry_block = true;
    }
    *result = block;
    return true;
}

MachineBasicBlock* machine_function_get_block(
    MachineFunction* function,
    std::uint32_t id
) {
    if (function == nullptr) {
        return nullptr;
    }
    for (std::size_t i = 0; i < function->basic_block_count; ++i) {
        if (function->basic_blocks[i]->id == id) {
            return function->basic_blocks[i];
        }
    }
    return nullptr;
}

static bool opcode_is_terminator(MachineOpcode opcode) {
    return opcode == MachineOpcode::B || opcode == MachineOpcode::BCond
        || opcode == MachineOpcode::CBZ || opcode == MachineOpcode::CBNZ
        || opcode == MachineOpcode::TBZ || opcode == MachineOpcode::TBNZ
        || opcode == MachineOpcode::RETURN || opcode == MachineOpcode::RET
        || opcode == MachineOpcode::BR;
}

static bool instruction_defines_operand_zero(MachineOpcode opcode) {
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

static bool operand_is_register(const MachineOperand& operand) {
    return operand.kind == MachineOperandKind::VirtualRegister
        || operand.kind == MachineOperandKind::PhysicalRegister;
}

static bool physical_register_is_gpr(MachinePhysicalRegister reg) {
    const std::uint8_t value = static_cast<std::uint8_t>(reg);
    return value <= static_cast<std::uint8_t>(MachinePhysicalRegister::X30)
        || (value >= static_cast<std::uint8_t>(MachinePhysicalRegister::W0)
            && value <= static_cast<std::uint8_t>(MachinePhysicalRegister::W30));
}

static bool physical_register_is_stack_pointer(MachinePhysicalRegister reg) {
    return reg == MachinePhysicalRegister::SP
        || reg == MachinePhysicalRegister::WSP;
}

static bool physical_register_is_zero(MachinePhysicalRegister reg) {
    return reg == MachinePhysicalRegister::XZR
        || reg == MachinePhysicalRegister::WZR;
}

static bool operand_is_data_destination(const MachineOperand& operand) {
    if (operand.kind == MachineOperandKind::VirtualRegister) {
        return true;
    }
    return operand.kind == MachineOperandKind::PhysicalRegister
        && physical_register_is_gpr(operand.data.reg.physical_register);
}

static bool operand_is_stack_pointer(const MachineOperand& operand) {
    return operand.kind == MachineOperandKind::PhysicalRegister
        && physical_register_is_stack_pointer(operand.data.reg.physical_register);
}

static bool instruction_has_valid_shape(const MachineInstruction* instruction) {
    if (instruction == nullptr || instruction->operand_count > 4U
        || static_cast<std::uint8_t>(instruction->opcode)
            > static_cast<std::uint8_t>(MachineOpcode::LEA)) {
        return false;
    }
    const MachineOperand* ops = instruction->operands;
    const std::uint8_t n = instruction->operand_count;
    switch (instruction->opcode) {
        case MachineOpcode::ARG:
            return n == 2U && operand_is_register(ops[0])
                && ops[1].kind == MachineOperandKind::Immediate;
        case MachineOpcode::RETURN:
            return n <= 1U && (n == 0U || operand_is_register(ops[0]));
        case MachineOpcode::MOV:
        case MachineOpcode::MOVZ:
        case MachineOpcode::MOVN:
            return n == 2U && operand_is_data_destination(ops[0])
                && (operand_is_register(ops[1])
                    || ops[1].kind == MachineOperandKind::Immediate);
        case MachineOpcode::MOVK:
            return (n == 2U || n == 3U)
                && operand_is_data_destination(ops[0])
                && ops[1].kind == MachineOperandKind::Immediate
                && (n == 2U || ops[2].kind == MachineOperandKind::Immediate);
        case MachineOpcode::ADD:
        case MachineOpcode::SUB:
            return n == 3U && operand_is_register(ops[0])
                && operand_is_register(ops[1])
                && (operand_is_register(ops[2])
                    || ops[2].kind == MachineOperandKind::Immediate);
        case MachineOpcode::ADDS:
        case MachineOpcode::SUBS:
        case MachineOpcode::MUL:
        case MachineOpcode::SDIV:
        case MachineOpcode::UDIV:
        case MachineOpcode::AND:
        case MachineOpcode::ORR:
        case MachineOpcode::EOR:
        case MachineOpcode::LSL:
        case MachineOpcode::LSR:
        case MachineOpcode::ASR:
        case MachineOpcode::CSEL:
            return n == 3U && operand_is_data_destination(ops[0])
                && operand_is_register(ops[1]) && operand_is_register(ops[2]);
        case MachineOpcode::MADD:
        case MachineOpcode::MSUB:
            return n == 4U && operand_is_data_destination(ops[0])
                && operand_is_register(ops[1]) && operand_is_register(ops[2])
                && operand_is_register(ops[3]);
        case MachineOpcode::NEG:
        case MachineOpcode::MVN:
            return n == 2U && operand_is_data_destination(ops[0])
                && operand_is_register(ops[1]);
        case MachineOpcode::LDRB:
        case MachineOpcode::LDRH:
        case MachineOpcode::LDR:
        case MachineOpcode::LDRSB:
        case MachineOpcode::LDRSH:
        case MachineOpcode::LDRSW:
            return n == 2U && operand_is_data_destination(ops[0])
                && ops[1].kind == MachineOperandKind::Memory;
        case MachineOpcode::STRB:
        case MachineOpcode::STRH:
        case MachineOpcode::STR:
            return n == 2U && operand_is_register(ops[0])
                && ops[1].kind == MachineOperandKind::Memory;
        case MachineOpcode::CMP:
        case MachineOpcode::CMN:
        case MachineOpcode::TST:
            return n == 2U && operand_is_register(ops[0])
                && operand_is_register(ops[1]);
        case MachineOpcode::CSET:
            return n == 1U && operand_is_data_destination(ops[0]);
        case MachineOpcode::B:
        case MachineOpcode::BCond:
            return n == 1U && ops[0].kind == MachineOperandKind::BasicBlock;
        case MachineOpcode::CBZ:
        case MachineOpcode::CBNZ:
            return n == 2U && operand_is_register(ops[0])
                && ops[1].kind == MachineOperandKind::BasicBlock;
        case MachineOpcode::TBZ:
        case MachineOpcode::TBNZ:
            return n == 3U && operand_is_register(ops[0])
                && ops[1].kind == MachineOperandKind::Immediate
                && ops[2].kind == MachineOperandKind::BasicBlock;
        case MachineOpcode::BL:
            return n == 1U && ops[0].kind == MachineOperandKind::Symbol;
        case MachineOpcode::BLR:
            return n == 1U && operand_is_register(ops[0]);
        case MachineOpcode::RET:
            return n == 0U;
        case MachineOpcode::BR:
            return n == 1U && operand_is_register(ops[0]);
        case MachineOpcode::LEA:
            return n == 3U && operand_is_data_destination(ops[0])
                && (ops[1].kind == MachineOperandKind::FrameIndex
                    || ops[1].kind == MachineOperandKind::Symbol
                    || operand_is_register(ops[1]))
                && ops[2].kind == MachineOperandKind::Immediate;
    }
    return false;
}

bool machine_block_append_instruction(
    MachineModule* module,
    MachineBasicBlock* block,
    const MachineInstruction* instruction
) {
    if (module == nullptr || module->arena == nullptr || block == nullptr
        || instruction == nullptr || opcode_is_terminator(instruction->opcode)
        || block->terminator != nullptr
        || !instruction_has_valid_shape(instruction)) {
        return false;
    }
    if (!grow_array(module->arena, &block->instructions,
            block->instruction_count, &block->instruction_capacity)) {
        return false;
    }
    block->instructions[block->instruction_count] = *instruction;
    ++block->instruction_count;
    return true;
}

bool machine_block_set_terminator(
    MachineModule* module,
    MachineBasicBlock* block,
    const MachineInstruction* instruction
) {
    if (module == nullptr || module->arena == nullptr || block == nullptr
        || instruction == nullptr || !opcode_is_terminator(instruction->opcode)
        || block->terminator != nullptr || !instruction_has_valid_shape(instruction)) {
        return false;
    }
    void* memory = nullptr;
    if (!arena_allocate(module->arena, sizeof(MachineInstruction),
            alignof(MachineInstruction), &memory)) {
        return false;
    }
    *static_cast<MachineInstruction*>(memory) = *instruction;
    block->terminator = static_cast<MachineInstruction*>(memory);
    return true;
}

bool machine_block_add_successor(
    MachineModule* module,
    MachineBasicBlock* block,
    std::uint32_t successor_id
) {
    if (module == nullptr || module->arena == nullptr || block == nullptr) {
        return false;
    }
    for (std::size_t i = 0; i < block->successor_count; ++i) {
        if (block->successors[i] == successor_id) {
            return true;
        }
    }
    if (!grow_array(module->arena, &block->successors,
            block->successor_count, &block->successor_capacity)) {
        return false;
    }
    block->successors[block->successor_count] = successor_id;
    ++block->successor_count;
    return true;
}

bool machine_function_add_stack_object(
    MachineModule* module,
    MachineFunction* function,
    std::uint64_t size,
    std::uint32_t alignment,
    MachineStackObjectKind kind,
    MachineFrameIndex* result
) {
    if (module == nullptr || module->arena == nullptr || function == nullptr
        || result == nullptr || size == 0U || alignment == 0U
        || (alignment & (alignment - 1U)) != 0U
        || static_cast<std::uint8_t>(kind)
            > static_cast<std::uint8_t>(MachineStackObjectKind::Spill)
        || function->next_frame_index == (std::numeric_limits<std::uint32_t>::max)()) {
        return false;
    }
    if (!grow_array(module->arena, &function->stack_objects,
            function->stack_object_count, &function->stack_object_capacity)) {
        return false;
    }
    MachineStackObject object{};
    object.frame_index.id = function->next_frame_index;
    object.size = size;
    object.alignment = alignment;
    object.kind = kind;
    function->stack_objects[function->stack_object_count] = object;
    ++function->stack_object_count;
    ++function->next_frame_index;
    *result = object.frame_index;
    return true;
}

bool machine_call_info_init(
    MachineModule* module,
    MachineType return_type,
    const MachineType* parameter_types,
    std::size_t parameter_count,
    bool is_indirect,
    MachineCallInfo** result
) {
    if (module == nullptr || module->arena == nullptr || result == nullptr
        || !valid_machine_type(return_type)
        || (parameter_count != 0U && parameter_types == nullptr)
        || parameter_count > static_cast<std::size_t>(
            (std::numeric_limits<std::uint32_t>::max)())) {
        return false;
    }
    for (std::size_t i = 0; i < parameter_count; ++i) {
        if (!valid_machine_type(parameter_types[i])
            || parameter_types[i] == MachineType::Void) {
            return false;
        }
    }
    void* memory = nullptr;
    if (!arena_allocate(module->arena, sizeof(MachineCallInfo),
            alignof(MachineCallInfo), &memory)) {
        return false;
    }
    MachineCallInfo* call = static_cast<MachineCallInfo*>(memory);
    call->arguments = nullptr;
    call->argument_count = parameter_count;
    call->parameter_types = nullptr;
    call->parameter_count = parameter_count;
    call->return_type = return_type;
    call->result_register = MachinePhysicalRegister::X0;
    call->result_virtual_register_id = 0U;
    call->result_destination_register = MachinePhysicalRegister::X0;
    call->result_destination_assigned = false;
    call->has_result = false;
    call->is_indirect = is_indirect;
    call->caller_saved_gpr_mask = 0x000000004007FFFFULL;
    if (parameter_count != 0U) {
        void* argument_memory = nullptr;
        void* type_memory = nullptr;
        if (!arena_allocate_array(module->arena, parameter_count,
                sizeof(MachineCallArgument), alignof(MachineCallArgument),
                &argument_memory)
            || !arena_allocate_array(module->arena, parameter_count,
                sizeof(MachineType), alignof(MachineType), &type_memory)) {
            return false;
        }
        call->arguments = static_cast<MachineCallArgument*>(argument_memory);
        call->parameter_types = static_cast<MachineType*>(type_memory);
        for (std::size_t i = 0; i < parameter_count; ++i) {
            call->arguments[i] = MachineCallArgument{};
            call->arguments[i].argument_index = static_cast<std::uint32_t>(i);
            call->arguments[i].passed_in_register = i < 8U;
            call->arguments[i].stack_argument_index =
                i < 8U ? 0U : static_cast<std::uint32_t>(i - 8U);
            call->arguments[i].assigned_source_register = MachinePhysicalRegister::X0;
            call->arguments[i].source_register_assigned = false;
            call->arguments[i].required_register =
                i < 8U
                    ? static_cast<MachinePhysicalRegister>(
                        static_cast<std::uint8_t>(MachinePhysicalRegister::X0)
                        + static_cast<std::uint8_t>(i))
                    : MachinePhysicalRegister::X0;
            call->parameter_types[i] = parameter_types[i];
        }
    }
    *result = call;
    return true;
}

bool machine_call_info_set_argument(
    MachineCallInfo* call,
    std::size_t argument_index,
    std::uint32_t virtual_register_id
) {
    if (call == nullptr || argument_index >= call->argument_count
        || argument_index > static_cast<std::size_t>(
            (std::numeric_limits<std::uint32_t>::max)())) {
        return false;
    }
    call->arguments[argument_index].virtual_register_id = virtual_register_id;
    call->arguments[argument_index].source_register_assigned = false;
    call->arguments[argument_index].argument_index =
        static_cast<std::uint32_t>(argument_index);
    call->arguments[argument_index].passed_in_register = argument_index < 8U;
    call->arguments[argument_index].stack_argument_index =
        argument_index < 8U ? 0U : static_cast<std::uint32_t>(argument_index - 8U);
    call->arguments[argument_index].required_register =
        argument_index < 8U
            ? static_cast<MachinePhysicalRegister>(
                static_cast<std::uint8_t>(MachinePhysicalRegister::X0)
                + static_cast<std::uint8_t>(argument_index))
            : MachinePhysicalRegister::X0;
    return true;
}

bool machine_call_info_set_result(
    MachineCallInfo* call,
    std::uint32_t virtual_register_id
) {
    if (call == nullptr || call->return_type == MachineType::Void) {
        return false;
    }
    call->result_virtual_register_id = virtual_register_id;
    call->result_destination_assigned = false;
    call->has_result = true;
    return true;
}

MachineRegisterOperand machine_register_vreg(std::uint32_t id) {
    MachineRegisterOperand result{};
    result.virtual_register_id = id;
    result.physical_register = MachinePhysicalRegister::X0;
    result.is_virtual = true;
    return result;
}

MachineRegisterOperand machine_register_preg(MachinePhysicalRegister reg) {
    MachineRegisterOperand result{};
    result.virtual_register_id = 0U;
    result.physical_register = reg;
    result.is_virtual = false;
    return result;
}

MachineOperand machine_operand_vreg(std::uint32_t id) {
    MachineOperand result{};
    result.kind = MachineOperandKind::VirtualRegister;
    result.data.reg = machine_register_vreg(id);
    return result;
}

MachineOperand machine_operand_preg(MachinePhysicalRegister reg) {
    MachineOperand result{};
    result.kind = MachineOperandKind::PhysicalRegister;
    result.data.reg = machine_register_preg(reg);
    return result;
}

MachineOperand machine_operand_immediate(std::int64_t value) {
    MachineOperand result{};
    result.kind = MachineOperandKind::Immediate;
    result.data.immediate = value;
    return result;
}

MachineOperand machine_operand_block(std::uint32_t block_id) {
    MachineOperand result{};
    result.kind = MachineOperandKind::BasicBlock;
    result.data.block_id = block_id;
    return result;
}

MachineOperand machine_operand_symbol(std::string_view symbol) {
    MachineOperand result{};
    result.kind = MachineOperandKind::Symbol;
    result.data.symbol = symbol;
    return result;
}

MachineOperand machine_operand_frame_index(std::uint32_t id) {
    MachineOperand result{};
    result.kind = MachineOperandKind::FrameIndex;
    result.data.frame_index.id = id;
    return result;
}

MachineOperand machine_operand_memory(
    MachineRegisterOperand base,
    MachineMemoryOffsetKind offset_kind,
    std::int64_t immediate_offset,
    MachineRegisterOperand register_offset,
    MachineAddressingMode addressing_mode
) {
    MachineOperand result{};
    result.kind = MachineOperandKind::Memory;
    result.data.memory.base_kind = MachineMemoryBaseKind::Register;
    result.data.memory.base = base;
    result.data.memory.frame_index.id = 0U;
    result.data.memory.offset_kind = offset_kind;
    result.data.memory.immediate_offset = immediate_offset;
    result.data.memory.register_offset = register_offset;
    result.data.memory.addressing_mode = addressing_mode;
    return result;
}

MachineOperand machine_operand_memory_frame_index(
    std::uint32_t frame_index,
    MachineMemoryOffsetKind offset_kind,
    std::int64_t immediate_offset,
    MachineRegisterOperand register_offset,
    MachineAddressingMode addressing_mode
) {
    MachineOperand result{};
    result.kind = MachineOperandKind::Memory;
    result.data.memory.base_kind = MachineMemoryBaseKind::FrameIndex;
    result.data.memory.base = MachineRegisterOperand{};
    result.data.memory.frame_index.id = frame_index;
    result.data.memory.offset_kind = offset_kind;
    result.data.memory.immediate_offset = immediate_offset;
    result.data.memory.register_offset = register_offset;
    result.data.memory.addressing_mode = addressing_mode;
    return result;
}

MachineInstruction machine_instruction(
    MachineOpcode opcode,
    const MachineOperand* operands,
    std::uint8_t operand_count
) {
    MachineInstruction result{};
    result.opcode = opcode;
    result.operand_count = operand_count <= 4U ? operand_count : 0U;
    result.condition = MachineCondition::EQ;
    result.defines_condition_flags =
        opcode == MachineOpcode::CMP || opcode == MachineOpcode::CMN
        || opcode == MachineOpcode::TST || opcode == MachineOpcode::ADDS
        || opcode == MachineOpcode::SUBS;
    result.uses_condition_flags =
        opcode == MachineOpcode::BCond || opcode == MachineOpcode::CSET
        || opcode == MachineOpcode::CSEL;
    result.call_info = nullptr;
    if (operands != nullptr) {
        for (std::uint8_t i = 0U; i < result.operand_count; ++i) {
            result.operands[i] = operands[i];
        }
    }
    return result;
}

MachineInstruction machine_terminator(
    MachineOpcode opcode,
    const MachineOperand* operands,
    std::uint8_t operand_count
) {
    return machine_instruction(opcode, operands, operand_count);
}

static bool register_operand_valid(
    const MachineOperand& operand,
    const MachineFunction* function
) {
    if (operand.kind == MachineOperandKind::VirtualRegister) {
        return operand.data.reg.is_virtual
            && machine_function_get_virtual_register(
                const_cast<MachineFunction*>(function),
                operand.data.reg.virtual_register_id) != nullptr;
    }
    if (operand.kind == MachineOperandKind::PhysicalRegister) {
        return !operand.data.reg.is_virtual
            && machine_physical_register_valid(operand.data.reg.physical_register);
    }
    return false;
}

static bool memory_operand_valid(
    const MachineMemoryOperand& memory,
    const MachineFunction* function
) {
    if (static_cast<std::uint8_t>(memory.base_kind)
            > static_cast<std::uint8_t>(MachineMemoryBaseKind::FrameIndex)
        || static_cast<std::uint8_t>(memory.offset_kind)
            > static_cast<std::uint8_t>(MachineMemoryOffsetKind::Register)
        || static_cast<std::uint8_t>(memory.addressing_mode)
            > static_cast<std::uint8_t>(MachineAddressingMode::PostIndexed)) {
        return false;
    }
    if (memory.base_kind == MachineMemoryBaseKind::Register) {
        MachineOperand base{};
        base.kind = memory.base.is_virtual
            ? MachineOperandKind::VirtualRegister : MachineOperandKind::PhysicalRegister;
        base.data.reg = memory.base;
        if (!register_operand_valid(base, function)) {
            return false;
        }
    } else {
        bool found_frame = false;
        for (std::size_t i = 0; i < function->stack_object_count; ++i) {
            if (function->stack_objects[i].frame_index.id == memory.frame_index.id) {
                found_frame = true;
                break;
            }
        }
        if (!found_frame) {
            return false;
        }
    }
    if (memory.offset_kind == MachineMemoryOffsetKind::Register) {
        MachineOperand offset{};
        offset.kind = memory.register_offset.is_virtual
            ? MachineOperandKind::VirtualRegister : MachineOperandKind::PhysicalRegister;
        offset.data.reg = memory.register_offset;
        if (!register_operand_valid(offset, function)
            || (!memory.register_offset.is_virtual
                && physical_register_is_stack_pointer(
                    memory.register_offset.physical_register))) {
            return false;
        }
    }
    if (memory.offset_kind == MachineMemoryOffsetKind::None
        && (memory.addressing_mode != MachineAddressingMode::Offset
            || memory.immediate_offset != 0)) {
        return false;
    }
    if (memory.addressing_mode != MachineAddressingMode::Offset
        && memory.offset_kind != MachineMemoryOffsetKind::Immediate) {
        return false;
    }
    if (memory.base_kind == MachineMemoryBaseKind::FrameIndex
        && memory.offset_kind == MachineMemoryOffsetKind::Register) {
        return false;
    }
    return true;
}

static const MachineFunction* find_function_by_name(
    const MachineModule* module,
    std::string_view name
) {
    for (std::size_t i = 0; i < module->function_count; ++i) {
        if (module->functions[i]->name == name) {
            return module->functions[i];
        }
    }
    return nullptr;
}

static bool verify_operand_references(
    const MachineOperand& operand,
    const MachineFunction* function
) {
    if (operand.kind == MachineOperandKind::VirtualRegister
        || operand.kind == MachineOperandKind::PhysicalRegister) {
        return register_operand_valid(operand, function);
    }
    if (operand.kind == MachineOperandKind::Memory) {
        return memory_operand_valid(operand.data.memory, function);
    }
    if (operand.kind == MachineOperandKind::FrameIndex) {
        for (std::size_t i = 0; i < function->stack_object_count; ++i) {
            if (function->stack_objects[i].frame_index.id
                == operand.data.frame_index.id) {
                return true;
            }
        }
        return false;
    }
    if (operand.kind == MachineOperandKind::BasicBlock) {
        return machine_function_get_block(
            const_cast<MachineFunction*>(function), operand.data.block_id) != nullptr;
    }
    if (operand.kind == MachineOperandKind::Symbol) {
        return !operand.data.symbol.empty();
    }
    return operand.kind == MachineOperandKind::Immediate;
}

static std::uint32_t instruction_definition_id(
    const MachineInstruction* instruction,
    bool* has_definition
) {
    *has_definition = false;
    if (instruction_defines_operand_zero(instruction->opcode)
        && instruction->operand_count > 0U
        && instruction->operands[0].kind == MachineOperandKind::VirtualRegister) {
        *has_definition = true;
        return instruction->operands[0].data.reg.virtual_register_id;
    }
    if ((instruction->opcode == MachineOpcode::BL
            || instruction->opcode == MachineOpcode::BLR)
        && instruction->call_info != nullptr && instruction->call_info->has_result) {
        *has_definition = true;
        return instruction->call_info->result_virtual_register_id;
    }
    return 0U;
}

static bool instruction_uses_vreg(
    const MachineInstruction* instruction,
    std::uint32_t id
) {
    const bool has_definition = instruction_defines_operand_zero(instruction->opcode);
    for (std::uint8_t i = 0U; i < instruction->operand_count; ++i) {
        const MachineOperand& operand = instruction->operands[i];
        const bool movk_read_modify_write = instruction->opcode == MachineOpcode::MOVK
            && i == 0U;
        if (operand.kind == MachineOperandKind::VirtualRegister
            && (!(has_definition && i == 0U) || movk_read_modify_write)
            && operand.data.reg.virtual_register_id == id) {
            return true;
        }
        if (operand.kind == MachineOperandKind::Memory) {
            const MachineMemoryOperand& memory = operand.data.memory;
            if (memory.base.is_virtual && memory.base.virtual_register_id == id) {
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
        for (std::size_t i = 0; i < instruction->call_info->argument_count; ++i) {
            if (instruction->call_info->arguments[i].virtual_register_id == id) {
                return true;
            }
        }
    }
    return false;
}

static bool operand_machine_type(
    const MachineOperand& operand,
    const MachineFunction* function,
    MachineType* result
) {
    if (operand.kind == MachineOperandKind::VirtualRegister) {
        MachineVirtualRegister* reg = machine_function_get_virtual_register(
            const_cast<MachineFunction*>(function),
            operand.data.reg.virtual_register_id);
        if (reg == nullptr) {
            return false;
        }
        *result = reg->type;
        return true;
    }
    if (operand.kind == MachineOperandKind::PhysicalRegister) {
        const MachinePhysicalRegister reg = operand.data.reg.physical_register;
        if (!machine_physical_register_valid(reg)) {
            return false;
        }
        *result = machine_physical_register_is_64_bit(reg)
            ? MachineType::I64 : MachineType::I32;
        return true;
    }
    return false;
}

static bool operand_types_compatible(
    const MachineOperand& left,
    const MachineOperand& right,
    const MachineFunction* function
) {
    MachineType left_type = MachineType::Void;
    MachineType right_type = MachineType::Void;
    if (!operand_machine_type(left, function, &left_type)
        || !operand_machine_type(right, function, &right_type)) {
        return false;
    }
    if (left.kind == MachineOperandKind::VirtualRegister
        && right.kind == MachineOperandKind::VirtualRegister) {
        return left_type == right_type;
    }
    return machine_type_width(left_type) == machine_type_width(right_type);
}

static bool same_register_types(
    const MachineInstruction* instruction,
    const MachineFunction* function,
    std::uint8_t first,
    std::uint8_t last
) {
    if (first >= last) {
        return false;
    }
    for (std::uint8_t i = static_cast<std::uint8_t>(first + 1U); i < last; ++i) {
        if (!operand_types_compatible(
                instruction->operands[first], instruction->operands[i], function)) {
            return false;
        }
    }
    return true;
}

static bool verify_instruction_types(
    const MachineInstruction* instruction,
    const MachineFunction* function
) {
    switch (instruction->opcode) {
        case MachineOpcode::MOV: {
            MachineType destination = MachineType::Void;
            if (!operand_machine_type(instruction->operands[0], function, &destination)) {
                return false;
            }
            if (operand_is_register(instruction->operands[1])) {
                MachineType source = MachineType::Void;
                return operand_machine_type(instruction->operands[1], function, &source)
                    && ((instruction->operands[0].kind
                            == MachineOperandKind::VirtualRegister
                        && instruction->operands[1].kind
                            == MachineOperandKind::VirtualRegister)
                        ? source == destination
                        : machine_type_width(source) == machine_type_width(destination));
            }
            return machine_type_is_integer(destination)
                || destination == MachineType::Bool;
        }
        case MachineOpcode::MOVZ:
        case MachineOpcode::MOVK:
        case MachineOpcode::MOVN: {
            MachineType destination_type = MachineType::Void;
            return operand_machine_type(instruction->operands[0], function,
                    &destination_type)
                && (machine_type_is_integer(destination_type)
                    || destination_type == MachineType::Bool);
        }
        case MachineOpcode::ADD:
        case MachineOpcode::SUB: {
            const MachineOperand& destination = instruction->operands[0];
            const MachineOperand& left = instruction->operands[1];
            const MachineOperand& right = instruction->operands[2];
            if (right.kind == MachineOperandKind::Immediate) {
                MachineType destination_type = MachineType::Void;
                MachineType left_type = MachineType::Void;
                const std::int64_t immediate = right.data.immediate;
                if (!operand_machine_type(destination, function, &destination_type)
                    || !operand_machine_type(left, function, &left_type)
                    || machine_type_width(destination_type)
                        != machine_type_width(left_type)
                    || !machine_type_is_integer(destination_type)
                    || immediate < 0 || immediate > 4095) {
                    return false;
                }
                if ((destination.kind == MachineOperandKind::PhysicalRegister
                        && physical_register_is_zero(
                            destination.data.reg.physical_register))
                    || (left.kind == MachineOperandKind::PhysicalRegister
                        && physical_register_is_zero(
                            left.data.reg.physical_register))) {
                    return false;
                }
                const bool has_sp = operand_is_stack_pointer(destination)
                    || operand_is_stack_pointer(left);
                return !has_sp
                    || (destination.kind == MachineOperandKind::PhysicalRegister
                        && left.kind == MachineOperandKind::PhysicalRegister);
            }
            if (!same_register_types(instruction, function, 0U, 3U)) {
                return false;
            }
            MachineType type = MachineType::Void;
            return operand_machine_type(destination, function, &type)
                && machine_type_is_integer(type)
                && !operand_is_stack_pointer(destination)
                && !operand_is_stack_pointer(left)
                && !operand_is_stack_pointer(right);
        }
        case MachineOpcode::ADDS:
        case MachineOpcode::SUBS:
        case MachineOpcode::MUL:
        case MachineOpcode::SDIV:
        case MachineOpcode::UDIV:
        case MachineOpcode::AND:
        case MachineOpcode::ORR:
        case MachineOpcode::EOR:
        case MachineOpcode::LSL:
        case MachineOpcode::LSR:
        case MachineOpcode::ASR:
        case MachineOpcode::MADD:
        case MachineOpcode::MSUB:
        case MachineOpcode::NEG:
        case MachineOpcode::MVN: {
            if (!same_register_types(instruction, function, 0U,
                    instruction->operand_count)) {
                return false;
            }
            MachineType type = MachineType::Void;
            if (!operand_machine_type(instruction->operands[0], function, &type)
                || !machine_type_is_integer(type)) {
                return false;
            }
            for (std::uint8_t i = 0U; i < instruction->operand_count; ++i) {
                if (operand_is_stack_pointer(instruction->operands[i])) {
                    return false;
                }
            }
            return true;
        }
        case MachineOpcode::CMP:
        case MachineOpcode::CMN:
        case MachineOpcode::TST: {
            if (!same_register_types(instruction, function, 0U,
                    instruction->operand_count)) {
                return false;
            }
            MachineType type = MachineType::Void;
            if (!operand_machine_type(instruction->operands[0], function, &type)
                || !machine_type_is_integer(type)) {
                return false;
            }
            for (std::uint8_t i = 0U; i < instruction->operand_count; ++i) {
                if (operand_is_stack_pointer(instruction->operands[i])) {
                    return false;
                }
            }
            return true;
        }
        case MachineOpcode::BLR:
        case MachineOpcode::BR: {
            const MachineOperand& target = instruction->operands[0];
            if (target.kind == MachineOperandKind::VirtualRegister) {
                MachineVirtualRegister* target_register =
                    machine_function_get_virtual_register(
                        const_cast<MachineFunction*>(function),
                        target.data.reg.virtual_register_id);
                return target_register != nullptr
                    && target_register->type == MachineType::Ptr;
            }
            return target.kind == MachineOperandKind::PhysicalRegister
                && machine_physical_register_is_64_bit(
                    target.data.reg.physical_register)
                && !physical_register_is_stack_pointer(
                    target.data.reg.physical_register)
                && target.data.reg.physical_register != MachinePhysicalRegister::XZR;
        }
        case MachineOpcode::CSET: {
            if (instruction->operands[0].kind == MachineOperandKind::VirtualRegister) {
                MachineVirtualRegister* destination = machine_function_get_virtual_register(
                    const_cast<MachineFunction*>(function),
                    instruction->operands[0].data.reg.virtual_register_id);
                return destination != nullptr && destination->type == MachineType::Bool;
            }
            return instruction->operands[0].kind == MachineOperandKind::PhysicalRegister
                && !machine_physical_register_is_64_bit(
                    instruction->operands[0].data.reg.physical_register);
        }
        case MachineOpcode::CSEL:
            if (!same_register_types(instruction, function, 0U, 3U)) {
                return false;
            }
            for (std::uint8_t i = 0U; i < instruction->operand_count; ++i) {
                if (operand_is_stack_pointer(instruction->operands[i])) {
                    return false;
                }
            }
            return true;
        case MachineOpcode::LEA: {
            MachineType destination_type = MachineType::Void;
            if (!operand_machine_type(instruction->operands[0], function,
                    &destination_type)
                || (instruction->operands[0].kind == MachineOperandKind::VirtualRegister
                    ? destination_type != MachineType::Ptr
                    : !machine_physical_register_is_64_bit(
                        instruction->operands[0].data.reg.physical_register))) {
                return false;
            }
            if (instruction->operands[1].kind == MachineOperandKind::VirtualRegister) {
                MachineVirtualRegister* base = machine_function_get_virtual_register(
                    const_cast<MachineFunction*>(function),
                    instruction->operands[1].data.reg.virtual_register_id);
                return base != nullptr && base->type == MachineType::Ptr;
            }
            if (instruction->operands[1].kind == MachineOperandKind::PhysicalRegister) {
                return machine_physical_register_is_64_bit(
                    instruction->operands[1].data.reg.physical_register);
            }
            return true;
        }
        case MachineOpcode::LDRB:
        case MachineOpcode::LDRH:
        case MachineOpcode::LDR:
        case MachineOpcode::LDRSB:
        case MachineOpcode::LDRSH:
        case MachineOpcode::LDRSW: {
            const MachineMemoryOperand& memory =
                instruction->operands[1].data.memory;
            if (memory.base_kind == MachineMemoryBaseKind::Register
                && memory.base.is_virtual) {
                MachineVirtualRegister* base = machine_function_get_virtual_register(
                    const_cast<MachineFunction*>(function),
                    memory.base.virtual_register_id);
                if (base == nullptr || base->type != MachineType::Ptr) {
                    return false;
                }
            } else if (memory.base_kind == MachineMemoryBaseKind::Register
                && (!machine_physical_register_is_64_bit(
                    memory.base.physical_register)
                    || memory.base.physical_register == MachinePhysicalRegister::XZR)) {
                return false;
            }
            if (memory.offset_kind == MachineMemoryOffsetKind::Register
                && memory.register_offset.is_virtual) {
                MachineVirtualRegister* offset = machine_function_get_virtual_register(
                    const_cast<MachineFunction*>(function),
                    memory.register_offset.virtual_register_id);
                if (offset == nullptr || !machine_type_is_integer(offset->type)) {
                    return false;
                }
            }
            MachineType destination_type = MachineType::Void;
            if (!operand_machine_type(instruction->operands[0], function,
                    &destination_type)
                || operand_is_stack_pointer(instruction->operands[0])) {
                return false;
            }
            if (instruction->opcode == MachineOpcode::LDRB
                || instruction->opcode == MachineOpcode::LDRH
                || instruction->opcode == MachineOpcode::LDRSB
                || instruction->opcode == MachineOpcode::LDRSH) {
                return instruction->operands[0].kind == MachineOperandKind::VirtualRegister
                    || (instruction->operands[0].kind
                            == MachineOperandKind::PhysicalRegister
                        && !machine_physical_register_is_64_bit(
                            instruction->operands[0].data.reg.physical_register));
            }
            if (instruction->opcode == MachineOpcode::LDRSW) {
                return machine_type_width(destination_type) == 64U;
            }
            return destination_type == MachineType::I32
                || destination_type == MachineType::U32
                || destination_type == MachineType::I64
                || destination_type == MachineType::U64
                || destination_type == MachineType::Ptr
                || destination_type == MachineType::Bool;
        }
        case MachineOpcode::STRB:
        case MachineOpcode::STRH:
        case MachineOpcode::STR: {
            const MachineMemoryOperand& memory =
                instruction->operands[1].data.memory;
            if (memory.base_kind == MachineMemoryBaseKind::Register
                && memory.base.is_virtual) {
                MachineVirtualRegister* base = machine_function_get_virtual_register(
                    const_cast<MachineFunction*>(function),
                    memory.base.virtual_register_id);
                if (base == nullptr || base->type != MachineType::Ptr) {
                    return false;
                }
            } else if (memory.base_kind == MachineMemoryBaseKind::Register
                && (!machine_physical_register_is_64_bit(
                    memory.base.physical_register)
                    || memory.base.physical_register == MachinePhysicalRegister::XZR)) {
                return false;
            }
            if (memory.offset_kind == MachineMemoryOffsetKind::Register
                && memory.register_offset.is_virtual) {
                MachineVirtualRegister* offset = machine_function_get_virtual_register(
                    const_cast<MachineFunction*>(function),
                    memory.register_offset.virtual_register_id);
                if (offset == nullptr || !machine_type_is_integer(offset->type)) {
                    return false;
                }
            }
            MachineType source = MachineType::Void;
            if (!operand_machine_type(instruction->operands[0], function, &source)
                || operand_is_stack_pointer(instruction->operands[0])) {
                return false;
            }
            if (instruction->operands[0].kind == MachineOperandKind::PhysicalRegister) {
                const bool is_64_bit = machine_physical_register_is_64_bit(
                    instruction->operands[0].data.reg.physical_register);
                if (instruction->opcode == MachineOpcode::STRB
                    || instruction->opcode == MachineOpcode::STRH) {
                    return !is_64_bit;
                }
                return true;
            }
            if (instruction->opcode == MachineOpcode::STRB) {
                return machine_type_width(source) == 8U
                    || source == MachineType::Bool;
            }
            if (instruction->opcode == MachineOpcode::STRH) {
                return machine_type_width(source) == 16U;
            }
            return machine_type_width(source) == 32U
                || machine_type_width(source) == 64U;
        }
        default:
            return true;
    }
}

static bool verify_instruction(
    const MachineModule* module,
    const MachineFunction* function,
    const MachineBasicBlock* block,
    const MachineInstruction* instruction,
    std::size_t instruction_index,
    std::uint32_t function_index,
    MachineIRError* error
) {
    if (!instruction_has_valid_shape(instruction)) {
        set_machine_error(error, MachineIRErrorKind::InvalidInstruction,
            function_index, block->id, instruction_index,
            "instruction has an invalid opcode or operand shape");
        return false;
    }
    if (!verify_instruction_types(instruction, function)) {
        set_machine_error(error, MachineIRErrorKind::InvalidOperand,
            function_index, block->id, instruction_index,
            "instruction operand types or widths are incompatible");
        return false;
    }
    if ((instruction->opcode == MachineOpcode::CBZ
            || instruction->opcode == MachineOpcode::CBNZ
            || instruction->opcode == MachineOpcode::TBZ
            || instruction->opcode == MachineOpcode::TBNZ)
        && operand_is_stack_pointer(instruction->operands[0])) {
        set_machine_error(error, MachineIRErrorKind::InvalidOperand,
            function_index, block->id, instruction_index,
            "stack pointer cannot be used as a general-purpose branch-test register");
        return false;
    }
    if (instruction->opcode == MachineOpcode::TBZ
        || instruction->opcode == MachineOpcode::TBNZ) {
        MachineType tested_type = MachineType::Void;
        if (!operand_machine_type(instruction->operands[0], function, &tested_type)
            || !machine_type_is_integer(tested_type)
            || instruction->operands[1].data.immediate < 0
            || static_cast<std::uint64_t>(
                instruction->operands[1].data.immediate)
                >= static_cast<std::uint64_t>(machine_type_width(tested_type))) {
            set_machine_error(error, MachineIRErrorKind::InvalidOperand,
                function_index, block->id, instruction_index,
                "test-bit branch uses an invalid bit index or operand type");
            return false;
        }
    }
    const bool opcode_defines_flags =
        instruction->opcode == MachineOpcode::CMP
        || instruction->opcode == MachineOpcode::CMN
        || instruction->opcode == MachineOpcode::TST
        || instruction->opcode == MachineOpcode::ADDS
        || instruction->opcode == MachineOpcode::SUBS;
    const bool opcode_uses_flags =
        instruction->opcode == MachineOpcode::BCond
        || instruction->opcode == MachineOpcode::CSET
        || instruction->opcode == MachineOpcode::CSEL;
    if (instruction->defines_condition_flags != opcode_defines_flags
        || instruction->uses_condition_flags != opcode_uses_flags) {
        set_machine_error(error, MachineIRErrorKind::InvalidConditionFlags,
            function_index, block->id, instruction_index,
            "condition-flag metadata does not match the opcode");
        return false;
    }
    if (instruction->condition > MachineCondition::HS) {
        set_machine_error(error, MachineIRErrorKind::InvalidInstruction,
            function_index, block->id, instruction_index,
            "instruction has an invalid condition code");
        return false;
    }
    for (std::uint8_t i = 0U; i < instruction->operand_count; ++i) {
        const MachineOperand& operand = instruction->operands[i];
        if (operand.kind == MachineOperandKind::BasicBlock) {
            if (machine_function_get_block(
                    const_cast<MachineFunction*>(function),
                    operand.data.block_id) == nullptr) {
                set_machine_error(error, MachineIRErrorKind::InvalidBranchTarget,
                    function_index, block->id, instruction_index,
                    "branch target refers to a missing basic block");
                return false;
            }
            continue;
        }
        if (operand.kind == MachineOperandKind::Memory
            && operand.data.memory.base_kind == MachineMemoryBaseKind::FrameIndex) {
            bool found_frame = false;
            for (std::size_t frame_index = 0;
                frame_index < function->stack_object_count; ++frame_index) {
                if (function->stack_objects[frame_index].frame_index.id
                    == operand.data.memory.frame_index.id) {
                    found_frame = true;
                    break;
                }
            }
            if (!found_frame) {
                set_machine_error(error, MachineIRErrorKind::InvalidFrameIndex,
                    function_index, block->id, instruction_index,
                    "memory operand references an unknown stack object");
                return false;
            }
        }
        if (operand.kind == MachineOperandKind::FrameIndex) {
            bool found_frame = false;
            for (std::size_t frame_index = 0;
                frame_index < function->stack_object_count; ++frame_index) {
                if (function->stack_objects[frame_index].frame_index.id
                    == operand.data.frame_index.id) {
                    found_frame = true;
                    break;
                }
            }
            if (!found_frame) {
                set_machine_error(error, MachineIRErrorKind::InvalidFrameIndex,
                    function_index, block->id, instruction_index,
                    "instruction references an unknown stack object");
                return false;
            }
            continue;
        }
        if (!verify_operand_references(operand, function)) {
            set_machine_error(error, MachineIRErrorKind::InvalidOperand,
                function_index, block->id, instruction_index,
                "instruction operand references an invalid register or memory operand");
            return false;
        }
    }
    if (instruction->opcode == MachineOpcode::BL
        || instruction->opcode == MachineOpcode::BLR) {
        const MachineCallInfo* call = instruction->call_info;
        if (call == nullptr || call->argument_count != call->parameter_count
            || (call->argument_count != 0U && call->arguments == nullptr)
            || (call->parameter_count != 0U && call->parameter_types == nullptr)
            || call->is_indirect != (instruction->opcode == MachineOpcode::BLR)) {
            set_machine_error(error, MachineIRErrorKind::InvalidCall,
                function_index, block->id, instruction_index,
                "call instruction is missing consistent call metadata");
            return false;
        }
        const MachineFunction* callee = nullptr;
        if (instruction->opcode == MachineOpcode::BL) {
            callee = find_function_by_name(module, instruction->operands[0].data.symbol);
            if (callee == nullptr || callee->parameter_count != call->parameter_count
                || callee->return_type != call->return_type) {
                set_machine_error(error, MachineIRErrorKind::InvalidCall,
                    function_index, block->id, instruction_index,
                    "direct call does not match a declared function");
                return false;
            }
        }
        for (std::size_t i = 0; i < call->argument_count; ++i) {
            const MachineCallArgument& argument = call->arguments[i];
            MachineVirtualRegister* reg = machine_function_get_virtual_register(
                const_cast<MachineFunction*>(function),
                argument.virtual_register_id);
            const bool register_location_valid = i < 8U
                ? argument.passed_in_register
                    && machine_physical_register_valid(argument.required_register)
                    && machine_physical_register_alias(argument.required_register)
                        == static_cast<std::uint8_t>(i)
                : !argument.passed_in_register
                    && argument.stack_argument_index
                        == static_cast<std::uint32_t>(i - 8U);
            const bool allocated_source_valid = !function->registers_allocated
                || (argument.source_register_assigned
                    && machine_physical_register_valid(argument.assigned_source_register)
                    && machine_physical_register_is_64_bit(
                        argument.assigned_source_register)
                        == (machine_type_width(call->parameter_types[i]) > 32U));
            if (reg == nullptr || argument.argument_index != i
                || call->parameter_types[i] != reg->type
                || (callee != nullptr && callee->parameters[i].type != reg->type)
                || !register_location_valid || !allocated_source_valid) {
                set_machine_error(error, MachineIRErrorKind::InvalidCall,
                    function_index, block->id, instruction_index,
                    "call argument type, index, or required argument register is invalid");
                return false;
            }
        }
        if (call->result_register != MachinePhysicalRegister::X0) {
            set_machine_error(error, MachineIRErrorKind::InvalidCall,
                function_index, block->id, instruction_index,
                "AAPCS64 call result must be returned in X0");
            return false;
        }
        if (call->has_result) {
            MachineVirtualRegister* result = machine_function_get_virtual_register(
                const_cast<MachineFunction*>(function),
                call->result_virtual_register_id);
            const bool allocated_result_valid = !function->registers_allocated
                || (call->result_destination_assigned
                    && machine_physical_register_valid(
                        call->result_destination_register)
                    && machine_physical_register_is_64_bit(
                        call->result_destination_register)
                        == (machine_type_width(call->return_type) > 32U));
            if (result == nullptr || result->type != call->return_type
                || call->return_type == MachineType::Void
                || !allocated_result_valid) {
                set_machine_error(error, MachineIRErrorKind::InvalidCall,
                    function_index, block->id, instruction_index,
                    "call result register does not match the declared return type");
                return false;
            }
        } else if (call->return_type != MachineType::Void) {
            set_machine_error(error, MachineIRErrorKind::InvalidCall,
                function_index, block->id, instruction_index,
                "non-void call must provide a result virtual register");
            return false;
        }
    }
    if (instruction->opcode == MachineOpcode::ARG) {
        const std::int64_t index = instruction->operands[1].data.immediate;
        bool argument_matches = false;
        if (index >= 0 && static_cast<std::uint64_t>(index)
                < static_cast<std::uint64_t>(function->parameter_count)) {
            const MachineFunctionParameter& parameter =
                function->parameters[static_cast<std::size_t>(index)];
            if (instruction->operands[0].kind == MachineOperandKind::VirtualRegister) {
                MachineVirtualRegister* argument = machine_function_get_virtual_register(
                    const_cast<MachineFunction*>(function),
                    instruction->operands[0].data.reg.virtual_register_id);
                argument_matches = argument != nullptr
                    && parameter.virtual_register_id == argument->id
                    && parameter.type == argument->type;
            } else if (instruction->operands[0].kind
                    == MachineOperandKind::PhysicalRegister) {
                const MachinePhysicalRegister argument_register =
                    instruction->operands[0].data.reg.physical_register;
                argument_matches = physical_register_is_gpr(argument_register)
                    && machine_physical_register_is_64_bit(argument_register)
                        == (machine_type_width(parameter.type) > 32U);
            }
        }
        if (!argument_matches) {
            set_machine_error(error, MachineIRErrorKind::InvalidFunctionSignature,
                function_index, block->id, instruction_index,
                "ARG instruction does not match the function parameter list");
            return false;
        }
    }
    if (instruction->opcode == MachineOpcode::RETURN) {
        if (function->return_type == MachineType::Void) {
            if (instruction->operand_count != 0U) {
                set_machine_error(error, MachineIRErrorKind::InvalidReturn,
                    function_index, block->id, instruction_index,
                    "void function cannot return a value");
                return false;
            }
        } else if (instruction->operand_count != 1U
            || !operand_is_register(instruction->operands[0])) {
            set_machine_error(error, MachineIRErrorKind::InvalidReturn,
                function_index, block->id, instruction_index,
                "RETURN operand does not match the function return type");
            return false;
        } else if (instruction->operands[0].kind == MachineOperandKind::VirtualRegister
            ? (machine_function_get_virtual_register(
                    const_cast<MachineFunction*>(function),
                    instruction->operands[0].data.reg.virtual_register_id) == nullptr
                || machine_function_get_virtual_register(
                    const_cast<MachineFunction*>(function),
                    instruction->operands[0].data.reg.virtual_register_id)->type
                    != function->return_type)
            : (!physical_register_is_gpr(
                    instruction->operands[0].data.reg.physical_register)
                || machine_physical_register_is_64_bit(
                    instruction->operands[0].data.reg.physical_register)
                    != (machine_type_width(function->return_type) > 32U))) {
            set_machine_error(error, MachineIRErrorKind::InvalidReturn,
                function_index, block->id, instruction_index,
                "RETURN operand does not match the function return type");
            return false;
        }
    }
    return true;
}

static bool verify_block_successors(
    const MachineFunction* function,
    const MachineBasicBlock* block,
    std::uint32_t function_index,
    MachineIRError* error
) {
    const MachineInstruction* term = block->terminator;
    std::uint32_t explicit_target = 0U;
    std::size_t expected_successor_count = 0U;
    bool has_explicit_target = false;
    if (term->opcode == MachineOpcode::B) {
        explicit_target = term->operands[0].data.block_id;
        expected_successor_count = 1U;
        has_explicit_target = true;
    } else if (term->opcode == MachineOpcode::BCond) {
        explicit_target = term->operands[0].data.block_id;
        expected_successor_count = 2U;
        has_explicit_target = true;
    } else if (term->opcode == MachineOpcode::CBZ
        || term->opcode == MachineOpcode::CBNZ) {
        explicit_target = term->operands[1].data.block_id;
        expected_successor_count = 2U;
        has_explicit_target = true;
    } else if (term->opcode == MachineOpcode::TBZ
        || term->opcode == MachineOpcode::TBNZ) {
        explicit_target = term->operands[2].data.block_id;
        expected_successor_count = 2U;
        has_explicit_target = true;
    }
    if (block->successor_count != expected_successor_count) {
        set_machine_error(error, MachineIRErrorKind::InvalidSuccessor,
            function_index, block->id, block->instruction_count,
            "basic-block successor list does not match its terminator");
        return false;
    }
    if (has_explicit_target) {
        if (machine_function_get_block(
                const_cast<MachineFunction*>(function), explicit_target) == nullptr) {
            set_machine_error(error, MachineIRErrorKind::InvalidBranchTarget,
                function_index, block->id, block->instruction_count,
                "terminator targets a missing basic block");
            return false;
        }
        if (block->successors[0] != explicit_target) {
            set_machine_error(error, MachineIRErrorKind::InvalidSuccessor,
                function_index, block->id, block->instruction_count,
                "explicit branch target must be the first CFG successor");
            return false;
        }
    }
    for (std::size_t i = 0; i < block->successor_count; ++i) {
        if (machine_function_get_block(
                const_cast<MachineFunction*>(function), block->successors[i]) == nullptr) {
            set_machine_error(error, MachineIRErrorKind::InvalidSuccessor,
                function_index, block->id, block->instruction_count,
                "successor list contains a missing basic block");
            return false;
        }
    }
    return true;
}

static bool machine_block_path_exists(
    const MachineFunction* function,
    std::uint32_t target_block_id,
    bool exclude_block,
    std::uint32_t excluded_block_id,
    bool* path_exists
) {
    if (function == nullptr || path_exists == nullptr
        || function->basic_block_count == 0U
        || function->basic_block_count
            > (std::numeric_limits<std::size_t>::max)() / sizeof(std::size_t)) {
        return false;
    }
    const std::size_t count = function->basic_block_count;
    bool* visited = static_cast<bool*>(std::calloc(count, sizeof(bool)));
    std::size_t* queue = static_cast<std::size_t*>(
        std::malloc(count * sizeof(std::size_t)));
    if (visited == nullptr || queue == nullptr) {
        std::free(visited);
        std::free(queue);
        return false;
    }

    std::size_t entry_index = count;
    std::size_t target_index = count;
    std::size_t excluded_index = count;
    for (std::size_t i = 0; i < count; ++i) {
        const MachineBasicBlock* block = function->basic_blocks[i];
        if (block == nullptr) {
            std::free(visited);
            std::free(queue);
            return false;
        }
        if (block->id == function->entry_block_id) {
            entry_index = i;
        }
        if (block->id == target_block_id) {
            target_index = i;
        }
        if (block->id == excluded_block_id) {
            excluded_index = i;
        }
    }
    if (entry_index == count || target_index == count
        || (exclude_block && excluded_index == count)) {
        std::free(visited);
        std::free(queue);
        return false;
    }

    *path_exists = false;
    if (exclude_block && entry_index == excluded_index) {
        std::free(visited);
        std::free(queue);
        return true;
    }

    std::size_t head = 0U;
    std::size_t tail = 0U;
    queue[tail] = entry_index;
    ++tail;
    visited[entry_index] = true;
    while (head < tail) {
        const std::size_t current_index = queue[head];
        ++head;
        if (current_index == target_index) {
            *path_exists = true;
            break;
        }
        const MachineBasicBlock* current = function->basic_blocks[current_index];
        for (std::size_t successor_index = 0U;
            successor_index < current->successor_count; ++successor_index) {
            const std::uint32_t successor_id = current->successors[successor_index];
            if (exclude_block && successor_id == excluded_block_id) {
                continue;
            }
            for (std::size_t candidate_index = 0U;
                candidate_index < count; ++candidate_index) {
                if (function->basic_blocks[candidate_index]->id == successor_id
                    && !visited[candidate_index]) {
                    visited[candidate_index] = true;
                    queue[tail] = candidate_index;
                    ++tail;
                    break;
                }
            }
        }
    }
    std::free(visited);
    std::free(queue);
    return true;
}

static bool machine_block_dominates(
    const MachineFunction* function,
    std::uint32_t definition_block_id,
    std::uint32_t use_block_id,
    bool* dominates
) {
    if (dominates == nullptr) {
        return false;
    }
    bool use_is_reachable = false;
    if (!machine_block_path_exists(function, use_block_id, false, 0U,
            &use_is_reachable)) {
        return false;
    }
    if (!use_is_reachable) {
        *dominates = false;
        return true;
    }
    bool bypass_exists = false;
    if (!machine_block_path_exists(function, use_block_id, true,
            definition_block_id, &bypass_exists)) {
        return false;
    }
    *dominates = !bypass_exists;
    return true;
}

static bool verify_function(
    const MachineModule* module,
    const MachineFunction* function,
    std::uint32_t function_index,
    MachineIRError* error
) {
    if (function->name.empty() || !valid_machine_type(function->return_type)
        || function->calling_convention != MachineCallingConvention::AAPCS64
        || (function->parameter_count != 0U && function->parameters == nullptr)
        || (function->virtual_register_count != 0U
            && function->virtual_registers == nullptr)
        || (function->stack_object_count != 0U && function->stack_objects == nullptr)
        || (function->basic_block_count != 0U && function->basic_blocks == nullptr)
        || function->basic_block_count == 0U || !function->has_entry_block
        || function->parameter_count != function->signature_parameter_count
        || machine_function_get_block(
            const_cast<MachineFunction*>(function), function->entry_block_id) == nullptr) {
        set_machine_error(error, MachineIRErrorKind::InvalidFunctionSignature,
            function_index, 0U, 0U,
            "function has invalid metadata or no valid entry block");
        return false;
    }
    for (std::size_t i = 0; i < function->virtual_register_count; ++i) {
        const MachineVirtualRegister& reg = function->virtual_registers[i];
        if (!valid_machine_type(reg.type) || reg.type == MachineType::Void
            || reg.width != machine_type_width(reg.type)) {
            set_machine_error(error, MachineIRErrorKind::InvalidRegister,
                function_index, 0U, 0U,
                "virtual register has an invalid type or width");
            return false;
        }
        for (std::size_t j = i + 1U; j < function->virtual_register_count; ++j) {
            if (reg.id == function->virtual_registers[j].id) {
                set_machine_error(error, MachineIRErrorKind::DuplicateRegister,
                    function_index, 0U, 0U,
                    "virtual register identifier is duplicated");
                return false;
            }
        }
    }
    for (std::size_t i = 0; i < function->parameter_count; ++i) {
        const MachineFunctionParameter& parameter = function->parameters[i];
        MachineVirtualRegister* reg = machine_function_get_virtual_register(
            const_cast<MachineFunction*>(function), parameter.virtual_register_id);
        const bool parameter_location_valid = i < 8U
            ? parameter.passed_in_register
                && machine_physical_register_valid(parameter.required_register)
                && machine_physical_register_alias(parameter.required_register)
                    == static_cast<std::uint8_t>(i)
            : !parameter.passed_in_register
                && parameter.stack_argument_index
                    == static_cast<std::uint32_t>(i - 8U);
        if (parameter.index != i || parameter.type == MachineType::Void
            || parameter.type != function->signature_parameter_types[i]
            || !parameter_location_valid
            || reg == nullptr || reg->type != parameter.type) {
            set_machine_error(error, MachineIRErrorKind::InvalidFunctionSignature,
                function_index, 0U, 0U,
                "function parameter metadata is inconsistent");
            return false;
        }
    }
    for (std::size_t i = 0; i < function->stack_object_count; ++i) {
        const MachineStackObject& object = function->stack_objects[i];
        if (object.size == 0U || object.alignment == 0U
            || (object.alignment & (object.alignment - 1U)) != 0U) {
            set_machine_error(error, MachineIRErrorKind::InvalidFrameIndex,
                function_index, 0U, 0U,
                "stack object has invalid size or alignment");
            return false;
        }
    }
    for (std::size_t i = 0; i < function->basic_block_count; ++i) {
        const MachineBasicBlock* block_pointer = function->basic_blocks[i];
        if (block_pointer == nullptr) {
            set_machine_error(error, MachineIRErrorKind::InvalidBlock,
                function_index, 0U, 0U, "function contains a null basic block");
            return false;
        }
        const MachineBasicBlock& block = *block_pointer;
        if (block.terminator == nullptr) {
            set_machine_error(error, MachineIRErrorKind::MissingTerminator,
                function_index, block.id, block.instruction_count,
                "basic block has no terminator");
            return false;
        }
        bool flags_available = false;
        for (std::size_t j = 0; j < block.instruction_count; ++j) {
            const MachineInstruction* instruction = &block.instructions[j];
            if (!verify_instruction(module, function, &block, instruction,
                    j, function_index, error)) {
                return false;
            }
            if (instruction->uses_condition_flags && !flags_available) {
                set_machine_error(error, MachineIRErrorKind::InvalidConditionFlags,
                    function_index, block.id, j,
                    "instruction consumes condition flags without a prior definition in this block");
                return false;
            }
            if (instruction->defines_condition_flags) {
                flags_available = true;
            }
        }
        if (!verify_instruction(module, function, &block, block.terminator,
                block.instruction_count, function_index, error)) {
            return false;
        }
        if ((block.terminator->opcode == MachineOpcode::BCond)
            && !flags_available) {
            set_machine_error(error, MachineIRErrorKind::InvalidConditionFlags,
                function_index, block.id, block.instruction_count,
                "conditional branch has no condition-flags definition");
            return false;
        }
        if (!verify_block_successors(function, &block, function_index, error)) {
            return false;
        }
    }
    if (!function->registers_allocated) {
    for (std::size_t i = 0; i < function->virtual_register_count; ++i) {
        const std::uint32_t id = function->virtual_registers[i].id;
        std::size_t definitions = 0U;
        std::uint32_t definition_block_id = 0U;
        std::size_t definition_instruction_index = 0U;
        for (std::size_t b = 0; b < function->basic_block_count; ++b) {
            const MachineBasicBlock& block = *function->basic_blocks[b];
            for (std::size_t j = 0; j <= block.instruction_count; ++j) {
                const MachineInstruction* instruction =
                    (j == block.instruction_count) ? block.terminator : &block.instructions[j];
                bool has_definition = false;
                const std::uint32_t defined_id =
                    instruction_definition_id(instruction, &has_definition);
                if (has_definition && defined_id == id
                    && instruction->opcode != MachineOpcode::MOVK) {
                    ++definitions;
                    definition_block_id = block.id;
                    definition_instruction_index = j;
                }
            }
        }
        if (definitions != 1U) {
            set_machine_error(error,
                definitions == 0U ? MachineIRErrorKind::InvalidDefinition
                    : MachineIRErrorKind::MultipleDefinitions,
                function_index, 0U, 0U,
                "each virtual register must have exactly one defining instruction");
            return false;
        }
        for (std::size_t b = 0; b < function->basic_block_count; ++b) {
            const MachineBasicBlock& block = *function->basic_blocks[b];
            for (std::size_t j = 0; j <= block.instruction_count; ++j) {
                const MachineInstruction* instruction =
                    (j == block.instruction_count) ? block.terminator : &block.instructions[j];
                if (instruction_uses_vreg(instruction, id) && definitions != 1U) {
                    set_machine_error(error, MachineIRErrorKind::InvalidDefinition,
                        function_index, block.id, j,
                        "virtual-register use has no unique definition");
                    return false;
                }
                if (instruction_uses_vreg(instruction, id)) {
                    if (block.id == definition_block_id) {
                        if (definition_instruction_index >= j) {
                            set_machine_error(error, MachineIRErrorKind::InvalidDefinition,
                                function_index, block.id, j,
                                "virtual register is used before its definition in a basic block");
                            return false;
                        }
                    } else {
                        bool definition_dominates_use = false;
                        if (!machine_block_dominates(function, definition_block_id,
                                block.id, &definition_dominates_use)) {
                            set_machine_error(error, MachineIRErrorKind::AllocationFailure,
                                function_index, block.id, j,
                                "unable to allocate verifier control-flow analysis storage");
                            return false;
                        }
                        if (!definition_dominates_use) {
                            set_machine_error(error, MachineIRErrorKind::InvalidDefinition,
                                function_index, block.id, j,
                                "virtual register definition does not dominate its use");
                            return false;
                        }
                    }
                    if (instruction->opcode == MachineOpcode::MOVK
                        && block.id != definition_block_id) {
                        set_machine_error(error, MachineIRErrorKind::InvalidDefinition,
                            function_index, block.id, j,
                            "MOVK must update a virtual register defined earlier in the same block");
                        return false;
                    }
                }
            }
        }
    }
    }
    return true;
}

bool machine_verify_module(
    const MachineModule* module,
    MachineIRError* error
) {
    if (error != nullptr) {
        error->kind = MachineIRErrorKind::None;
        error->function_index = 0U;
        error->block_id = 0U;
        error->instruction_index = 0U;
        error->message = {};
    }
    if (module == nullptr || module->arena == nullptr
        || (module->function_count != 0U && module->functions == nullptr)
        || (module->global_count != 0U && module->globals == nullptr)) {
        set_machine_error(error, MachineIRErrorKind::InvalidArgument,
            0U, 0U, 0U, "module or its storage is invalid");
        return false;
    }
    for (std::size_t i = 0; i < module->global_count; ++i) {
        const MachineGlobal& global = module->globals[i];
        if (global.name.empty() || !valid_machine_type(global.type)
            || (global.type == MachineType::Void && !global.is_aggregate)
            || (global.type != MachineType::Void && global.is_aggregate)
            || global.size == 0U || global.alignment == 0U
            || (global.alignment & (global.alignment - 1U)) != 0U) {
            set_machine_error(error, MachineIRErrorKind::InvalidType,
                0U, 0U, 0U, "global variable has invalid type, size, or alignment");
            return false;
        }
        for (std::size_t j = i + 1U; j < module->global_count; ++j) {
            if (global.name == module->globals[j].name) {
                set_machine_error(error, MachineIRErrorKind::DuplicateGlobal,
                    0U, 0U, 0U, "global symbol is duplicated");
                return false;
            }
        }
    }
    for (std::size_t i = 0; i < module->function_count; ++i) {
        const MachineFunction* function = module->functions[i];
        if (function == nullptr) {
            set_machine_error(error, MachineIRErrorKind::InvalidArgument,
                static_cast<std::uint32_t>(i), 0U, 0U,
                "module contains a null function");
            return false;
        }
        for (std::size_t j = i + 1U; j < module->function_count; ++j) {
            if (module->functions[j] != nullptr
                && function->name == module->functions[j]->name) {
                set_machine_error(error, MachineIRErrorKind::DuplicateFunction,
                    static_cast<std::uint32_t>(i), 0U, 0U,
                    "function symbol is duplicated");
                return false;
            }
        }
        if (!verify_function(module, function, static_cast<std::uint32_t>(i), error)) {
            return false;
        }
    }
    return true;
}
