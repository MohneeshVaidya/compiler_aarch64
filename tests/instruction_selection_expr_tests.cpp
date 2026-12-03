#include "instruction_selection_expr.hpp"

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
    if (condition) {
        std::printf("[PASS] %s\n", name);
    } else {
        std::printf("[FAIL] %s\n", name);
        ++failures;
    }
}

struct Fixture {
    Arena arena{};
    MachineModule module{};
    InstructionSelectionContext selection{};
    InstructionSelectionExpressionContext expression_selection{};
    SemTypeContext types{};
    SemStructContext structures{};
    SemSymbolTable symbols{};
    SemDeclarationContext declarations{};
    SemResolutionContext resolution{};
    SemExpressionContext semantic{};
    SemExpressionTypeEntry expression_types[64]{};
    std::size_t expression_type_count = 0U;
    SemResolvedIdentifier resolved_identifiers[8]{};
    std::size_t resolved_identifier_count = 0U;
    MachineFunction* function = nullptr;
};

static bool fixture_init(Fixture* fixture, MachineType return_type) {
    if (fixture == nullptr || !arena_init(&fixture->arena)
        || !machine_module_init(&fixture->module, &fixture->arena)
        || !instruction_selection_init(&fixture->selection, &fixture->arena,
            &fixture->module)
        || !sema_type_context_init(&fixture->types, &fixture->arena)
        || !sema_struct_context_init(&fixture->structures, &fixture->types)
        || !sema_symbols_init(&fixture->symbols, &fixture->arena)
        || !sema_declarations_init(&fixture->declarations, &fixture->arena,
            &fixture->types, &fixture->structures, &fixture->symbols)
        || !sema_resolution_init(&fixture->resolution, &fixture->arena,
            &fixture->declarations)) {
        return false;
    }
    fixture->semantic.arena = &fixture->arena;
    fixture->semantic.declarations = &fixture->declarations;
    fixture->semantic.resolution = &fixture->resolution;
    fixture->semantic.entries = fixture->expression_types;
    fixture->semantic.entry_count = 0U;
    fixture->semantic.entry_capacity = 64U;
    fixture->resolution.identifiers = fixture->resolved_identifiers;
    fixture->resolution.identifier_count = 0U;
    fixture->resolution.identifier_capacity = 8U;
    return instruction_selection_expression_init(
            &fixture->expression_selection, &fixture->arena,
            &fixture->selection, &fixture->semantic)
        && instruction_selection_begin_function(&fixture->selection,
            "expression_test", return_type, nullptr, 0U, &fixture->function);
}

static void fixture_destroy(Fixture* fixture) {
    arena_destroy(&fixture->arena);
}

static SemType* primitive(Fixture* fixture, PrimitiveType type) {
    SemType* result = nullptr;
    if (!sema_type_make_primitive(&fixture->arena, type, &result)) {
        return nullptr;
    }
    return result;
}

static bool add_type(Fixture* fixture, const Expr* expression, SemType* type) {
    if (fixture->expression_type_count >= 64U || expression == nullptr || type == nullptr) {
        return false;
    }
    fixture->expression_types[fixture->expression_type_count].expression = expression;
    fixture->expression_types[fixture->expression_type_count].type = type;
    ++fixture->expression_type_count;
    fixture->semantic.entry_count = fixture->expression_type_count;
    return true;
}

static bool finish_and_verify(Fixture* fixture, std::uint32_t value) {
    const MachineOperand returned[] = {machine_operand_vreg(value)};
    if (!instruction_selection_terminate(&fixture->selection,
            MachineOpcode::RETURN, returned, 1U)) return false;
    MachineIRError error{};
    const bool verified = machine_verify_module(&fixture->module, &error);
    if (!verified) std::printf("VERIFY ERROR: %s\n", error.message.data());
    return verified;
}

static bool make_integer(Fixture* fixture, const char* text, SemType* type,
    Expr** result) {
    return make_integer_literal_expr(&fixture->arena, SourceLocation{1U, 1U, 0U},
            text, result)
        && add_type(fixture, *result, type);
}

static bool make_boolean(Fixture* fixture, bool value, SemType* type,
    Expr** result) {
    return make_boolean_literal_expr(&fixture->arena, SourceLocation{1U, 1U, 0U},
            value, result)
        && add_type(fixture, *result, type);
}

