#include "instruction_selection_control_flow.hpp"

#include "arena.hpp"
#include "ast.hpp"
#include "sema_resolution.hpp"
#include "sema_symbols.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <charconv>
#include <cstring>

namespace {

void set_error(
    InstructionSelectionStatementContext* context,
    InstructionSelectionStatementErrorKind kind,
    SourceLocation location,
    std::string_view message
) {
    if (context == nullptr
        || context->error.kind != InstructionSelectionStatementErrorKind::None) {
        return;
    }
    context->error.kind = kind;
    context->error.location = location;
    context->error.message = message;
}

bool grow_loop_stack(InstructionSelectionStatementContext* context) {
    if (context->loop_count < context->loop_capacity) return true;
    const std::size_t capacity = context->loop_capacity == 0U
        ? 4U : context->loop_capacity * 2U;
    if (capacity < context->loop_capacity
        || capacity > (std::numeric_limits<std::size_t>::max)()
            / sizeof(InstructionSelectionLoopTarget)) {
        set_error(context, InstructionSelectionStatementErrorKind::AllocationFailure,
            SourceLocation{}, "loop-target stack capacity overflow");
        return false;
    }
    void* storage = nullptr;
    if (!arena_allocate_array(context->arena, capacity,
            sizeof(InstructionSelectionLoopTarget),
            alignof(InstructionSelectionLoopTarget), &storage)) {
        set_error(context, InstructionSelectionStatementErrorKind::AllocationFailure,
            SourceLocation{}, "unable to grow loop-target stack");
        return false;
    }
    auto* entries = static_cast<InstructionSelectionLoopTarget*>(storage);
    for (std::size_t i = 0U; i < context->loop_count; ++i) {
        entries[i] = context->loops[i];
    }
    context->loops = entries;
    context->loop_capacity = capacity;
    return true;
}

bool push_loop(
    InstructionSelectionStatementContext* context,
    std::uint32_t break_id,
    std::uint32_t continue_id
) {
    if (!grow_loop_stack(context)) return false;
    context->loops[context->loop_count++] =
        InstructionSelectionLoopTarget{break_id, continue_id};
    return true;
}

void pop_loop(InstructionSelectionStatementContext* context) {
    if (context != nullptr && context->loop_count > 0U) --context->loop_count;
}

bool block_is_terminated(const InstructionSelectionStatementContext* context) {
    return context == nullptr || context->expressions == nullptr
        || context->expressions->selection == nullptr
        || context->expressions->selection->current_block == nullptr
        || context->expressions->selection->current_block->terminator != nullptr;
}

bool create_block(
    InstructionSelectionStatementContext* context,
    std::string_view name,
    MachineBasicBlock** result,
    SourceLocation location
) {
    MachineFunction* function =
        context->expressions->selection->current_function;
    if (function == nullptr) {
        set_error(context, InstructionSelectionStatementErrorKind::NoActiveFunction,
            location, "cannot create a block without an active function");
        return false;
    }
    char suffix[24]{};
    const auto converted = std::to_chars(suffix, suffix + sizeof(suffix),
        function->basic_block_count);
    if (converted.ec != std::errc{}) {
        set_error(context, InstructionSelectionStatementErrorKind::AllocationFailure,
            location, "unable to form unique basic-block name");
        return false;
    }
    const std::size_t suffix_size =
        static_cast<std::size_t>(converted.ptr - suffix);
    const std::size_t total_size = name.size() + 1U + suffix_size;
    void* storage = nullptr;
    if (!arena_allocate(context->arena, total_size, alignof(char), &storage)) {
        set_error(context, InstructionSelectionStatementErrorKind::AllocationFailure,
            location, "unable to allocate unique basic-block name");
        return false;
    }
    char* unique_name = static_cast<char*>(storage);
    std::memcpy(unique_name, name.data(), name.size());
    unique_name[name.size()] = '.';
    std::memcpy(unique_name + name.size() + 1U, suffix, suffix_size);
    const std::string_view stable_name(unique_name, total_size);
    if (!instruction_selection_create_block(context->expressions->selection,
            stable_name, result)) {
        set_error(context, InstructionSelectionStatementErrorKind::MachineIRFailure,
            location, "unable to create control-flow basic block");
        return false;
    }
    return true;
}

bool set_insert(
    InstructionSelectionStatementContext* context,
    MachineBasicBlock* block,
    SourceLocation location
) {
    if (!instruction_selection_set_insert_point(
            context->expressions->selection, block)) {
        set_error(context, InstructionSelectionStatementErrorKind::MachineIRFailure,
            location, "unable to select control-flow insertion block");
        return false;
    }
    return true;
}

bool branch(
    InstructionSelectionStatementContext* context,
    MachineBasicBlock* target,
    SourceLocation location
) {
    const MachineOperand operands[] = {machine_operand_block(target->id)};
    if (!instruction_selection_terminate(context->expressions->selection,
            MachineOpcode::B, operands, 1U)
        || !instruction_selection_add_successor(
            context->expressions->selection, target->id)) {
        set_error(context, InstructionSelectionStatementErrorKind::MachineIRFailure,
            location, "unable to emit unconditional control-flow branch");
        return false;
    }
    return true;
}

bool conditional_branch(
    InstructionSelectionStatementContext* context,
    std::uint32_t condition,
    MachineBasicBlock* false_block,
    MachineBasicBlock* true_block,
    SourceLocation location
) {
    const MachineOperand operands[] = {
        machine_operand_vreg(condition),
        machine_operand_block(false_block->id)
    };
    if (!instruction_selection_terminate(context->expressions->selection,
            MachineOpcode::CBZ, operands, 2U)
        || !instruction_selection_add_successor(
            context->expressions->selection, false_block->id)
        || !instruction_selection_add_successor(
            context->expressions->selection, true_block->id)) {
        set_error(context, InstructionSelectionStatementErrorKind::MachineIRFailure,
            location, "unable to emit conditional control-flow branch");
        return false;
    }
    return true;
}

bool select_expression_value(
    InstructionSelectionStatementContext* context,
    const Expr* expression,
    std::uint32_t* result
) {
    if (expression == nullptr) {
        set_error(context, InstructionSelectionStatementErrorKind::InvalidArgument,
            SourceLocation{}, "required statement expression is missing");
        return false;
    }
    if (!instruction_selection_select_expression(
            context->expressions, expression, result)) {
        set_error(context, InstructionSelectionStatementErrorKind::MachineIRFailure,
            expression->location, "unable to select statement expression");
        return false;
    }
    return true;
}

bool select_condition(
    InstructionSelectionStatementContext* context,
    const Expr* expression,
    std::uint32_t* result
) {
    if (!select_expression_value(context, expression, result)) return false;
    MachineVirtualRegister* value = machine_function_get_virtual_register(
        context->expressions->selection->current_function, *result);
    if (value == nullptr || value->type != MachineType::Bool) {
        set_error(context, InstructionSelectionStatementErrorKind::InvalidCondition,
            expression->location, "control-flow condition did not lower to bool");
        return false;
    }
    return true;
}

bool select_statement_internal(
    InstructionSelectionStatementContext* context,
    const Stmt* statement
);

bool select_if(
    InstructionSelectionStatementContext* context,
    const Stmt* statement
) {
    const IfStmtData& data = statement->data.if_statement;
    std::uint32_t condition = 0U;
    if (!select_condition(context, data.condition, &condition)) return false;

    MachineBasicBlock* then_block = nullptr;
    MachineBasicBlock* else_block = nullptr;
    MachineBasicBlock* merge_block = nullptr;
    if (!create_block(context, "if.then", &then_block, statement->location)
        || !create_block(context, "if.else", &else_block, statement->location)
        || !create_block(context, "if.merge", &merge_block, statement->location)
        || !conditional_branch(context, condition, else_block, then_block,
            statement->location)) {
        return false;
    }

    if (!set_insert(context, then_block, statement->location)
        || !select_statement_internal(context, data.then_branch)) return false;
    const bool then_terminated = block_is_terminated(context);
    if (!then_terminated && !branch(context, merge_block, statement->location)) {
        return false;
    }

    if (!set_insert(context, else_block, statement->location)) return false;
    if (data.else_branch != nullptr
        && !select_statement_internal(context, data.else_branch)) return false;
    const bool else_terminated = block_is_terminated(context);
    if (!else_terminated && !branch(context, merge_block, statement->location)) {
        return false;
    }

    if (!set_insert(context, merge_block, statement->location)) return false;
    if (then_terminated && else_terminated) {
        // Both arms terminate. Keep the structurally required merge block unreachable.
        return branch(context, merge_block, statement->location);
    }
    return true;
}

bool select_condition_loop(
    InstructionSelectionStatementContext* context,
    const Stmt* statement
) {
    MachineBasicBlock* condition_block = nullptr;
    MachineBasicBlock* body_block = nullptr;
    MachineBasicBlock* exit_block = nullptr;
    if (!create_block(context, "for.condition", &condition_block, statement->location)
        || !create_block(context, "for.body", &body_block, statement->location)
        || !create_block(context, "for.exit", &exit_block, statement->location)
        || !branch(context, condition_block, statement->location)
        || !set_insert(context, condition_block, statement->location)) {
        return false;
    }

    std::uint32_t condition = 0U;
    if (!select_condition(context, statement->data.condition_for.condition,
            &condition)
        || !conditional_branch(context, condition, exit_block, body_block,
            statement->location)
        || !push_loop(context, exit_block->id, condition_block->id)
        || !set_insert(context, body_block, statement->location)) {
        return false;
    }

    const bool body_ok = select_statement_internal(
        context, statement->data.condition_for.body);
    pop_loop(context);
    if (!body_ok) return false;

    if (!block_is_terminated(context)
        && !branch(context, condition_block, statement->location)) return false;
    return set_insert(context, exit_block, statement->location);
}

bool select_variable_data(
    InstructionSelectionStatementContext* context,
    const SemSymbol* symbol,
    const VariableDeclData* declaration,
    SourceLocation location
) {
    if (symbol == nullptr || declaration == nullptr) {
        set_error(context, InstructionSelectionStatementErrorKind::MissingLocalSymbol,
            location, "local declaration has no resolved semantic symbol");
        return false;
    }
    std::uint32_t initial_value = 0U;
    const bool has_initializer = declaration->initializer != nullptr;
    if (has_initializer
        && !instruction_selection_select_expression(context->expressions,
            declaration->initializer, &initial_value)) {
        set_error(context, InstructionSelectionStatementErrorKind::MachineIRFailure,
            location, "unable to select local initializer");
        return false;
    }
    MachineFrameIndex frame{};
    if (!instruction_selection_memory_bind_stack_symbol(context->memory, symbol,
            has_initializer, initial_value, &frame)) {
        set_error(context, InstructionSelectionStatementErrorKind::MachineIRFailure,
            location, "unable to allocate and initialize local storage");
        return false;
    }
    return true;
}

bool select_c_style_loop(
    InstructionSelectionStatementContext* context,
    const Stmt* statement
) {
    const CStyleForStmtData& data = statement->data.c_style_for;
    if (data.initializer.kind == ForInitializerKind::Expression) {
        std::uint32_t ignored = 0U;
        if (!select_expression_value(context, data.initializer.data.expression, &ignored)) {
            return false;
        }
    } else if (data.initializer.kind == ForInitializerKind::VariableDeclaration) {
        const SemSymbol* symbol = sema_resolved_local(
            context->expressions->semantic->resolution, statement);
        if (!select_variable_data(context, symbol, &data.initializer.data.variable,
                statement->location)) return false;
    }

    MachineBasicBlock* condition_block = nullptr;
    MachineBasicBlock* body_block = nullptr;
    MachineBasicBlock* update_block = nullptr;
    MachineBasicBlock* exit_block = nullptr;
    if (!create_block(context, "for.condition", &condition_block, statement->location)
        || !create_block(context, "for.body", &body_block, statement->location)
        || !create_block(context, "for.update", &update_block, statement->location)
        || !create_block(context, "for.exit", &exit_block, statement->location)
        || !branch(context, condition_block, statement->location)
        || !set_insert(context, condition_block, statement->location)) {
        return false;
    }

    if (data.condition != nullptr) {
        std::uint32_t condition = 0U;
        if (!select_condition(context, data.condition, &condition)
            || !conditional_branch(context, condition, exit_block, body_block,
                statement->location)) return false;
    } else if (!branch(context, body_block, statement->location)) {
        return false;
    }

    if (!push_loop(context, exit_block->id, update_block->id)
        || !set_insert(context, body_block, statement->location)) return false;
    const bool body_ok = select_statement_internal(context, data.body);
    pop_loop(context);
    if (!body_ok) return false;
    if (!block_is_terminated(context)
        && !branch(context, update_block, statement->location)) return false;

    if (!set_insert(context, update_block, statement->location)) return false;
    if (data.update != nullptr) {
        std::uint32_t ignored = 0U;
        if (!instruction_selection_select_expression(
                context->expressions, data.update, &ignored)) {
            set_error(context, InstructionSelectionStatementErrorKind::MachineIRFailure,
                data.update->location, "unable to select C-style loop update");
            return false;
        }
    }
    if (!block_is_terminated(context)
        && !branch(context, condition_block, statement->location)) return false;
    return set_insert(context, exit_block, statement->location);
}

bool select_variable_declaration(
    InstructionSelectionStatementContext* context,
    const Stmt* statement
) {
    const SemSymbol* symbol = sema_resolved_local(
        context->expressions->semantic->resolution, statement);
    return select_variable_data(context, symbol,
        &statement->data.variable_declaration, statement->location);
}

bool select_statement_internal(
    InstructionSelectionStatementContext* context,
    const Stmt* statement
) {
    if (statement == nullptr) {
        set_error(context, InstructionSelectionStatementErrorKind::InvalidArgument,
            SourceLocation{}, "null statement in AST");
        return false;
    }
    if (block_is_terminated(context)) {
        // Statements after a terminator are unreachable and have no emitted code.
        return true;
    }
    switch (statement->kind) {
        case StmtKind::VariableDeclaration:
            return select_variable_declaration(context, statement);
        case StmtKind::Expression: {
            std::uint32_t ignored = 0U;
            if (!instruction_selection_select_expression(context->expressions,
                    statement->data.expression.expression, &ignored)) {
                set_error(context,
                    InstructionSelectionStatementErrorKind::MachineIRFailure,
                    statement->location, "unable to select expression statement");
                return false;
            }
            return true;
        }
        case StmtKind::Block:
            for (std::size_t i = 0U;
                i < statement->data.block.statement_count; ++i) {
                if (!select_statement_internal(context,
                        statement->data.block.statements[i])) return false;
            }
            return true;
        case StmtKind::If:
            return select_if(context, statement);
        case StmtKind::ForCondition:
            return select_condition_loop(context, statement);
        case StmtKind::ForCStyle:
            return select_c_style_loop(context, statement);
        case StmtKind::Break:
        case StmtKind::Continue: {
            if (context->loop_count == 0U) {
                set_error(context, InstructionSelectionStatementErrorKind::InvalidLoopContext,
                    statement->location, "break or continue has no active loop target");
                return false;
            }
            const InstructionSelectionLoopTarget& target =
                context->loops[context->loop_count - 1U];
            MachineBasicBlock* block = machine_function_get_block(
                context->expressions->selection->current_function,
                statement->kind == StmtKind::Break
                    ? target.break_block_id : target.continue_block_id);
            if (block == nullptr) {
                set_error(context,
                    InstructionSelectionStatementErrorKind::InvalidLoopContext,
                    statement->location, "loop target block no longer exists");
                return false;
            }
            return branch(context, block, statement->location);
        }
        case StmtKind::Return: {
            const Expr* value_expression = statement->data.return_statement.value;
            if (context->return_type == MachineType::Void) {
                if (value_expression != nullptr) {
                    set_error(context,
                        InstructionSelectionStatementErrorKind::InvalidArgument,
                        statement->location,
                        "void function return unexpectedly has a value");
                    return false;
                }
                return instruction_selection_terminate(
                    context->expressions->selection, MachineOpcode::RETURN,
                    nullptr, 0U);
            }
            if (value_expression == nullptr) {
                set_error(context, InstructionSelectionStatementErrorKind::InvalidArgument,
                    statement->location, "non-void function return has no value");
                return false;
            }
            std::uint32_t value = 0U;
            if (!instruction_selection_select_expression(
                    context->expressions, value_expression, &value)) {
                set_error(context, InstructionSelectionStatementErrorKind::MachineIRFailure,
                    statement->location, "unable to select return expression");
                return false;
            }
            const MachineOperand operands[] = {machine_operand_vreg(value)};
            return instruction_selection_terminate(
                context->expressions->selection, MachineOpcode::RETURN,
                operands, 1U);
        }
    }
    set_error(context, InstructionSelectionStatementErrorKind::UnsupportedStatement,
        statement->location, "unsupported statement kind in instruction selection");
    return false;
}

} // namespace

