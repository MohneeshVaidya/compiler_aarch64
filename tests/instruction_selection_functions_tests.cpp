#include "instruction_selection_functions.hpp"
#include "instruction_selection_calls.hpp"

#include "arena.hpp"
#include "ast.hpp"
#include "sema_expressions.hpp"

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
    std::fflush(stdout);
}

struct Fixture {
    Arena arena{};
    MachineModule module{};
    InstructionSelectionContext selection{};
    InstructionSelectionExpressionContext expressions{};
    InstructionSelectionMemoryContext memory{};
    InstructionSelectionStatementContext statements{};
    InstructionSelectionFunctionContext functions{};
    SemTypeContext types{};
    SemStructContext structures{};
    SemSymbolTable symbols{};
    SemDeclarationContext declarations{};
    SemResolutionContext resolution{};
    SemExpressionContext semantic{};
    SemExpressionTypeEntry entries[64]{};
    std::size_t entry_count = 0U;
};

static bool fixture_init(Fixture* f) {
    if (!arena_init(&f->arena)
        || !machine_module_init(&f->module, &f->arena)
        || !instruction_selection_init(&f->selection, &f->arena, &f->module)
        || !sema_type_context_init(&f->types, &f->arena)
        || !sema_struct_context_init(&f->structures, &f->types)
        || !sema_symbols_init(&f->symbols, &f->arena)
        || !sema_declarations_init(&f->declarations, &f->arena,
            &f->types, &f->structures, &f->symbols)
        || !sema_resolution_init(&f->resolution, &f->arena, &f->declarations)
        || !sema_expression_context_init(&f->semantic, &f->arena,
            &f->declarations, &f->resolution)) return false;
    f->semantic.entries = f->entries;
    f->semantic.entry_count = 0U;
    f->semantic.entry_capacity = 64U;
    return instruction_selection_expression_init(&f->expressions, &f->arena,
            &f->selection, &f->semantic)
        && instruction_selection_memory_init(&f->memory, &f->arena,
            &f->expressions)
        && instruction_selection_statement_init(&f->statements, &f->arena,
            &f->memory)
        && instruction_selection_function_init(&f->functions, &f->arena,
            &f->statements);
}

static void fixture_destroy(Fixture* f) { arena_destroy(&f->arena); }


static bool make_single_statement_block(
    Fixture* f,
    Stmt* statement,
    Stmt** result
) {
    void* memory = nullptr;
    if (!arena_allocate(&f->arena, sizeof(Stmt*), alignof(Stmt*), &memory)) {
        return false;
    }
    auto** statements = static_cast<Stmt**>(memory);
    statements[0] = statement;
    return make_block_stmt(&f->arena, SourceLocation{1,1,0},
        statements, 1U, result);
}

static bool make_one_argument_call(
    Fixture* f,
    Expr* callee,
    Expr* argument,
    Expr** result
) {
    void* memory = nullptr;
    if (!arena_allocate(&f->arena, sizeof(Expr*), alignof(Expr*), &memory)) {
        return false;
    }
    auto** arguments = static_cast<Expr**>(memory);
    arguments[0] = argument;
    return make_call_expr(&f->arena, SourceLocation{1,1,0},
        callee, arguments, 1U, result);
}

static bool make_program_with_declarations(
    Fixture* f,
    Decl* first,
    Decl* second,
    std::size_t count,
    Program* result
) {
    void* memory = nullptr;
    if (!arena_allocate_array(&f->arena, count, sizeof(Decl*),
            alignof(Decl*), &memory)) return false;
    auto** declarations = static_cast<Decl**>(memory);
    if (count > 0U) declarations[0] = first;
    if (count > 1U) declarations[1] = second;
    return make_program(declarations, count, result);
}