static void test_integer_constant_materialization() {
    Fixture fixture{};
    Expr* literal = nullptr;
    const bool ready = fixture_init(&fixture, MachineType::U64);
    SemType* type = ready ? primitive(&fixture, PrimitiveType::U64) : nullptr;
    const bool built = ready && make_integer(&fixture,
        "18446744073709551615", type, &literal);
    std::uint32_t value = 0U;
    const bool selected = built && instruction_selection_select_expression(
        &fixture.expression_selection, literal, &value);
    const MachineBasicBlock* block = fixture.function == nullptr ? nullptr
        : machine_function_get_block(fixture.function, fixture.function->entry_block_id);
    const bool shape = selected && block != nullptr
        && block->instruction_count == 4U
        && block->instructions[0].opcode == MachineOpcode::MOVZ
        && block->instructions[1].opcode == MachineOpcode::MOVK
        && block->instructions[2].opcode == MachineOpcode::MOVK
        && block->instructions[3].opcode == MachineOpcode::MOVK
        && finish_and_verify(&fixture, value);
    check(shape, "u64 maximum is materialized using MOVZ and MOVK chunks");
    fixture_destroy(&fixture);
}

static void test_boolean_literal() {
    Fixture fixture{};
    Expr* literal = nullptr;
    const bool ready = fixture_init(&fixture, MachineType::Bool);
    SemType* type = ready ? primitive(&fixture, PrimitiveType::Bool) : nullptr;
    const bool built = ready && make_boolean(&fixture, true, type, &literal);
    std::uint32_t value = 0U;
    const bool selected = built && instruction_selection_select_expression(
        &fixture.expression_selection, literal, &value);
    const MachineBasicBlock* block = fixture.function == nullptr ? nullptr
        : machine_function_get_block(fixture.function, fixture.function->entry_block_id);
    const bool valid = selected && block != nullptr && block->instruction_count == 1U
        && block->instructions[0].opcode == MachineOpcode::MOVZ
        && finish_and_verify(&fixture, value);
    check(valid, "boolean literal lowers to a typed constant register");
    fixture_destroy(&fixture);
}

static void test_identifier_binding() {
    Fixture fixture{};
    const bool ready = fixture_init(&fixture, MachineType::I32);
    MachineFunctionParameter parameter{};
    const bool added = ready && instruction_selection_add_parameter(
        &fixture.selection, "input", MachineType::I32, &parameter);
    SemType* type = ready ? primitive(&fixture, PrimitiveType::I32) : nullptr;
    SemSymbol symbol{};
    symbol.name = "input";
    symbol.kind = SemSymbolKind::Parameter;
    symbol.type = type;
    symbol.location = SourceLocation{1U, 1U, 0U};
    Expr* identifier = nullptr;
    const bool built = added && make_identifier_expr(&fixture.arena,
        SourceLocation{1U, 1U, 0U}, "input", &identifier)
        && add_type(&fixture, identifier, type);
    if (built) {
        fixture.resolved_identifiers[0].expression = identifier;
        fixture.resolved_identifiers[0].symbol = &symbol;
        fixture.resolved_identifier_count = 1U;
        fixture.resolution.identifier_count = 1U;
    }
    const bool bound = built && instruction_selection_expression_bind_symbol(
        &fixture.expression_selection, &symbol, parameter.virtual_register_id);
    std::uint32_t value = 0U;
    const bool selected = bound && instruction_selection_select_expression(
        &fixture.expression_selection, identifier, &value);
    const bool valid = selected && value == parameter.virtual_register_id
        && finish_and_verify(&fixture, value);
    check(valid, "identifier selection retrieves its bound semantic symbol value");
    fixture_destroy(&fixture);
}

static void test_symbol_binding_type_mismatch() {
    Fixture fixture{};
    const bool ready = fixture_init(&fixture, MachineType::I32);
    MachineFunctionParameter parameter{};
    const bool added = ready && instruction_selection_add_parameter(
        &fixture.selection, "input", MachineType::I32, &parameter);
    SemSymbol symbol{};
    symbol.name = "input";
    symbol.kind = SemSymbolKind::Parameter;
    symbol.type = ready ? primitive(&fixture, PrimitiveType::I64) : nullptr;
    const bool rejected = added && !instruction_selection_expression_bind_symbol(
        &fixture.expression_selection, &symbol, parameter.virtual_register_id);
    const auto* error = instruction_selection_expression_error(
        &fixture.expression_selection);
    check(rejected && error != nullptr
        && error->kind == InstructionSelectionExpressionErrorKind::InvalidArgument,
        "symbol binding rejects a virtual register with the wrong machine type");
    fixture_destroy(&fixture);
}

