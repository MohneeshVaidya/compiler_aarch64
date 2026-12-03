#include "instruction_selection_memory.hpp"

#include "arena.hpp"
#include "ast.hpp"
#include "sema_aliases.hpp"
#include "sema_declarations.hpp"
#include "sema_resolution.hpp"
#include "sema_structs.hpp"
#include "sema_symbols.hpp"
#include "sema_types.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>

static int failures = 0;
static int tests_run = 0;

static void check(bool condition, const char* name) {
    ++tests_run;
    if (condition) std::printf("[PASS] %s\n", name);
    else { std::printf("[FAIL] %s\n", name); ++failures; }
}

struct Fixture {
    Arena arena{};
    MachineModule module{};
    InstructionSelectionContext selection{};
    InstructionSelectionExpressionContext expression_selection{};
    InstructionSelectionMemoryContext memory{};
    SemTypeContext types{};
    SemStructContext structures{};
    SemSymbolTable symbols{};
    SemDeclarationContext declarations{};
    SemResolutionContext resolution{};
    SemExpressionContext semantic{};
    SemExpressionTypeEntry expression_types[32]{};
    std::size_t expression_type_count = 0U;
    SemResolvedIdentifier resolved[8]{};
    MachineFunction* function = nullptr;
};

static bool fixture_init(Fixture* f, MachineType return_type) {
    if (!arena_init(&f->arena) || !machine_module_init(&f->module, &f->arena)
        || !instruction_selection_init(&f->selection, &f->arena, &f->module)
        || !sema_type_context_init(&f->types, &f->arena)
        || !sema_struct_context_init(&f->structures, &f->types)
        || !sema_symbols_init(&f->symbols, &f->arena)
        || !sema_declarations_init(&f->declarations, &f->arena, &f->types,
            &f->structures, &f->symbols)
        || !sema_resolution_init(&f->resolution, &f->arena, &f->declarations)) return false;
    f->semantic.arena = &f->arena;
    f->semantic.declarations = &f->declarations;
    f->semantic.resolution = &f->resolution;
    f->semantic.entries = f->expression_types;
    f->semantic.entry_capacity = 32U;
    f->resolution.identifiers = f->resolved;
    f->resolution.identifier_capacity = 8U;
    if (!instruction_selection_expression_init(&f->expression_selection,
            &f->arena, &f->selection, &f->semantic)
        || !instruction_selection_memory_init(&f->memory, &f->arena,
            &f->expression_selection)
        || !instruction_selection_begin_function(&f->selection, "memory_test",
            return_type, nullptr, 0U, &f->function)) return false;
    return true;
}

static void fixture_destroy(Fixture* f) { arena_destroy(&f->arena); }

static SemType* primitive(Fixture* f, PrimitiveType kind) {
    SemType* type = nullptr;
    if (!sema_type_make_primitive(&f->arena, kind, &type)) return nullptr;
    return type;
}

static bool add_type(Fixture* f, const Expr* expression, SemType* type) {
    if (f->expression_type_count >= 32U || expression == nullptr || type == nullptr) return false;
    f->expression_types[f->expression_type_count++] = {expression, type};
    f->semantic.entry_count = f->expression_type_count;
    return true;
}

static bool finish(Fixture* f, std::uint32_t value) {
    const MachineOperand operand[] = {machine_operand_vreg(value)};
    if (!instruction_selection_terminate(&f->selection, MachineOpcode::RETURN,
            operand, 1U)) return false;
    MachineIRError error{};
    const bool ok = machine_verify_module(&f->module, &error);
    if (!ok) std::printf("VERIFY: %s\n", error.message.data());
    return ok;
}

static bool bind_identifier(Fixture* f, Expr* expression, SemSymbol* symbol) {
    f->resolved[0] = {expression, symbol};
    f->resolution.identifier_count = 1U;
    return true;
}