static bool build_direct_call_program(Fixture* f, Program* program) {
    TypeNode* i32_type = nullptr;
    Parameter* parameter = nullptr;
    Decl* callee_decl = nullptr;
    Decl* caller_decl = nullptr;
    Expr* callee_identifier = nullptr;
    Expr* argument = nullptr;
    Expr* call = nullptr;
    Expr* return_parameter = nullptr;
    Stmt* callee_return = nullptr;
    Stmt* callee_body = nullptr;
    Stmt* caller_return = nullptr;
    Stmt* caller_body = nullptr;

    void* parameter_memory = nullptr;
    if (!arena_allocate(&f->arena, sizeof(Parameter), alignof(Parameter),
            &parameter_memory)) return false;
    parameter = static_cast<Parameter*>(parameter_memory);
    if (!make_primitive_type(&f->arena, SourceLocation{1,1,0},
            PrimitiveType::I32, &i32_type)
        || !make_parameter("value", i32_type, SourceLocation{1,1,0}, parameter)
        || !make_identifier_expr(&f->arena, SourceLocation{1,1,0},
            "value", &return_parameter)
        || !make_return_stmt(&f->arena, SourceLocation{1,1,0},
            return_parameter, &callee_return)
        || !make_single_statement_block(f, callee_return, &callee_body)
        || !make_function_decl(&f->arena, SourceLocation{1,1,0},
            "identity", parameter, 1U, i32_type, callee_body, &callee_decl)
        || !make_identifier_expr(&f->arena, SourceLocation{1,1,0},
            "identity", &callee_identifier)
        || !make_integer_literal_expr(&f->arena, SourceLocation{1,1,0},
            "73", &argument)) return false;
    if (!make_one_argument_call(f, callee_identifier, argument, &call)
        || !make_return_stmt(&f->arena, SourceLocation{1,1,0}, call,
            &caller_return)
        || !make_single_statement_block(f, caller_return, &caller_body)
        || !make_function_decl(&f->arena, SourceLocation{1,1,0},
            "caller", nullptr, 0U, i32_type, caller_body, &caller_decl)) return false;

    // Deliberately put the caller before the callee to exercise predeclaration.
    return make_program_with_declarations(
        f, caller_decl, callee_decl, 2U, program);
}

static bool run_semantics(Fixture* f, Program* program) {
    SemDeclarationError declaration_error{};
    if (!sema_register_program(&f->declarations, program, &declaration_error)) {
        std::printf("DECLARATION ERROR: %.*s\n",
            static_cast<int>(declaration_error.message.size()),
            declaration_error.message.data());
        return false;
    }
    SemResolutionError resolution_error{};
    if (!sema_resolve_program(&f->resolution, program, &resolution_error)) {
        std::printf("RESOLUTION ERROR: %.*s\n",
            static_cast<int>(resolution_error.message.size()),
            resolution_error.message.data());
        return false;
    }
    SemExpressionError expression_error{};
    if (!sema_type_program_expressions(&f->semantic, program, &expression_error)) {
        std::printf("EXPRESSION ERROR: %.*s\n",
            static_cast<int>(expression_error.message.size()),
            expression_error.message.data());
        return false;
    }
    return true;
}

static bool verify_module(Fixture* f) {
    MachineIRError error{};
    const bool valid = machine_verify_module(&f->module, &error);
    if (!valid) std::printf("MACHINE VERIFY: %.*s\n",
        static_cast<int>(error.message.size()), error.message.data());
    return valid;
}