static void test_unary_minus_literal() {
    Fixture fixture{};
    Expr* literal = nullptr;
    Expr* negative = nullptr;
    const bool ready = fixture_init(&fixture, MachineType::I32);
    SemType* type = ready ? primitive(&fixture, PrimitiveType::I32) : nullptr;
    const bool built = ready && make_integer(&fixture, "42", type, &literal)
        && make_unary_expr(&fixture.arena, SourceLocation{1U, 1U, 0U},
            TokenKind::Minus, literal, &negative)
        && add_type(&fixture, negative, type);
    std::uint32_t value = 0U;
    const bool selected = built && instruction_selection_select_expression(
        &fixture.expression_selection, negative, &value);
    const MachineBasicBlock* block = fixture.function == nullptr ? nullptr
        : machine_function_get_block(fixture.function, fixture.function->entry_block_id);
    const bool valid = selected && block != nullptr && block->instruction_count == 2U
        && block->instructions[0].opcode == MachineOpcode::MOVZ
        && block->instructions[0].operands[1].data.immediate == 65494
        && block->instructions[1].opcode == MachineOpcode::MOVK
        && finish_and_verify(&fixture, value);
    check(valid, "negative integer literal is materialized directly without overflowing NEG");
    fixture_destroy(&fixture);
}

static void test_unary_negation() {
    Fixture fixture{};
    Expr* input = nullptr;
    Expr* negative = nullptr;
    const bool ready = fixture_init(&fixture, MachineType::I32);
    SemType* type = ready ? primitive(&fixture, PrimitiveType::I32) : nullptr;
    MachineFunctionParameter parameter{};
    const bool added = ready && instruction_selection_add_parameter(
        &fixture.selection, "x", MachineType::I32, &parameter);
    SemSymbol symbol{};
    symbol.name = "x";
    symbol.kind = SemSymbolKind::Parameter;
    symbol.type = type;
    const bool built = added && make_identifier_expr(&fixture.arena,
        SourceLocation{1U, 1U, 0U}, "x", &input)
        && add_type(&fixture, input, type)
        && make_unary_expr(&fixture.arena, SourceLocation{1U, 1U, 0U},
            TokenKind::Minus, input, &negative)
        && add_type(&fixture, negative, type);
    if (built) {
        fixture.resolved_identifiers[0] = {input, &symbol};
        fixture.resolution.identifier_count = 1U;
    }
    const bool bound = built && instruction_selection_expression_bind_symbol(
        &fixture.expression_selection, &symbol, parameter.virtual_register_id);
    std::uint32_t value = 0U;
    const bool selected = bound && instruction_selection_select_expression(
        &fixture.expression_selection, negative, &value);
    const MachineBasicBlock* block = fixture.function == nullptr ? nullptr
        : machine_function_get_block(fixture.function, fixture.function->entry_block_id);
    const bool valid = selected && block != nullptr && block->instruction_count == 2U
        && block->instructions[1].opcode == MachineOpcode::NEG
        && finish_and_verify(&fixture, value);
    check(valid, "unary negation lowers to NEG");
    fixture_destroy(&fixture);
}

static void test_bitwise_not() {
    Fixture fixture{};
    Expr* input = nullptr;
    Expr* expression = nullptr;
    const bool ready = fixture_init(&fixture, MachineType::U32);
    SemType* type = ready ? primitive(&fixture, PrimitiveType::U32) : nullptr;
    MachineFunctionParameter parameter{};
    const bool added = ready && instruction_selection_add_parameter(
        &fixture.selection, "x", MachineType::U32, &parameter);
    SemSymbol symbol{};
    symbol.name = "x";
    symbol.kind = SemSymbolKind::Parameter;
    symbol.type = type;
    const bool built = added && make_identifier_expr(&fixture.arena,
        SourceLocation{1U, 1U, 0U}, "x", &input)
        && add_type(&fixture, input, type)
        && make_unary_expr(&fixture.arena, SourceLocation{1U, 1U, 0U},
            TokenKind::Tilde, input, &expression)
        && add_type(&fixture, expression, type);
    if (built) {
        fixture.resolved_identifiers[0] = {input, &symbol};
        fixture.resolution.identifier_count = 1U;
    }
    const bool bound = built && instruction_selection_expression_bind_symbol(
        &fixture.expression_selection, &symbol, parameter.virtual_register_id);
    std::uint32_t value = 0U;
    const bool selected = bound && instruction_selection_select_expression(
        &fixture.expression_selection, expression, &value);
    const MachineBasicBlock* block = fixture.function == nullptr ? nullptr
        : machine_function_get_block(fixture.function, fixture.function->entry_block_id);
    const bool valid = selected && block != nullptr && block->instruction_count == 2U
        && block->instructions[1].opcode == MachineOpcode::MVN
        && finish_and_verify(&fixture, value);
    check(valid, "bitwise complement lowers to MVN");
    fixture_destroy(&fixture);
}

