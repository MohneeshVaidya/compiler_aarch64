#ifndef INSTRUCTION_SELECTION_CALLS_HPP
#define INSTRUCTION_SELECTION_CALLS_HPP

#include "instruction_selection_expr.hpp"

[[nodiscard]] bool instruction_selection_select_call(
    InstructionSelectionExpressionContext* context,
    const Expr* expression,
    std::uint32_t* result_virtual_register_id
);

#endif
