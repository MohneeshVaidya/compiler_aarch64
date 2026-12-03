#ifndef INSTRUCTION_SELECTION_CONTROL_FLOW_HPP
#define INSTRUCTION_SELECTION_CONTROL_FLOW_HPP

#include "instruction_selection_memory.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

enum class InstructionSelectionStatementErrorKind : std::uint8_t {
    None,
    InvalidArgument,
    NoActiveFunction,
    NoActiveBlock,
    MissingLocalSymbol,
    InvalidCondition,
    InvalidLoopContext,
    UnsupportedStatement,
    MachineIRFailure,
    AllocationFailure
};

struct InstructionSelectionStatementError {
    InstructionSelectionStatementErrorKind kind;
    SourceLocation location;
    std::string_view message;
};

struct InstructionSelectionLoopTarget {
    std::uint32_t break_block_id;
    std::uint32_t continue_block_id;
};

struct InstructionSelectionStatementContext {
    Arena* arena;
    InstructionSelectionMemoryContext* memory;
    InstructionSelectionExpressionContext* expressions;
    InstructionSelectionLoopTarget* loops;
    std::size_t loop_count;
    std::size_t loop_capacity;
    MachineType return_type;
    InstructionSelectionStatementError error;
};

[[nodiscard]] bool instruction_selection_statement_init(
    InstructionSelectionStatementContext* context,
    Arena* arena,
    InstructionSelectionMemoryContext* memory
);

[[nodiscard]] bool instruction_selection_select_statement(
    InstructionSelectionStatementContext* context,
    const Stmt* statement
);

[[nodiscard]] bool instruction_selection_select_function_body(
    InstructionSelectionStatementContext* context,
    const Stmt* body,
    MachineType return_type
);

[[nodiscard]] const InstructionSelectionStatementError*
instruction_selection_statement_error(
    const InstructionSelectionStatementContext* context
);

#endif