static void test_logical_not() {
    Fixture fixture{};
    Expr* input = nullptr;
    Expr* expression = nullptr;
    const bool ready = fixture_init(&fixture, MachineType::Bool);
    SemType* type = ready ? primitive(&fixture, PrimitiveType::Bool) : nullptr;
    MachineFunctionParameter parameter{};
    const bool added = ready && instruction_selection_add_parameter(
        &fixture.selection, "x", MachineType::Bool, &parameter);
    SemSymbol symbol{};
    symbol.name = "x";
    symbol.kind = SemSymbolKind::Parameter;
    symbol.type = type;
    const bool built = added && make_identifier_expr(&fixture.arena,
        SourceLocation{1U, 1U, 0U}, "x", &input)
        && add_type(&fixture, input, type)
        && make_unary_expr(&fixture.arena, SourceLocation{1U, 1U, 0U},
            TokenKind::Bang, input, &expression)
        && add_type(&fixture, expression, type);
    if (built) {
        fixture.resolved_identifiers[0] = {input, &symbol};
        fixture.resolution.identifier_count = 1U;
    }
    const bool bound = built && instruction_selection_expression_bind_symbol(
        &fixture.expression_selection, &symbol, parameter.virtual_register_id);
    std::uint32_t value = 0U;
    const bool selected = bound && instruction_selection_select_expression(
        &fixture.expression_selection, expression, &value);
    const MachineBasicBlock* block = fixture.function == nullptr ? nullptr
        : machine_function_get_block(fixture.function, fixture.function->entry_block_id);
    const bool valid = selected && block != nullptr && block->terminator != nullptr
        && block->terminator->opcode == MachineOpcode::CBZ
        && fixture.function->basic_block_count == 4U
        && finish_and_verify(&fixture, value);
    check(valid, "logical negation lowers through short-circuit CFG blocks");
    fixture_destroy(&fixture);
}

static bool test_binary_opcode(TokenKind token, PrimitiveType primitive_type,
    MachineOpcode expected, const char* name) {
    Fixture fixture{};
    Expr* left = nullptr;
    Expr* right = nullptr;
    Expr* expression = nullptr;
    const bool ready = fixture_init(&fixture, MachineType::I32);
    SemType* type = ready ? primitive(&fixture, primitive_type) : nullptr;
    const bool built = ready && make_integer(&fixture, "9", type, &left)
        && make_integer(&fixture, "3", type, &right)
        && make_binary_expr(&fixture.arena, SourceLocation{1U, 1U, 0U},
            token, left, right, &expression)
        && add_type(&fixture, expression, type);
    std::uint32_t value = 0U;
    const bool selected = built && instruction_selection_select_expression(
        &fixture.expression_selection, expression, &value);
    const MachineBasicBlock* block = fixture.function == nullptr ? nullptr
        : machine_function_get_block(fixture.function, fixture.function->entry_block_id);
    const bool valid = selected && block != nullptr && block->instruction_count >= 3U
        && block->instructions[block->instruction_count - 1U].opcode == expected
        && finish_and_verify(&fixture, value);
    check(valid, name);
    fixture_destroy(&fixture);
    return valid;
}

static void test_arithmetic_and_bitwise() {
    (void)test_binary_opcode(TokenKind::Plus, PrimitiveType::I32,
        MachineOpcode::ADD, "integer addition lowers to ADD");
    (void)test_binary_opcode(TokenKind::Minus, PrimitiveType::I32,
        MachineOpcode::SUB, "integer subtraction lowers to SUB");
    (void)test_binary_opcode(TokenKind::Star, PrimitiveType::I32,
        MachineOpcode::MUL, "integer multiplication lowers to MUL");
    (void)test_binary_opcode(TokenKind::Ampersand, PrimitiveType::I32,
        MachineOpcode::AND, "bitwise AND lowers to AND");
    (void)test_binary_opcode(TokenKind::Pipe, PrimitiveType::I32,
        MachineOpcode::ORR, "bitwise OR lowers to ORR");
    (void)test_binary_opcode(TokenKind::Caret, PrimitiveType::I32,
        MachineOpcode::EOR, "bitwise XOR lowers to EOR");
}