static void test_forward_direct_call_and_parameter_binding() {
    Fixture f{};
    Program program{};
    const bool initialized = fixture_init(&f);
    const bool ast_built = initialized && build_direct_call_program(&f, &program);
    const bool semantic_ok = ast_built && run_semantics(&f, &program);
    const bool built = semantic_ok;
    const bool prepared = built
        && instruction_selection_prepare_functions(&f.functions, &program);
    const bool selected = prepared
        && instruction_selection_select_program_functions(&f.functions, &program);
    MachineFunction* caller = nullptr;
    MachineFunction* identity = nullptr;
    if (selected) {
        for (std::size_t i = 0U; i < f.module.function_count; ++i) {
            if (f.module.functions[i]->name == "caller") caller = f.module.functions[i];
            if (f.module.functions[i]->name == "identity") identity = f.module.functions[i];
        }
    }
    bool has_direct_call = false;
    if (caller != nullptr && caller->basic_block_count != 0U) {
        const MachineBasicBlock* block = caller->basic_blocks[0];
        for (std::size_t i = 0U; i < block->instruction_count; ++i) {
            const MachineInstruction& instruction = block->instructions[i];
            if (instruction.opcode == MachineOpcode::BL
                && instruction.call_info != nullptr
                && instruction.call_info->argument_count == 1U
                && instruction.call_info->has_result) {
                has_direct_call = true;
            }
        }
    }
    check(selected && identity != nullptr && caller != nullptr
        && has_direct_call && verify_module(&f),
        "forward direct call lowers with signature, argument, and result metadata");
    fixture_destroy(&f);
}

static bool build_indirect_call_program(Fixture* f, Program* program) {
    TypeNode* i32_type = nullptr;
    TypeNode** function_parameter_types = nullptr;
    TypeNode* function_type = nullptr;
    TypeNode* function_pointer_type = nullptr;
    Parameter* parameter = nullptr;
    Decl* invoke_decl = nullptr;
    Expr* fp_identifier = nullptr;
    Expr* argument = nullptr;
    Expr* call = nullptr;
    Stmt* ret = nullptr;
    Stmt* body = nullptr;
    void* type_array_memory = nullptr;
    void* parameter_memory = nullptr;
    if (!arena_allocate_array(&f->arena, 1U, sizeof(TypeNode*),
            alignof(TypeNode*), &type_array_memory)
        || !arena_allocate(&f->arena, sizeof(Parameter), alignof(Parameter),
            &parameter_memory)
        || !make_primitive_type(&f->arena, SourceLocation{1,1,0},
            PrimitiveType::I32, &i32_type)) return false;
    function_parameter_types = static_cast<TypeNode**>(type_array_memory);
    parameter = static_cast<Parameter*>(parameter_memory);
    function_parameter_types[0] = i32_type;
    if (!make_function_type(&f->arena, SourceLocation{1,1,0},
            function_parameter_types, 1U, i32_type, &function_type)
        || !make_pointer_type(&f->arena, SourceLocation{1,1,0},
            function_type, &function_pointer_type)
        || !make_parameter("fp", function_pointer_type,
            SourceLocation{1,1,0}, parameter)
        || !make_identifier_expr(&f->arena, SourceLocation{1,1,0},
            "fp", &fp_identifier)
        || !make_integer_literal_expr(&f->arena, SourceLocation{1,1,0},
            "9", &argument)) return false;
    if (!make_one_argument_call(f, fp_identifier, argument, &call)
        || !make_return_stmt(&f->arena, SourceLocation{1,1,0}, call, &ret)
        || !make_single_statement_block(f, ret, &body)
        || !make_function_decl(&f->arena, SourceLocation{1,1,0},
            "invoke", parameter, 1U, i32_type, body, &invoke_decl)) return false;
    return make_program_with_declarations(f, invoke_decl, nullptr, 1U, program);
}

static void test_indirect_function_pointer_call() {
    Fixture f{};
    Program program{};
    const bool built = fixture_init(&f)
        && build_indirect_call_program(&f, &program)
        && run_semantics(&f, &program);
    const bool prepared = built
        && instruction_selection_prepare_functions(&f.functions, &program);
    const bool selected = prepared
        && instruction_selection_select_program_functions(&f.functions, &program);
    bool has_indirect_call = false;
    if (selected && f.module.function_count == 1U) {
        const MachineFunction* function = f.module.functions[0];
        for (std::size_t b = 0U; b < function->basic_block_count; ++b) {
            const MachineBasicBlock* block = function->basic_blocks[b];
            for (std::size_t i = 0U; i < block->instruction_count; ++i) {
                const MachineInstruction& instruction = block->instructions[i];
                if (instruction.opcode == MachineOpcode::BLR
                    && instruction.call_info != nullptr
                    && instruction.call_info->is_indirect
                    && instruction.call_info->argument_count == 1U) {
                    has_indirect_call = true;
                }
            }
        }
    }
    check(selected && has_indirect_call && verify_module(&f),
        "function-pointer call lowers through BLR with call metadata");
    fixture_destroy(&f);
}