static void test_address_of_local() {
    Fixture f{};
    const bool ready = fixture_init(&f, MachineType::Ptr);
    SemType* i32 = ready ? primitive(&f, PrimitiveType::I32) : nullptr;
    SemType* ptr = nullptr;
    const bool made_ptr = ready && sema_type_make_pointer(&f.arena, i32, &ptr);
    SemSymbol symbol{};
    symbol.name = "local"; symbol.kind = SemSymbolKind::LocalVariable; symbol.type = i32;
    Expr* identifier = nullptr; Expr* address = nullptr;
    const bool built = made_ptr && make_identifier_expr(&f.arena, SourceLocation{1U,1U,0U},
            "local", &identifier)
        && add_type(&f, identifier, i32)
        && make_unary_expr(&f.arena, SourceLocation{1U,1U,0U}, TokenKind::Ampersand,
            identifier, &address)
        && add_type(&f, address, ptr) && bind_identifier(&f, identifier, &symbol);
    MachineFrameIndex frame{};
    const bool storage = built && instruction_selection_memory_bind_stack_symbol(
        &f.memory, &symbol, false, 0U, &frame);
    std::uint32_t result = 0U;
    const bool selected = storage && instruction_selection_select_expression(
        &f.expression_selection, address, &result);
    const MachineBasicBlock* block = f.function == nullptr ? nullptr
        : machine_function_get_block(f.function, f.function->entry_block_id);
    const bool valid = selected && block != nullptr && block->instruction_count == 1U
        && block->instructions[0].opcode == MachineOpcode::LEA
        && block->instructions[0].operands[1].kind == MachineOperandKind::FrameIndex
        && finish(&f, result);
    check(valid, "address-of local materializes its frame-index address");
    fixture_destroy(&f);
}

static void test_dereference_load() {
    Fixture f{};
    const bool ready = fixture_init(&f, MachineType::I32);
    SemType* i32 = ready ? primitive(&f, PrimitiveType::I32) : nullptr;
    SemType* ptr = nullptr;
    const bool made_ptr = ready && sema_type_make_pointer(&f.arena, i32, &ptr);
    MachineFunctionParameter parameter{};
    const bool added = made_ptr && instruction_selection_add_parameter(
        &f.selection, "p", MachineType::Ptr, &parameter);
    SemSymbol symbol{};
    symbol.name = "p"; symbol.kind = SemSymbolKind::Parameter; symbol.type = ptr;
    Expr* identifier = nullptr; Expr* dereference = nullptr;
    const bool built = added && make_identifier_expr(&f.arena, SourceLocation{1U,1U,0U},
            "p", &identifier)
        && add_type(&f, identifier, ptr)
        && make_unary_expr(&f.arena, SourceLocation{1U,1U,0U}, TokenKind::Star,
            identifier, &dereference)
        && add_type(&f, dereference, i32) && bind_identifier(&f, identifier, &symbol)
        && instruction_selection_expression_bind_symbol(&f.expression_selection,
            &symbol, parameter.virtual_register_id);
    std::uint32_t result = 0U;
    const bool selected = built && instruction_selection_select_expression(
        &f.expression_selection, dereference, &result);
    const MachineBasicBlock* block = f.function == nullptr ? nullptr
        : machine_function_get_block(f.function, f.function->entry_block_id);
    if (!selected) {
        const auto* me = instruction_selection_memory_error(&f.memory);
        const auto* ee = instruction_selection_expression_error(&f.expression_selection);
        std::printf("DEREF DEBUG selected=false memory=%s expression=%s\n",
            me == nullptr ? "none" : me->message.data(),
            ee == nullptr ? "none" : ee->message.data());
    }
    const bool valid = selected && block != nullptr && block->instruction_count == 2U
        && block->instructions[1].opcode == MachineOpcode::LDR
        && finish(&f, result);
    check(valid, "pointer dereference lowers to a typed indirect load");
    fixture_destroy(&f);
}