static void test_division_and_remainder() {
    Fixture fixture{};
    Expr* left = nullptr;
    Expr* right = nullptr;
    Expr* expression = nullptr;
    const bool ready = fixture_init(&fixture, MachineType::U32);
    SemType* type = ready ? primitive(&fixture, PrimitiveType::U32) : nullptr;
    const bool built = ready && make_integer(&fixture, "10", type, &left)
        && make_integer(&fixture, "3", type, &right)
        && make_binary_expr(&fixture.arena, SourceLocation{1U, 1U, 0U},
            TokenKind::Percent, left, right, &expression)
        && add_type(&fixture, expression, type);
    std::uint32_t value = 0U;
    const bool selected = built && instruction_selection_select_expression(
        &fixture.expression_selection, expression, &value);
    const MachineBasicBlock* block = fixture.function == nullptr ? nullptr
        : machine_function_get_block(fixture.function, fixture.function->entry_block_id);
    const bool valid = selected && block != nullptr && block->instruction_count == 4U
        && block->instructions[2].opcode == MachineOpcode::UDIV
        && block->instructions[3].opcode == MachineOpcode::MSUB
        && finish_and_verify(&fixture, value);
    check(valid, "unsigned remainder lowers to UDIV followed by MSUB");
    fixture_destroy(&fixture);
}

static void test_signed_division() {
    Fixture fixture{};
    Expr* left = nullptr;
    Expr* right = nullptr;
    Expr* expression = nullptr;
    const bool ready = fixture_init(&fixture, MachineType::I32);
    SemType* type = ready ? primitive(&fixture, PrimitiveType::I32) : nullptr;
    const bool built = ready && make_integer(&fixture, "10", type, &left)
        && make_integer(&fixture, "2", type, &right)
        && make_binary_expr(&fixture.arena, SourceLocation{1U, 1U, 0U},
            TokenKind::Slash, left, right, &expression)
        && add_type(&fixture, expression, type);
    std::uint32_t value = 0U;
    const bool selected = built && instruction_selection_select_expression(
        &fixture.expression_selection, expression, &value);
    const MachineBasicBlock* block = fixture.function == nullptr ? nullptr
        : machine_function_get_block(fixture.function, fixture.function->entry_block_id);
    const bool valid = selected && block != nullptr && block->instruction_count == 3U
        && block->instructions[2].opcode == MachineOpcode::SDIV
        && finish_and_verify(&fixture, value);
    check(valid, "signed division lowers to SDIV");
    fixture_destroy(&fixture);
}

static void test_shifts() {
    Fixture fixture{};
    Expr* left = nullptr;
    Expr* right = nullptr;
    Expr* expression = nullptr;
    const bool ready = fixture_init(&fixture, MachineType::I32);
    SemType* type = ready ? primitive(&fixture, PrimitiveType::I32) : nullptr;
    const bool built = ready && make_integer(&fixture, "8", type, &left)
        && make_integer(&fixture, "1", type, &right)
        && make_binary_expr(&fixture.arena, SourceLocation{1U, 1U, 0U},
            TokenKind::ShiftRight, left, right, &expression)
        && add_type(&fixture, expression, type);
    std::uint32_t value = 0U;
    const bool selected = built && instruction_selection_select_expression(
        &fixture.expression_selection, expression, &value);
    const MachineBasicBlock* block = fixture.function == nullptr ? nullptr
        : machine_function_get_block(fixture.function, fixture.function->entry_block_id);
    const bool valid = selected && block != nullptr && block->instructions[2].opcode
        == MachineOpcode::ASR && finish_and_verify(&fixture, value);
    check(valid, "signed right shift lowers to ASR");
    fixture_destroy(&fixture);
}