static void test_void_function_call_has_no_result_register() {
    Fixture f{};
    TypeNode* void_type = nullptr;
    Decl* callee_decl = nullptr;
    Decl* caller_decl = nullptr;
    Expr* callee_identifier = nullptr;
    Expr* call = nullptr;
    Stmt* expression_statement = nullptr;
    Stmt* caller_body = nullptr;
    Stmt* callee_body = nullptr;
    Program program{};
    if (!fixture_init(&f)
        || !make_primitive_type(&f.arena, SourceLocation{1,1,0},
            PrimitiveType::Void, &void_type)
        || !make_block_stmt(&f.arena, SourceLocation{1,1,0},
            nullptr, 0U, &callee_body)
        || !make_function_decl(&f.arena, SourceLocation{1,1,0},
            "notify", nullptr, 0U, void_type, callee_body, &callee_decl)
        || !make_identifier_expr(&f.arena, SourceLocation{1,1,0},
            "notify", &callee_identifier)
        || !make_call_expr(&f.arena, SourceLocation{1,1,0},
            callee_identifier, nullptr, 0U, &call)
        || !make_expression_stmt(&f.arena, SourceLocation{1,1,0},
            call, &expression_statement)
        || !make_single_statement_block(&f, expression_statement, &caller_body)
        || !make_function_decl(&f.arena, SourceLocation{1,1,0},
            "notify_caller", nullptr, 0U, void_type, caller_body, &caller_decl)
        || !make_program_with_declarations(
            &f, caller_decl, callee_decl, 2U, &program)
        || !run_semantics(&f, &program)
        || !instruction_selection_prepare_functions(&f.functions, &program)
        || !instruction_selection_select_program_functions(&f.functions, &program)) {
        check(false, "void function call is selected without a result register");
        fixture_destroy(&f);
        return;
    }
    MachineFunction* caller = nullptr;
    for (std::size_t i = 0U; i < f.module.function_count; ++i) {
        if (f.module.functions[i]->name == "notify_caller") {
            caller = f.module.functions[i];
        }
    }
    bool found_void_call = false;
    if (caller != nullptr && caller->basic_block_count != 0U) {
        const MachineBasicBlock* block = caller->basic_blocks[0];
        for (std::size_t i = 0U; i < block->instruction_count; ++i) {
            const MachineInstruction& instruction = block->instructions[i];
            if (instruction.opcode == MachineOpcode::BL
                && instruction.call_info != nullptr
                && instruction.call_info->return_type == MachineType::Void
                && !instruction.call_info->has_result) {
                found_void_call = true;
            }
        }
    }
    check(found_void_call && verify_module(&f),
        "void function call is selected without a result register");
    fixture_destroy(&f);
}


