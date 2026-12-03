#include "instruction_selection_control_flow.hpp"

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
    else {
        std::printf("[FAIL] %s\n", name);
        ++failures;
    }
}

struct Fixture {
    Arena arena{};
    MachineModule module{};
    InstructionSelectionContext selection{};
    InstructionSelectionExpressionContext expression_selection{};
    InstructionSelectionMemoryContext memory{};
    InstructionSelectionStatementContext statements{};
    SemTypeContext types{};
    SemStructContext structures{};
    SemSymbolTable symbols{};
    SemDeclarationContext declarations{};
    SemResolutionContext resolution{};
    SemExpressionContext semantic{};
    SemExpressionTypeEntry expression_types[32]{};
    std::size_t expression_type_count = 0U;
    SemResolvedLocal resolved_locals[4]{};
    MachineFunction* function = nullptr;
};

static bool fixture_init(Fixture* f, MachineType return_type) {
    if (!arena_init(&f->arena)
        || !machine_module_init(&f->module, &f->arena)
        || !instruction_selection_init(&f->selection, &f->arena, &f->module)
        || !sema_type_context_init(&f->types, &f->arena)
        || !sema_struct_context_init(&f->structures, &f->types)
        || !sema_symbols_init(&f->symbols, &f->arena)
        || !sema_declarations_init(&f->declarations, &f->arena,
            &f->types, &f->structures, &f->symbols)
        || !sema_resolution_init(&f->resolution, &f->arena, &f->declarations)) {
        return false;
    }
    f->semantic.arena = &f->arena;
    f->semantic.declarations = &f->declarations;
    f->semantic.resolution = &f->resolution;
    f->semantic.entries = f->expression_types;
    f->semantic.entry_count = 0U;
    f->semantic.entry_capacity = 32U;
    f->resolution.locals = f->resolved_locals;
    f->resolution.local_count = 0U;
    f->resolution.local_capacity = 4U;
    if (!instruction_selection_expression_init(&f->expression_selection,
            &f->arena, &f->selection, &f->semantic)
        || !instruction_selection_memory_init(&f->memory, &f->arena,
            &f->expression_selection)
        || !instruction_selection_statement_init(&f->statements, &f->arena,
            &f->memory)
        || !instruction_selection_begin_function(&f->selection, "control_flow_test",
            return_type, nullptr, 0U, &f->function)) {
        return false;
    }
    return true;
}

static void fixture_destroy(Fixture* f) { arena_destroy(&f->arena); }

static SemType* primitive(Fixture* f, PrimitiveType kind) {
    SemType* type = nullptr;
    return sema_type_make_primitive(&f->arena, kind, &type) ? type : nullptr;
}

static bool annotate(Fixture* f, const Expr* expr, SemType* type) {
    if (f->expression_type_count >= 32U || expr == nullptr || type == nullptr) {
        return false;
    }
    f->expression_types[f->expression_type_count++] =
        SemExpressionTypeEntry{expr, type};
    f->semantic.entry_count = f->expression_type_count;
    return true;
}

static bool make_bool(Fixture* f, bool value, Expr** result) {
    SemType* type = primitive(f, PrimitiveType::Bool);
    return type != nullptr
        && make_boolean_literal_expr(&f->arena, SourceLocation{1U,1U,0U},
            value, result)
        && annotate(f, *result, type);
}

static bool make_i32(Fixture* f, const char* text, Expr** result) {
    SemType* type = primitive(f, PrimitiveType::I32);
    return type != nullptr
        && make_integer_literal_expr(&f->arena, SourceLocation{1U,1U,0U},
            text, result)
        && annotate(f, *result, type);
}

static bool verify(Fixture* f) {
    MachineIRError error{};
    const bool ok = machine_verify_module(&f->module, &error);
    if (!ok) std::printf("VERIFY: %.*s\n",
        static_cast<int>(error.message.size()), error.message.data());
    return ok;
}

