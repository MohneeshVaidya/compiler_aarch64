#ifndef INSTRUCTION_SELECTION_MEMORY_HPP
#define INSTRUCTION_SELECTION_MEMORY_HPP

#include "instruction_selection_expr.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

struct SemSymbol;

struct InstructionSelectionMemoryBinding {
    const SemSymbol* symbol;
    bool is_global;
    MachineFrameIndex frame_index;
    std::string_view global_name;
};

enum class InstructionSelectionMemoryErrorKind : std::uint8_t {
    None,
    InvalidArgument,
    MissingStorage,
    InvalidLvalue,
    UnsupportedAggregate,
    InvalidType,
    LayoutFailure,
    MachineIRFailure,
    AllocationFailure
};

struct InstructionSelectionMemoryError {
    InstructionSelectionMemoryErrorKind kind;
    SourceLocation location;
    std::string_view message;
};

struct InstructionSelectionMemoryContext {
    Arena* arena;
    InstructionSelectionExpressionContext* expressions;
    InstructionSelectionMemoryBinding* bindings;
    std::size_t binding_count;
    std::size_t binding_capacity;
    InstructionSelectionMemoryError error;
};

[[nodiscard]] bool instruction_selection_memory_init(
    InstructionSelectionMemoryContext* context,
    Arena* arena,
    InstructionSelectionExpressionContext* expressions
);

[[nodiscard]] bool instruction_selection_memory_bind_stack_symbol(
    InstructionSelectionMemoryContext* context,
    const SemSymbol* symbol,
    bool has_initial_value,
    std::uint32_t initial_virtual_register_id,
    MachineFrameIndex* result
);

[[nodiscard]] bool instruction_selection_memory_has_symbol_binding(
    const InstructionSelectionMemoryContext* context,
    const SemSymbol* symbol
);

[[nodiscard]] bool instruction_selection_memory_bind_global_symbol(
    InstructionSelectionMemoryContext* context,
    const SemSymbol* symbol,
    std::string_view global_name
);

[[nodiscard]] bool instruction_selection_memory_select_expression(
    InstructionSelectionMemoryContext* context,
    const Expr* expression,
    std::uint32_t* result_virtual_register_id
);

[[nodiscard]] const InstructionSelectionMemoryError*
instruction_selection_memory_error(
    const InstructionSelectionMemoryContext* context
);

#endif