static void test_global_scalar_storage_and_function_binding() {
    Fixture f{};
    Program program{};
    TypeNode* i32_type = nullptr;
    Expr* initial_left = nullptr;
    Expr* initial_right = nullptr;
    Expr* initial_value = nullptr;
    VariableDeclData global_data{};
    Decl* global_decl = nullptr;
    Expr* global_identifier = nullptr;
    Stmt* ret = nullptr;
    Stmt* body = nullptr;
    Decl* main_decl = nullptr;
    if (!fixture_init(&f)
        || !make_primitive_type(&f.arena, SourceLocation{1,1,0},
            PrimitiveType::I32, &i32_type)
        || !make_integer_literal_expr(&f.arena, SourceLocation{1,1,0},
            "20", &initial_left)
        || !make_integer_literal_expr(&f.arena, SourceLocation{1,1,0},
            "22", &initial_right)
        || !make_binary_expr(&f.arena, SourceLocation{1,1,0},
            TokenKind::Plus, initial_left, initial_right, &initial_value)
        || !make_variable_decl_data(VariableKind::Let, "counter",
            i32_type, initial_value, &global_data)
        || !make_variable_decl(&f.arena, SourceLocation{1,1,0},
            &global_data, &global_decl)
        || !make_identifier_expr(&f.arena, SourceLocation{1,1,0},
            "counter", &global_identifier)
        || !make_return_stmt(&f.arena, SourceLocation{1,1,0},
            global_identifier, &ret)
        || !make_single_statement_block(&f, ret, &body)
        || !make_function_decl(&f.arena, SourceLocation{1,1,0},
            "main", nullptr, 0U, i32_type, body, &main_decl)
        || !make_program_with_declarations(
            &f, global_decl, main_decl, 2U, &program)
        || !run_semantics(&f, &program)
        || !instruction_selection_prepare_functions(&f.functions, &program)
        || !instruction_selection_select_program_functions(&f.functions, &program)) {
        check(false, "global scalar is emitted and bound for function access");
        fixture_destroy(&f);
        return;
    }

    bool found_global = f.module.global_count == 1U
        && f.module.globals[0].name == "counter"
        && f.module.globals[0].type == MachineType::I32
        && f.module.globals[0].size == 4U
        && f.module.globals[0].alignment == 4U
        && f.module.globals[0].initial_value == 42U
        && !f.module.globals[0].zero_initialized;
    MachineFunction* main_function = nullptr;
    for (std::size_t i = 0U; i < f.module.function_count; ++i) {
        if (f.module.functions[i]->name == "main") main_function = f.module.functions[i];
    }
    bool found_global_address = false;
    if (main_function != nullptr && main_function->basic_block_count != 0U) {
        const MachineBasicBlock* block = main_function->basic_blocks[0];
        for (std::size_t i = 0U; i < block->instruction_count; ++i) {
            const MachineInstruction& instruction = block->instructions[i];
            if (instruction.opcode == MachineOpcode::LEA
                && instruction.operand_count == 3U
                && instruction.operands[1].kind == MachineOperandKind::Symbol
                && instruction.operands[1].data.symbol == "counter") {
                found_global_address = true;
            }
        }
    }
    check(found_global && found_global_address && verify_module(&f),
        "global scalar is emitted and bound for function access");
    fixture_destroy(&f);
}

static void test_uninitialized_global_is_zero_initialized() {
    Fixture f{};
    Program program{};
    TypeNode* u64_type = nullptr;
    VariableDeclData global_data{};
    Decl* global_decl = nullptr;
    Stmt* body = nullptr;
    Decl* main_decl = nullptr;
    TypeNode* void_type = nullptr;
    if (!fixture_init(&f)
        || !make_primitive_type(&f.arena, SourceLocation{1,1,0},
            PrimitiveType::U64, &u64_type)
        || !make_variable_decl_data(VariableKind::Let, "counter",
            u64_type, nullptr, &global_data)
        || !make_variable_decl(&f.arena, SourceLocation{1,1,0},
            &global_data, &global_decl)
        || !make_primitive_type(&f.arena, SourceLocation{1,1,0},
            PrimitiveType::Void, &void_type)
        || !make_block_stmt(&f.arena, SourceLocation{1,1,0},
            nullptr, 0U, &body)
        || !make_function_decl(&f.arena, SourceLocation{1,1,0},
            "main", nullptr, 0U, void_type, body, &main_decl)
        || !make_program_with_declarations(
            &f, global_decl, main_decl, 2U, &program)
        || !run_semantics(&f, &program)
        || !instruction_selection_prepare_functions(&f.functions, &program)
        || !instruction_selection_select_program_functions(&f.functions, &program)) {
        check(false, "uninitialized scalar global receives zero-initialized storage");
        fixture_destroy(&f);
        return;
    }
    const bool valid = f.module.global_count == 1U
        && f.module.globals[0].type == MachineType::U64
        && f.module.globals[0].size == 8U
        && f.module.globals[0].zero_initialized
        && f.module.globals[0].initial_value == 0U
        && verify_module(&f);
    check(valid, "uninitialized scalar global receives zero-initialized storage");
    fixture_destroy(&f);
}