static void test_unsigned_comparison() {
    Fixture fixture{};
    Expr* left = nullptr;
    Expr* right = nullptr;
    Expr* expression = nullptr;
    const bool ready = fixture_init(&fixture, MachineType::Bool);
    SemType* type = ready ? primitive(&fixture, PrimitiveType::U64) : nullptr;
    SemType* bool_type = ready ? primitive(&fixture, PrimitiveType::Bool) : nullptr;
    const bool built = ready && make_integer(&fixture, "8", type, &left)
        && make_integer(&fixture, "9", type, &right)
        && make_binary_expr(&fixture.arena, SourceLocation{1U, 1U, 0U},
            TokenKind::Less, left, right, &expression)
        && add_type(&fixture, expression, bool_type);
    std::uint32_t value = 0U;
    const bool selected = built && instruction_selection_select_expression(
        &fixture.expression_selection, expression, &value);
    const MachineBasicBlock* block = fixture.function == nullptr ? nullptr
        : machine_function_get_block(fixture.function, fixture.function->entry_block_id);
    const bool valid = selected && block != nullptr
        && block->instructions[block->instruction_count - 1U].opcode == MachineOpcode::CSET
        && block->instructions[block->instruction_count - 1U].condition == MachineCondition::LO
        && finish_and_verify(&fixture, value);
    check(valid, "unsigned less-than comparison uses condition LO");
    fixture_destroy(&fixture);
}

static void test_signed_comparison() {
    Fixture fixture{};
    Expr* left = nullptr;
    Expr* right = nullptr;
    Expr* expression = nullptr;
    const bool ready = fixture_init(&fixture, MachineType::Bool);
    SemType* type = ready ? primitive(&fixture, PrimitiveType::I32) : nullptr;
    SemType* bool_type = ready ? primitive(&fixture, PrimitiveType::Bool) : nullptr;
    const bool built = ready && make_integer(&fixture, "8", type, &left)
        && make_integer(&fixture, "9", type, &right)
        && make_binary_expr(&fixture.arena, SourceLocation{1U, 1U, 0U},
            TokenKind::GreaterEqual, left, right, &expression)
        && add_type(&fixture, expression, bool_type);
    std::uint32_t value = 0U;
    const bool selected = built && instruction_selection_select_expression(
        &fixture.expression_selection, expression, &value);
    const MachineBasicBlock* block = fixture.function == nullptr ? nullptr
        : machine_function_get_block(fixture.function, fixture.function->entry_block_id);
    const bool valid = selected && block != nullptr
        && block->instructions[block->instruction_count - 1U].condition == MachineCondition::GE
        && finish_and_verify(&fixture, value);
    check(valid, "signed greater-or-equal comparison uses condition GE");
    fixture_destroy(&fixture);
}

static void test_short_circuit(TokenKind op, MachineOpcode branch_opcode,
    const char* name) {
    Fixture fixture{};
    Expr* left = nullptr;
    Expr* right = nullptr;
    Expr* expression = nullptr;
    const bool ready = fixture_init(&fixture, MachineType::Bool);
    SemType* type = ready ? primitive(&fixture, PrimitiveType::Bool) : nullptr;
    const bool built = ready && make_boolean(&fixture, true, type, &left)
        && make_boolean(&fixture, false, type, &right)
        && make_binary_expr(&fixture.arena, SourceLocation{1U, 1U, 0U},
            op, left, right, &expression)
        && add_type(&fixture, expression, type);
    std::uint32_t value = 0U;
    const bool selected = built && instruction_selection_select_expression(
        &fixture.expression_selection, expression, &value);
    MachineBasicBlock* entry = fixture.function == nullptr ? nullptr
        : machine_function_get_block(fixture.function, fixture.function->entry_block_id);
    const bool branch_ok = selected && entry != nullptr && entry->terminator != nullptr
        && entry->terminator->opcode == branch_opcode
        && entry->successor_count == 2U;
    const bool valid = branch_ok && finish_and_verify(&fixture, value);
    check(valid, name);
    fixture_destroy(&fixture);
}

static void test_short_circuit_and() {
    test_short_circuit(TokenKind::LogicalAnd, MachineOpcode::CBZ,
        "logical AND uses a short-circuit CBZ and merge block");
}

static void test_short_circuit_or() {
    test_short_circuit(TokenKind::LogicalOr, MachineOpcode::CBNZ,
        "logical OR uses a short-circuit CBNZ and merge block");
}