static void test_assignment_store() {
    Fixture f{};
    const bool ready = fixture_init(&f, MachineType::I32);
    SemType* i32 = ready ? primitive(&f, PrimitiveType::I32) : nullptr;
    SemSymbol symbol{};
    symbol.name = "local"; symbol.kind = SemSymbolKind::LocalVariable;
    symbol.type = i32; symbol.mutable_value = true;
    Expr* identifier = nullptr; Expr* literal = nullptr; Expr* assignment = nullptr;
    const bool built = ready && make_identifier_expr(&f.arena, SourceLocation{1U,1U,0U},
            "local", &identifier)
        && add_type(&f, identifier, i32)
        && make_integer_literal_expr(&f.arena, SourceLocation{1U,1U,0U}, "9", &literal)
        && add_type(&f, literal, i32)
        && make_assignment_expr(&f.arena, SourceLocation{1U,1U,0U},
            identifier, literal, &assignment)
        && add_type(&f, assignment, i32) && bind_identifier(&f, identifier, &symbol);
    MachineFrameIndex frame{};
    const bool storage = built && instruction_selection_memory_bind_stack_symbol(
        &f.memory, &symbol, false, 0U, &frame);
    std::uint32_t result = 0U;
    const bool selected = storage && instruction_selection_select_expression(
        &f.expression_selection, assignment, &result);
    const MachineBasicBlock* block = f.function == nullptr ? nullptr
        : machine_function_get_block(f.function, f.function->entry_block_id);
    if (!selected) {
        const auto* me = instruction_selection_memory_error(&f.memory);
        const auto* ee = instruction_selection_expression_error(&f.expression_selection);
        std::printf("ASSIGN DEBUG selected=false memory=%s expression=%s\n",
            me == nullptr ? "none" : me->message.data(),
            ee == nullptr ? "none" : ee->message.data());
    }
    const bool valid = selected && block != nullptr && block->instruction_count == 3U
        && block->instructions[2].opcode == MachineOpcode::STR
        && finish(&f, result);
    check(valid, "assignment to a stack local lowers to a store and yields its value");
    fixture_destroy(&f);
}

static void test_bool_load_width() {
    Fixture f{};
    const bool ready = fixture_init(&f, MachineType::Bool);
    SemType* boolean = ready ? primitive(&f, PrimitiveType::Bool) : nullptr;
    SemType* ptr = nullptr;
    const bool made_ptr = ready && sema_type_make_pointer(&f.arena, boolean, &ptr);
    MachineFunctionParameter parameter{};
    const bool added = made_ptr && instruction_selection_add_parameter(
        &f.selection, "p", MachineType::Ptr, &parameter);
    SemSymbol symbol{}; symbol.name = "p"; symbol.kind = SemSymbolKind::Parameter; symbol.type = ptr;
    Expr* identifier = nullptr; Expr* dereference = nullptr;
    const bool built = added && make_identifier_expr(&f.arena, SourceLocation{1U,1U,0U},
            "p", &identifier)
        && add_type(&f, identifier, ptr)
        && make_unary_expr(&f.arena, SourceLocation{1U,1U,0U}, TokenKind::Star,
            identifier, &dereference)
        && add_type(&f, dereference, boolean) && bind_identifier(&f, identifier, &symbol)
        && instruction_selection_expression_bind_symbol(&f.expression_selection,
            &symbol, parameter.virtual_register_id);
    std::uint32_t result = 0U;
    const bool selected = built && instruction_selection_select_expression(
        &f.expression_selection, dereference, &result);
    const MachineBasicBlock* block = f.function == nullptr ? nullptr
        : machine_function_get_block(f.function, f.function->entry_block_id);
    if (!selected) {
        const auto* me = instruction_selection_memory_error(&f.memory);
        const auto* ee = instruction_selection_expression_error(&f.expression_selection);
        std::printf("BOOL DEBUG selected=false memory=%s expression=%s\n",
            me == nullptr ? "none" : me->message.data(),
            ee == nullptr ? "none" : ee->message.data());
    }
    const bool valid = selected && block != nullptr && block->instruction_count == 2U
        && block->instructions[1].opcode == MachineOpcode::LDRB
        && finish(&f, result);
    check(valid, "boolean dereference uses byte-width load");
    fixture_destroy(&f);
}