static void test_uninitialized_global_structure_is_zero_initialized() {
    Fixture f{};
    Program program{};
    TypeNode* i32_type = nullptr;
    TypeNode* named_type = nullptr;
    TypeNode* void_type = nullptr;
    FieldDecl* fields = nullptr;
    Decl* structure_decl = nullptr;
    VariableDeclData global_data{};
    Decl* global_decl = nullptr;
    Stmt* body = nullptr;
    Decl* main_decl = nullptr;
    Decl** declarations = nullptr;
    void* field_memory = nullptr;
    void* declaration_memory = nullptr;
    if (!fixture_init(&f)
        || !arena_allocate(&f.arena, sizeof(FieldDecl), alignof(FieldDecl),
            &field_memory)
        || !arena_allocate_array(&f.arena, 3U, sizeof(Decl*),
            alignof(Decl*), &declaration_memory)
        || !make_primitive_type(&f.arena, SourceLocation{1,1,0},
            PrimitiveType::I32, &i32_type)) {
        check(false, "uninitialized structure global receives aggregate zero storage");
        fixture_destroy(&f);
        return;
    }
    fields = static_cast<FieldDecl*>(field_memory);
    declarations = static_cast<Decl**>(declaration_memory);
    const bool built =
        make_field_decl("x", i32_type, SourceLocation{1,1,0}, &fields[0])
        && make_struct_decl(&f.arena, SourceLocation{1,1,0},
            "Pair", fields, 1U, &structure_decl)
        && make_named_type(&f.arena, SourceLocation{1,1,0},
            "Pair", &named_type)
        && make_variable_decl_data(VariableKind::Let, "global_pair",
            named_type, nullptr, &global_data)
        && make_variable_decl(&f.arena, SourceLocation{1,1,0},
            &global_data, &global_decl)
        && make_primitive_type(&f.arena, SourceLocation{1,1,0},
            PrimitiveType::Void, &void_type)
        && make_block_stmt(&f.arena, SourceLocation{1,1,0},
            nullptr, 0U, &body)
        && make_function_decl(&f.arena, SourceLocation{1,1,0},
            "main", nullptr, 0U, void_type, body, &main_decl);
    if (!built) {
        check(false, "uninitialized structure global receives aggregate zero storage");
        fixture_destroy(&f);
        return;
    }
    declarations[0] = structure_decl;
    declarations[1] = global_decl;
    declarations[2] = main_decl;
    const bool selected = make_program(declarations, 3U, &program)
        && run_semantics(&f, &program)
        && instruction_selection_prepare_functions(&f.functions, &program)
        && instruction_selection_select_program_functions(&f.functions, &program);
    const bool valid = selected && f.module.global_count == 1U
        && f.module.globals[0].name == "global_pair"
        && f.module.globals[0].type == MachineType::Void
        && f.module.globals[0].is_aggregate
        && f.module.globals[0].size == 4U
        && f.module.globals[0].alignment == 4U
        && f.module.globals[0].zero_initialized
        && verify_module(&f);
    check(valid, "uninitialized structure global receives aggregate zero storage");
    fixture_destroy(&f);
}

int main() {
    test_forward_direct_call_and_parameter_binding();
    test_indirect_function_pointer_call();
    test_void_function_call_has_no_result_register();
    test_global_scalar_storage_and_function_binding();
    test_uninitialized_global_is_zero_initialized();
    test_uninitialized_global_structure_is_zero_initialized();
    std::printf("\n%d/%d tests passed\n", tests_run - failures, tests_run);
    return failures == 0 ? 0 : 1;
}