static void test_same_machine_type_cast() {
    Fixture fixture{};
    Expr* literal = nullptr;
    Expr* cast = nullptr;
    TypeNode* target = nullptr;
    const bool ready = fixture_init(&fixture, MachineType::I32);
    SemType* type = ready ? primitive(&fixture, PrimitiveType::I32) : nullptr;
    const bool built = ready && make_integer(&fixture, "7", type, &literal)
        && make_primitive_type(&fixture.arena, SourceLocation{1U, 1U, 0U},
            PrimitiveType::I32, &target)
        && make_cast_expr(&fixture.arena, SourceLocation{1U, 1U, 0U},
            target, literal, &cast)
        && add_type(&fixture, cast, type);
    std::uint32_t value = 0U;
    const bool selected = built && instruction_selection_select_expression(
        &fixture.expression_selection, cast, &value);
    const MachineBasicBlock* block = fixture.function == nullptr ? nullptr
        : machine_function_get_block(fixture.function, fixture.function->entry_block_id);
    const bool valid = selected && block != nullptr && block->instruction_count == 1U
        && finish_and_verify(&fixture, value);
    check(valid, "representation-preserving cast reuses its operand register");
    fixture_destroy(&fixture);
}

static void test_integer_cast_rejected_without_conversion_opcode() {
    Fixture fixture{};
    Expr* literal = nullptr;
    Expr* cast = nullptr;
    TypeNode* target = nullptr;
    const bool ready = fixture_init(&fixture, MachineType::I64);
    SemType* source_type = ready ? primitive(&fixture, PrimitiveType::I32) : nullptr;
    SemType* target_type = ready ? primitive(&fixture, PrimitiveType::I64) : nullptr;
    const bool built = ready && make_integer(&fixture, "7", source_type, &literal)
        && make_primitive_type(&fixture.arena, SourceLocation{1U, 1U, 0U},
            PrimitiveType::I64, &target)
        && make_cast_expr(&fixture.arena, SourceLocation{1U, 1U, 0U},
            target, literal, &cast)
        && add_type(&fixture, cast, target_type);
    std::uint32_t value = 0U;
    const bool selected = built && !instruction_selection_select_expression(
        &fixture.expression_selection, cast, &value);
    const auto* error = instruction_selection_expression_error(
        &fixture.expression_selection);
    check(selected && error != nullptr
        && error->kind == InstructionSelectionExpressionErrorKind::UnsupportedCast,
        "width-changing integer cast is rejected until conversion opcodes exist");
    fixture_destroy(&fixture);
}

static void test_sizeof_primitive() {
    Fixture fixture{};
    Expr* expression = nullptr;
    TypeNode* measured = nullptr;
    const bool ready = fixture_init(&fixture, MachineType::U64);
    SemType* result_type = ready ? primitive(&fixture, PrimitiveType::U64) : nullptr;
    const bool built = ready
        && make_primitive_type(&fixture.arena, SourceLocation{1U, 1U, 0U},
            PrimitiveType::I32, &measured)
        && make_sizeof_expr(&fixture.arena, SourceLocation{1U, 1U, 0U},
            measured, &expression)
        && add_type(&fixture, expression, result_type);
    std::uint32_t value = 0U;
    const bool selected = built && instruction_selection_select_expression(
        &fixture.expression_selection, expression, &value);
    const MachineBasicBlock* block = fixture.function == nullptr ? nullptr
        : machine_function_get_block(fixture.function, fixture.function->entry_block_id);
    const bool valid = selected && block != nullptr && block->instruction_count == 1U
        && block->instructions[0].opcode == MachineOpcode::MOVZ
        && block->instructions[0].operands[1].data.immediate == 4
        && finish_and_verify(&fixture, value);
    check(valid, "sizeof(i32) is folded to a u64 constant");
    fixture_destroy(&fixture);
}

int main() {
    test_integer_constant_materialization();
    test_boolean_literal();
    test_identifier_binding();
    test_symbol_binding_type_mismatch();
    test_unary_minus_literal();
    test_unary_negation();
    test_bitwise_not();
    test_logical_not();
    test_arithmetic_and_bitwise();
    test_division_and_remainder();
    test_signed_division();
    test_shifts();
    test_unsigned_comparison();
    test_signed_comparison();
    test_short_circuit_and();
    test_short_circuit_or();
    test_same_machine_type_cast();
    test_integer_cast_rejected_without_conversion_opcode();
    test_sizeof_primitive();
    std::printf("\n%d/%d tests passed\n", tests_run - failures, tests_run);
    return failures == 0 ? 0 : 1;
}