static void test_struct_field_access() {
    Fixture f{};
    const bool ready = fixture_init(&f, MachineType::I64);
    SemType* i32 = ready ? primitive(&f, PrimitiveType::I32) : nullptr;
    SemType* i64 = ready ? primitive(&f, PrimitiveType::I64) : nullptr;
    SemType* structure = nullptr;
    const bool made_struct = ready && sema_type_make_struct(&f.arena, 7U, &structure);
    SemStructField fields[2]{};
    fields[0] = {"first", i32, 0U};
    fields[1] = {"second", i64, 8U};
    SemStructLayout layout{};
    layout.type = structure;
    layout.fields = fields;
    layout.field_count = 2U;
    layout.size = 16U;
    layout.alignment = 8U;
    layout.defined = true;
    f.structures.layouts = &layout;
    f.structures.layout_count = 1U;
    f.structures.layout_capacity = 1U;
    SemSymbol symbol{};
    symbol.name = "record"; symbol.kind = SemSymbolKind::LocalVariable;
    symbol.type = structure;
    Expr* identifier = nullptr;
    Expr* field = nullptr;
    const bool built = made_struct
        && make_identifier_expr(&f.arena, SourceLocation{1U,1U,0U},
            "record", &identifier)
        && add_type(&f, identifier, structure)
        && make_field_access_expr(&f.arena, SourceLocation{1U,1U,0U},
            identifier, "second", &field)
        && add_type(&f, field, i64)
        && bind_identifier(&f, identifier, &symbol);
    MachineFrameIndex frame{};
    const bool storage = built && instruction_selection_memory_bind_stack_symbol(
        &f.memory, &symbol, false, 0U, &frame);
    std::uint32_t result = 0U;
    const bool selected = storage && instruction_selection_select_expression(
        &f.expression_selection, field, &result);
    const MachineBasicBlock* block = f.function == nullptr ? nullptr
        : machine_function_get_block(f.function, f.function->entry_block_id);
    const bool valid = selected && block != nullptr && block->instruction_count == 3U
        && block->instructions[0].opcode == MachineOpcode::LEA
        && block->instructions[1].opcode == MachineOpcode::LEA
        && block->instructions[1].operands[2].data.immediate == 8
        && block->instructions[2].opcode == MachineOpcode::LDR
        && finish(&f, result);
    check(valid, "structure field access uses the semantic field offset");
    fixture_destroy(&f);
}

static void test_global_address() {
    Fixture f{};
    const bool ready = fixture_init(&f, MachineType::Ptr);
    SemType* i64 = ready ? primitive(&f, PrimitiveType::I64) : nullptr;
    SemType* ptr = nullptr;
    const bool made_ptr = ready && sema_type_make_pointer(&f.arena, i64, &ptr);
    SemSymbol symbol{};
    symbol.name = "global_counter";
    symbol.kind = SemSymbolKind::GlobalVariable;
    symbol.type = i64;
    Expr* identifier = nullptr;
    Expr* address = nullptr;
    const bool built = made_ptr
        && make_identifier_expr(&f.arena, SourceLocation{1U,1U,0U},
            "global_counter", &identifier)
        && add_type(&f, identifier, i64)
        && make_unary_expr(&f.arena, SourceLocation{1U,1U,0U},
            TokenKind::Ampersand, identifier, &address)
        && add_type(&f, address, ptr)
        && bind_identifier(&f, identifier, &symbol)
        && instruction_selection_memory_bind_global_symbol(
            &f.memory, &symbol, "global_counter");
    std::uint32_t result = 0U;
    const bool selected = built && instruction_selection_select_expression(
        &f.expression_selection, address, &result);
    const MachineBasicBlock* block = f.function == nullptr ? nullptr
        : machine_function_get_block(f.function, f.function->entry_block_id);
    const bool valid = selected && block != nullptr && block->instruction_count == 1U
        && block->instructions[0].opcode == MachineOpcode::LEA
        && block->instructions[0].operands[1].kind == MachineOperandKind::Symbol
        && finish(&f, result);
    check(valid, "address-of global materializes its symbol address");
    fixture_destroy(&f);
}

static void test_global_read() {
    Fixture f{};
    const bool ready = fixture_init(&f, MachineType::I64);
    SemType* i64 = ready ? primitive(&f, PrimitiveType::I64) : nullptr;
    SemSymbol symbol{};
    symbol.name = "global_counter";
    symbol.kind = SemSymbolKind::GlobalVariable;
    symbol.type = i64;
    Expr* identifier = nullptr;
    const bool built = ready
        && make_identifier_expr(&f.arena, SourceLocation{1U,1U,0U},
            "global_counter", &identifier)
        && add_type(&f, identifier, i64)
        && bind_identifier(&f, identifier, &symbol)
        && instruction_selection_memory_bind_global_symbol(
            &f.memory, &symbol, "global_counter");
    std::uint32_t result = 0U;
    const bool selected = built && instruction_selection_select_expression(
        &f.expression_selection, identifier, &result);
    const MachineBasicBlock* block = f.function == nullptr ? nullptr
        : machine_function_get_block(f.function, f.function->entry_block_id);
    const bool valid = selected && block != nullptr && block->instruction_count == 2U
        && block->instructions[0].opcode == MachineOpcode::LEA
        && block->instructions[1].opcode == MachineOpcode::LDR
        && finish(&f, result);
    check(valid, "global identifier lowers to symbol address followed by a load");
    fixture_destroy(&f);
}