static void test_if_else_builds_cfg() {
    Fixture f{};
    Expr* condition = nullptr;
    Stmt* then_stmt = nullptr;
    Stmt* else_stmt = nullptr;
    Stmt* if_stmt = nullptr;
    Stmt* body = nullptr;
    const bool built = fixture_init(&f, MachineType::Void)
        && make_bool(&f, true, &condition)
        && make_block_stmt(&f.arena, SourceLocation{1,1,0}, nullptr, 0U, &then_stmt)
        && make_block_stmt(&f.arena, SourceLocation{1,1,0}, nullptr, 0U, &else_stmt)
        && make_if_stmt(&f.arena, SourceLocation{1,1,0}, condition,
            then_stmt, else_stmt, &if_stmt)
        && make_block_stmt(&f.arena, SourceLocation{1,1,0}, &if_stmt, 1U, &body);
    const bool selected = built
        && instruction_selection_select_function_body(&f.statements, body,
            MachineType::Void);
    check(selected && f.function->basic_block_count == 4U && verify(&f),
        "if/else lowers to then, else, and merge blocks with valid CFG");
    fixture_destroy(&f);
}

static void test_if_without_else_builds_false_edge_to_merge() {
    Fixture f{};
    Expr* condition = nullptr;
    Stmt* then_stmt = nullptr;
    Stmt* if_stmt = nullptr;
    Stmt* body = nullptr;
    const bool built = fixture_init(&f, MachineType::Void)
        && make_bool(&f, false, &condition)
        && make_block_stmt(&f.arena, SourceLocation{1,1,0}, nullptr, 0U, &then_stmt)
        && make_if_stmt(&f.arena, SourceLocation{1,1,0}, condition,
            then_stmt, nullptr, &if_stmt)
        && make_block_stmt(&f.arena, SourceLocation{1,1,0}, &if_stmt, 1U, &body);
    const bool selected = built
        && instruction_selection_select_function_body(&f.statements, body,
            MachineType::Void);
    check(selected && verify(&f),
        "if without else preserves false path through merge block");
    fixture_destroy(&f);
}

static void test_condition_loop_and_break() {
    Fixture f{};
    Expr* condition = nullptr;
    Stmt* break_stmt = nullptr;
    Stmt* loop_body = nullptr;
    Stmt* loop = nullptr;
    Stmt* body = nullptr;
    const bool built = fixture_init(&f, MachineType::Void)
        && make_bool(&f, true, &condition)
        && make_break_stmt(&f.arena, SourceLocation{1,1,0}, &break_stmt)
        && make_block_stmt(&f.arena, SourceLocation{1,1,0}, &break_stmt, 1U,
            &loop_body)
        && make_condition_for_stmt(&f.arena, SourceLocation{1,1,0},
            condition, loop_body, &loop)
        && make_block_stmt(&f.arena, SourceLocation{1,1,0}, &loop, 1U, &body);
    const bool selected = built
        && instruction_selection_select_function_body(&f.statements, body,
            MachineType::Void);
    check(selected && verify(&f),
        "condition-based loop lowers condition, body, exit, and break edge");
    fixture_destroy(&f);
}

static void test_c_style_loop_continue_targets_update() {
    Fixture f{};
    Expr* initial = nullptr;
    Expr* condition = nullptr;
    Expr* update = nullptr;
    Stmt* continue_stmt = nullptr;
    Stmt* loop_body = nullptr;
    Stmt* loop = nullptr;
    Stmt* body = nullptr;
    ForInitializer initializer{};
    const bool built = fixture_init(&f, MachineType::Void)
        && make_i32(&f, "0", &initial)
        && make_bool(&f, true, &condition)
        && make_i32(&f, "1", &update)
        && make_for_initializer_expression(initial, &initializer)
        && make_continue_stmt(&f.arena, SourceLocation{1,1,0}, &continue_stmt)
        && make_block_stmt(&f.arena, SourceLocation{1,1,0}, &continue_stmt, 1U,
            &loop_body)
        && make_c_style_for_stmt(&f.arena, SourceLocation{1,1,0},
            &initializer, condition, update, loop_body, &loop)
        && make_block_stmt(&f.arena, SourceLocation{1,1,0}, &loop, 1U, &body);
    const bool selected = built
        && instruction_selection_select_function_body(&f.statements, body,
            MachineType::Void);
    bool continue_targets_update = false;
    if (selected && f.function->basic_block_count >= 5U) {
        const MachineBasicBlock* body_block = f.function->basic_blocks[2U];
        const MachineBasicBlock* update_block = f.function->basic_blocks[3U];
        continue_targets_update = body_block->terminator != nullptr
            && body_block->terminator->opcode == MachineOpcode::B
            && body_block->terminator->operands[0].data.block_id == update_block->id;
    }
    check(selected && continue_targets_update && verify(&f),
        "C-style loop continue branches to update block");
    fixture_destroy(&f);
}