bool instruction_selection_statement_init(
    InstructionSelectionStatementContext* context,
    Arena* arena,
    InstructionSelectionMemoryContext* memory
) {
    if (context == nullptr || arena == nullptr || memory == nullptr
        || memory->arena != arena || memory->expressions == nullptr
        || memory->expressions->arena != arena
        || memory->expressions->selection == nullptr
        || memory->expressions->selection->arena != arena) {
        return false;
    }
    context->arena = arena;
    context->memory = memory;
    context->expressions = memory->expressions;
    context->loops = nullptr;
    context->loop_count = 0U;
    context->loop_capacity = 0U;
    context->return_type = MachineType::Void;
    context->error.kind = InstructionSelectionStatementErrorKind::None;
    context->error.location = SourceLocation{};
    context->error.message = {};
    return true;
}

bool instruction_selection_select_statement(
    InstructionSelectionStatementContext* context,
    const Stmt* statement
) {
    if (context == nullptr || context->expressions == nullptr
        || context->expressions->selection == nullptr
        || context->expressions->selection->current_function == nullptr
        || context->expressions->selection->current_block == nullptr) {
        set_error(context, InstructionSelectionStatementErrorKind::InvalidArgument,
            statement == nullptr ? SourceLocation{} : statement->location,
            "statement selection requires an active function and block");
        return false;
    }
    return select_statement_internal(context, statement);
}