static void test_local_read() {
    Fixture f{};
    const bool ready = fixture_init(&f, MachineType::I32);
    SemType* i32 = ready ? primitive(&f, PrimitiveType::I32) : nullptr;
    SemSymbol symbol{};
    symbol.name = "local";
    symbol.kind = SemSymbolKind::LocalVariable;
    symbol.type = i32;
    Expr* identifier = nullptr;
    const bool built = ready
        && make_identifier_expr(&f.arena, SourceLocation{1U,1U,0U},
            "local", &identifier)
        && add_type(&f, identifier, i32)
        && bind_identifier(&f, identifier, &symbol);
    MachineFrameIndex frame{};
    const bool storage = built && instruction_selection_memory_bind_stack_symbol(
        &f.memory, &symbol, false, 0U, &frame);
    std::uint32_t result = 0U;
    const bool selected = storage && instruction_selection_select_expression(
        &f.expression_selection, identifier, &result);
    const MachineBasicBlock* block = f.function == nullptr ? nullptr
        : machine_function_get_block(f.function, f.function->entry_block_id);
    const bool valid = selected && block != nullptr && block->instruction_count == 2U
        && block->instructions[0].opcode == MachineOpcode::LEA
        && block->instructions[1].opcode == MachineOpcode::LDR
        && block->instructions[1].operands[1].data.memory.base_kind
            == MachineMemoryBaseKind::Register
        && finish(&f, result);
    check(valid, "local identifier without a register binding loads from its stack object");
    fixture_destroy(&f);
}

static void test_address_taken_parameter_reads_memory() {
    Fixture f{};
    const bool ready = fixture_init(&f, MachineType::I32);
    SemType* i32 = ready ? primitive(&f, PrimitiveType::I32) : nullptr;
    MachineFunctionParameter parameter{};
    const bool added = ready && instruction_selection_add_parameter(
        &f.selection, "parameter", MachineType::I32, &parameter);
    SemSymbol symbol{};
    symbol.name = "parameter";
    symbol.kind = SemSymbolKind::Parameter;
    symbol.type = i32;
    Expr* identifier = nullptr;
    const bool built = added
        && make_identifier_expr(&f.arena, SourceLocation{1U,1U,0U},
            "parameter", &identifier)
        && add_type(&f, identifier, i32)
        && bind_identifier(&f, identifier, &symbol)
        && instruction_selection_expression_bind_symbol(
            &f.expression_selection, &symbol, parameter.virtual_register_id);
    MachineFrameIndex frame{};
    const bool storage = built && instruction_selection_memory_bind_stack_symbol(
        &f.memory, &symbol, true, parameter.virtual_register_id, &frame);
    std::uint32_t result = 0U;
    const bool selected = storage && instruction_selection_select_expression(
        &f.expression_selection, identifier, &result);
    const MachineBasicBlock* block = f.function == nullptr ? nullptr
        : machine_function_get_block(f.function, f.function->entry_block_id);
    const bool valid = selected && result != parameter.virtual_register_id
        && block != nullptr && block->instruction_count == 4U
        && block->instructions[1].opcode == MachineOpcode::STR
        && block->instructions[3].opcode == MachineOpcode::LDR
        && finish(&f, result);
    check(valid, "address-taken parameter reads reload from its stack home");
    fixture_destroy(&f);
}

int main() {
    test_address_of_local();
    test_dereference_load();
    test_assignment_store();
    test_bool_load_width();
    test_struct_field_access();
    test_global_address();
    test_global_read();
    test_local_read();
    test_address_taken_parameter_reads_memory();
    std::printf("\n%d/%d tests passed\n", tests_run - failures, tests_run);
    return failures == 0 ? 0 : 1;
}