static void test_c_style_loop_variable_initializer_gets_stack_storage() {
    Fixture f{};
    Expr* initial = nullptr;
    Expr* condition = nullptr;
    Stmt* loop_body = nullptr;
    Stmt* loop = nullptr;
    Stmt* body = nullptr;
    ForInitializer initializer{};
    SemType* i32 = nullptr;
    TypeNode* i32_syntax = nullptr;
    SemSymbol local{};
    const bool built = fixture_init(&f, MachineType::Void)
        && make_i32(&f, "0", &initial)
        && make_bool(&f, true, &condition)
        && (i32 = primitive(&f, PrimitiveType::I32)) != nullptr
        && make_primitive_type(&f.arena, SourceLocation{1,1,0},
            PrimitiveType::I32, &i32_syntax)
        && make_for_initializer_variable(VariableKind::Let, "index", i32_syntax,
            initial, &initializer)
        && make_block_stmt(&f.arena, SourceLocation{1,1,0}, nullptr, 0U,
            &loop_body)
        && make_c_style_for_stmt(&f.arena, SourceLocation{1,1,0},
            &initializer, condition, nullptr, loop_body, &loop)
        && make_block_stmt(&f.arena, SourceLocation{1,1,0}, &loop, 1U, &body);
    local.name = "index";
    local.kind = SemSymbolKind::LocalVariable;
    local.type = i32;
    local.mutable_value = true;
    if (built) {
        f.resolved_locals[0].statement = loop;
        f.resolved_locals[0].symbol = &local;
        f.resolution.local_count = 1U;
    }
    const bool selected = built
        && instruction_selection_select_function_body(&f.statements, body,
            MachineType::Void);
    check(selected && f.function->stack_object_count == 1U && verify(&f),
        "C-style loop variable initializer receives stack storage");
    fixture_destroy(&f);
}

static void test_nested_loops_keep_nearest_break_target() {
    Fixture f{};
    Expr* outer_condition = nullptr;
    Expr* inner_condition = nullptr;
    Stmt* break_stmt = nullptr;
    Stmt* inner_body = nullptr;
    Stmt* inner_loop = nullptr;
    Stmt* outer_body = nullptr;
    Stmt* outer_loop = nullptr;
    Stmt* body = nullptr;
    const bool built = fixture_init(&f, MachineType::Void)
        && make_bool(&f, true, &outer_condition)
        && make_bool(&f, true, &inner_condition)
        && make_break_stmt(&f.arena, SourceLocation{1,1,0}, &break_stmt)
        && make_block_stmt(&f.arena, SourceLocation{1,1,0}, &break_stmt, 1U,
            &inner_body)
        && make_condition_for_stmt(&f.arena, SourceLocation{1,1,0},
            inner_condition, inner_body, &inner_loop)
        && make_block_stmt(&f.arena, SourceLocation{1,1,0}, &inner_loop, 1U,
            &outer_body)
        && make_condition_for_stmt(&f.arena, SourceLocation{1,1,0},
            outer_condition, outer_body, &outer_loop)
        && make_block_stmt(&f.arena, SourceLocation{1,1,0}, &outer_loop, 1U,
            &body);
    const bool selected = built
        && instruction_selection_select_function_body(&f.statements, body,
            MachineType::Void);
    check(selected && verify(&f),
        "nested loops preserve innermost break target and valid CFG");
    fixture_destroy(&f);
}