bool instruction_selection_select_function_body(
    InstructionSelectionStatementContext* context,
    const Stmt* body,
    MachineType return_type
) {
    if (context == nullptr || body == nullptr
        || context->expressions == nullptr
        || context->expressions->selection == nullptr
        || context->expressions->selection->current_function == nullptr
        || context->expressions->selection->current_function->return_type != return_type) {
        set_error(context, InstructionSelectionStatementErrorKind::InvalidArgument,
            body == nullptr ? SourceLocation{} : body->location,
            "function-body selection does not match the active function");
        return false;
    }
    context->return_type = return_type;
    context->loop_count = 0U;
    if (!select_statement_internal(context, body)) return false;
    if (!block_is_terminated(context)) {
        if (return_type != MachineType::Void) {
            set_error(context,
                InstructionSelectionStatementErrorKind::InvalidArgument,
                body->location,
                "non-void function body reached selection end without a return");
            return false;
        }
        if (!instruction_selection_terminate(
                context->expressions->selection, MachineOpcode::RETURN,
                nullptr, 0U)) {
            set_error(context, InstructionSelectionStatementErrorKind::MachineIRFailure,
                body->location, "unable to emit implicit void return");
            return false;
        }
    }
    return true;
}

const InstructionSelectionStatementError*
instruction_selection_statement_error(
    const InstructionSelectionStatementContext* context
) {
    if (context == nullptr
        || context->error.kind == InstructionSelectionStatementErrorKind::None) {
        return nullptr;
    }
    return &context->error;
}