static void test_return_value_terminates_block() {
    Fixture f{};
    Expr* value = nullptr;
    Stmt* ret = nullptr;
    Stmt* body = nullptr;
    const bool built = fixture_init(&f, MachineType::I32)
        && make_i32(&f, "42", &value)
        && make_return_stmt(&f.arena, SourceLocation{1,1,0}, value, &ret)
        && make_block_stmt(&f.arena, SourceLocation{1,1,0}, &ret, 1U, &body);
    const bool selected = built
        && instruction_selection_select_function_body(&f.statements, body,
            MachineType::I32);
    const MachineBasicBlock* entry = f.function == nullptr ? nullptr
        : machine_function_get_block(f.function, f.function->entry_block_id);
    check(selected && entry != nullptr && entry->terminator != nullptr
        && entry->terminator->opcode == MachineOpcode::RETURN
        && entry->terminator->operand_count == 1U && verify(&f),
        "return expression lowers to RETURN terminator carrying its value");
    fixture_destroy(&f);
}


static void test_if_both_arms_return_completes_nonvoid_function() {
    Fixture f{};
    Expr* condition = nullptr;
    Expr* then_value = nullptr;
    Expr* else_value = nullptr;
    Stmt* then_return = nullptr;
    Stmt* else_return = nullptr;
    Stmt* if_stmt = nullptr;
    Stmt* body = nullptr;
    const bool built = fixture_init(&f, MachineType::I32)
        && make_bool(&f, true, &condition)
        && make_i32(&f, "11", &then_value)
        && make_i32(&f, "22", &else_value)
        && make_return_stmt(&f.arena, SourceLocation{1,1,0},
            then_value, &then_return)
        && make_return_stmt(&f.arena, SourceLocation{1,1,0},
            else_value, &else_return)
        && make_if_stmt(&f.arena, SourceLocation{1,1,0}, condition,
            then_return, else_return, &if_stmt)
        && make_block_stmt(&f.arena, SourceLocation{1,1,0}, &if_stmt, 1U, &body);
    const bool selected = built
        && instruction_selection_select_function_body(&f.statements, body,
            MachineType::I32);
    check(selected && verify(&f),
        "non-void function with returns in both if arms has no fallthrough");
    fixture_destroy(&f);
}

static void test_void_function_gets_implicit_return() {
    Fixture f{};
    Stmt* body = nullptr;
    const bool built = fixture_init(&f, MachineType::Void)
        && make_block_stmt(&f.arena, SourceLocation{1,1,0}, nullptr, 0U, &body);
    const bool selected = built
        && instruction_selection_select_function_body(&f.statements, body,
            MachineType::Void);
    const MachineBasicBlock* entry = f.function == nullptr ? nullptr
        : machine_function_get_block(f.function, f.function->entry_block_id);
    check(selected && entry != nullptr && entry->terminator != nullptr
        && entry->terminator->opcode == MachineOpcode::RETURN
        && entry->terminator->operand_count == 0U && verify(&f),
        "void function fallthrough receives an implicit RETURN");
    fixture_destroy(&f);
}

static void test_break_outside_loop_rejected() {
    Fixture f{};
    Stmt* break_stmt = nullptr;
    const bool built = fixture_init(&f, MachineType::Void)
        && make_break_stmt(&f.arena, SourceLocation{1,1,0}, &break_stmt);
    const bool selected = built
        && instruction_selection_select_statement(&f.statements, break_stmt);
    const auto* error = instruction_selection_statement_error(&f.statements);
    check(!selected && error != nullptr
        && error->kind == InstructionSelectionStatementErrorKind::InvalidLoopContext,
        "break outside loop is rejected by instruction selection");
    fixture_destroy(&f);
}

int main() {
    test_if_else_builds_cfg();
    test_if_without_else_builds_false_edge_to_merge();
    test_condition_loop_and_break();
    test_c_style_loop_continue_targets_update();
    test_c_style_loop_variable_initializer_gets_stack_storage();
    test_nested_loops_keep_nearest_break_target();
    test_return_value_terminates_block();
    test_if_both_arms_return_completes_nonvoid_function();
    test_void_function_gets_implicit_return();
    test_break_outside_loop_rejected();
    std::printf("\n%d/%d tests passed\n", tests_run - failures, tests_run);
    return failures == 0 ? 0 : 1;
}
