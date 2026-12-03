#include "instruction_selection_functions.hpp"

#include "arena.hpp"
#include "ast.hpp"
#include "sema_declarations.hpp"
#include "sema_resolution.hpp"
#include "sema_symbols.hpp"
#include "sema_structs.hpp"
#include "sema_expressions.hpp"
#include "token.hpp"

#include <charconv>
#include <bit>
#include <limits>

#include <cstddef>
#include <cstdint>

namespace {

void set_function_error(
    InstructionSelectionFunctionContext* context,
    InstructionSelectionFunctionErrorKind kind,
    SourceLocation location,
    std::string_view message
) {
    if (context == nullptr
        || context->error.kind != InstructionSelectionFunctionErrorKind::None) return;
    context->error.kind = kind;
    context->error.location = location;
    context->error.message = message;
}

const SemRegisteredFunction* registered_function(
    InstructionSelectionFunctionContext* context,
    const Decl* declaration
) {
    return sema_registered_function(context->declarations, declaration);
}

bool get_machine_signature(
    InstructionSelectionFunctionContext* context,
    const SemRegisteredFunction* registered,
    MachineType* parameter_types,
    MachineType* return_type
) {
    if (registered == nullptr || return_type == nullptr
        || (registered->parameter_count != 0U && parameter_types == nullptr)) {
        return false;
    }
    if (!machine_type_from_semantic(registered->return_type, return_type)) return false;
    for (std::size_t i = 0U; i < registered->parameter_count; ++i) {
        if (!machine_type_from_semantic(registered->parameters[i].type,
                &parameter_types[i])
            || parameter_types[i] == MachineType::Void) return false;
    }
    (void)context;
    return true;
}

MachineFunction* find_function(
    const MachineModule* module,
    std::string_view name
) {
    for (std::size_t i = 0U; i < module->function_count; ++i) {
        if (module->functions[i]->name == name) return module->functions[i];
    }
    return nullptr;
}


bool global_type_layout(
    InstructionSelectionFunctionContext* context,
    SemType* type,
    MachineGlobal* global,
    SourceLocation location
) {
    if (type == nullptr || global == nullptr) return false;
    if (type->kind == SemTypeKind::Struct) {
        std::size_t size = 0U;
        std::size_t alignment = 0U;
        SemStructError error{};
        if (!sema_struct_get_layout(context->declarations->structures,
                type, &size, &alignment, &error)
            || size == 0U
            || size > (std::numeric_limits<std::uint64_t>::max)()
            || alignment == 0U
            || alignment > (std::numeric_limits<std::uint32_t>::max)()) {
            set_function_error(context,
                InstructionSelectionFunctionErrorKind::InvalidSignature,
                location, "unable to determine global structure layout");
            return false;
        }
        global->type = MachineType::Void;
        global->size = static_cast<std::uint64_t>(size);
        global->alignment = static_cast<std::uint32_t>(alignment);
        global->is_aggregate = true;
        return true;
    }
    MachineType machine_type = MachineType::Void;
    if (!machine_type_from_semantic(type, &machine_type)
        || machine_type == MachineType::Void) {
        set_function_error(context,
            InstructionSelectionFunctionErrorKind::InvalidSignature,
            location, "global has no supported scalar Machine IR type");
        return false;
    }
    global->type = machine_type;
    if (type->kind == SemTypeKind::Pointer) {
        global->size = 8U;
        global->alignment = 8U;
    } else {
        switch (type->data.primitive) {
            case PrimitiveType::I8:
            case PrimitiveType::U8:
            case PrimitiveType::Bool:
                global->size = 1U;
                global->alignment = 1U;
                break;
            case PrimitiveType::I16:
            case PrimitiveType::U16:
                global->size = 2U;
                global->alignment = 2U;
                break;
            case PrimitiveType::I32:
            case PrimitiveType::U32:
                global->size = 4U;
                global->alignment = 4U;
                break;
            case PrimitiveType::I64:
            case PrimitiveType::U64:
                global->size = 8U;
                global->alignment = 8U;
                break;
            case PrimitiveType::Void:
                return false;
        }
    }
    global->is_aggregate = false;
    return true;
}

std::uint64_t integer_mask(std::uint8_t width) {
    return width >= 64U ? (std::numeric_limits<std::uint64_t>::max)()
        : (std::uint64_t{1} << width) - 1U;
}

std::int64_t sign_extend_constant(std::uint64_t value, std::uint8_t width) {
    if (width >= 64U) return std::bit_cast<std::int64_t>(value);
    const std::uint64_t mask = integer_mask(width);
    const std::uint64_t sign_bit = std::uint64_t{1} << (width - 1U);
    value &= mask;
    if ((value & sign_bit) == 0U) return static_cast<std::int64_t>(value);
    const std::uint64_t magnitude = ((~value) & mask) + 1U;
    return -static_cast<std::int64_t>(magnitude);
}

bool evaluate_global_constant(
    InstructionSelectionFunctionContext* context,
    const Expr* expression,
    SemType* target_type,
    std::uint64_t* result
) {
    if (expression == nullptr || target_type == nullptr || result == nullptr) return false;
    SemType* expression_type = sema_expression_type(
        context->expressions->semantic, expression);
    if (expression_type != nullptr) target_type = expression_type;

    if (expression->kind == ExprKind::Identifier) {
        SemSymbol* symbol = sema_resolved_identifier(context->resolution, expression);
        if (symbol == nullptr || symbol->kind != SemSymbolKind::GlobalVariable
            || symbol->mutable_value || symbol->declaration == nullptr
            || symbol->declaration->data.variable.initializer == nullptr) {
            set_function_error(context,
                InstructionSelectionFunctionErrorKind::InvalidSignature,
                expression->location,
                "constant global initializer may reference only an earlier global const");
            return false;
        }
        return evaluate_global_constant(context,
            symbol->declaration->data.variable.initializer,
            symbol->type, result);
    }
    if (expression->kind == ExprKind::Cast) {
        if (!evaluate_global_constant(context, expression->data.cast.operand,
                sema_expression_type(context->expressions->semantic,
                    expression->data.cast.operand), result)) return false;
        MachineType cast_type = MachineType::Void;
        if (!machine_type_from_semantic(target_type, &cast_type)) return false;
        const std::uint8_t width = machine_type_width(cast_type);
        if (width != 0U) *result &= integer_mask(width);
        return true;
    }
    if (expression->kind == ExprKind::IntegerLiteral) {
        std::uint64_t value = 0U;
        const std::string_view text = expression->data.integer_literal.text;
        const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
        if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size()) {
            set_function_error(context,
                InstructionSelectionFunctionErrorKind::InvalidSignature,
                expression->location, "global integer initializer is out of range");
            return false;
        }
        MachineType machine_type = MachineType::Void;
        if (!machine_type_from_semantic(target_type, &machine_type)) return false;
        const std::uint8_t width = machine_type_width(machine_type);
        if (width < 64U && value > integer_mask(width)) {
            set_function_error(context,
                InstructionSelectionFunctionErrorKind::InvalidSignature,
                expression->location, "global integer initializer does not fit its type");
            return false;
        }
        *result = value;
        return true;
    }
    if (expression->kind == ExprKind::BooleanLiteral) {
        *result = expression->data.boolean_literal.value ? 1U : 0U;
        return target_type->kind == SemTypeKind::Primitive
            && target_type->data.primitive == PrimitiveType::Bool;
    }
    if (expression->kind == ExprKind::NullptrLiteral) {
        *result = 0U;
        return target_type->kind == SemTypeKind::Pointer;
    }
    if (expression->kind == ExprKind::Sizeof) {
        SemType* measured_type = nullptr;
        SemTypeError type_error{};
        if (!sema_type_resolve(context->declarations->types,
                expression->data.sizeof_expr.type,
                &measured_type, &type_error)) return false;
        MachineGlobal layout{};
        if (!global_type_layout(context, measured_type, &layout,
                expression->location)) return false;
        *result = layout.size;
        return true;
    }
    if (expression->kind == ExprKind::Unary) {
        std::uint64_t operand = 0U;
        SemType* operand_type = sema_expression_type(
            context->expressions->semantic, expression->data.unary.operand);
        if (!evaluate_global_constant(context, expression->data.unary.operand,
                operand_type, &operand)) return false;
        MachineType machine_type = MachineType::Void;
        if (!machine_type_from_semantic(target_type, &machine_type)) return false;
        const std::uint8_t width = machine_type_width(machine_type);
        const std::uint64_t mask = integer_mask(width);
        switch (expression->data.unary.op) {
            case TokenKind::Minus:
                *result = (std::uint64_t{0} - operand) & mask;
                return true;
            case TokenKind::Tilde:
                *result = (~operand) & mask;
                return true;
            case TokenKind::Bang:
                *result = operand == 0U ? 1U : 0U;
                return true;
            default:
                break;
        }
    }
    if (expression->kind == ExprKind::Binary) {
        std::uint64_t left = 0U;
        std::uint64_t right = 0U;
        SemType* left_type = sema_expression_type(
            context->expressions->semantic, expression->data.binary.left);
        SemType* right_type = sema_expression_type(
            context->expressions->semantic, expression->data.binary.right);
        if (!evaluate_global_constant(context, expression->data.binary.left,
                left_type, &left)
            || !evaluate_global_constant(context, expression->data.binary.right,
                right_type, &right)) return false;
        const TokenKind op = expression->data.binary.op;
        MachineType operand_machine_type = MachineType::Void;
        if (left_type == nullptr
            || !machine_type_from_semantic(left_type, &operand_machine_type)) return false;
        const std::uint8_t width = machine_type_width(operand_machine_type);
        const std::uint64_t mask = integer_mask(width);
        left &= mask;
        right &= mask;
        const bool signed_type = machine_type_is_signed(operand_machine_type);
        const std::int64_t signed_left = sign_extend_constant(left, width);
        const std::int64_t signed_right = sign_extend_constant(right, width);
        const bool comparison = op == TokenKind::EqualEqual
            || op == TokenKind::BangEqual || op == TokenKind::Less
            || op == TokenKind::Greater || op == TokenKind::LessEqual
            || op == TokenKind::GreaterEqual;
        switch (op) {
            case TokenKind::Plus:
            case TokenKind::Minus:
            case TokenKind::Star: {
                if (signed_type) {
                    std::int64_t value = 0;
                    bool overflow = false;
                    if (op == TokenKind::Plus)
                        overflow = __builtin_add_overflow(signed_left, signed_right, &value);
                    else if (op == TokenKind::Minus)
                        overflow = __builtin_sub_overflow(signed_left, signed_right, &value);
                    else
                        overflow = __builtin_mul_overflow(signed_left, signed_right, &value);
                    if (overflow) return false;
                    if (width < 64U) {
                        const std::int64_t minimum =
                            -(std::int64_t{1} << (width - 1U));
                        const std::int64_t maximum =
                            (std::int64_t{1} << (width - 1U)) - 1;
                        if (value < minimum || value > maximum) return false;
                    }
                    *result = static_cast<std::uint64_t>(value) & mask;
                    return true;
                }
                std::uint64_t value = 0U;
                bool overflow = false;
                if (op == TokenKind::Plus)
                    overflow = __builtin_add_overflow(left, right, &value);
                else if (op == TokenKind::Minus)
                    overflow = left < right;
                else
                    overflow = __builtin_mul_overflow(left, right, &value);
                if (op == TokenKind::Minus) value = left - right;
                if (overflow || (width < 64U && value > mask)) return false;
                *result = value & mask;
                return true;
            }
            case TokenKind::Slash:
            case TokenKind::Percent:
                if (right == 0U) return false;
                if (signed_type) {
                    if (signed_left == (std::numeric_limits<std::int64_t>::min)()
                        && signed_right == -1) return false;
                    const std::int64_t value = op == TokenKind::Slash
                        ? signed_left / signed_right : signed_left % signed_right;
                    *result = static_cast<std::uint64_t>(value) & mask;
                } else {
                    *result = (op == TokenKind::Slash
                        ? left / right : left % right) & mask;
                }
                return true;
            case TokenKind::Ampersand: *result = left & right; return true;
            case TokenKind::Pipe: *result = left | right; return true;
            case TokenKind::Caret: *result = left ^ right; return true;
            case TokenKind::ShiftLeft:
            case TokenKind::ShiftRight:
                if (right >= width) return false;
                if (op == TokenKind::ShiftLeft) *result = (left << right) & mask;
                else if (signed_type)
                    *result = static_cast<std::uint64_t>(signed_left >> right) & mask;
                else *result = left >> right;
                return true;
            case TokenKind::EqualEqual: *result = left == right ? 1U : 0U; return true;
            case TokenKind::BangEqual: *result = left != right ? 1U : 0U; return true;
            case TokenKind::Less:
                *result = (signed_type ? signed_left < signed_right : left < right) ? 1U : 0U;
                return true;
            case TokenKind::Greater:
                *result = (signed_type ? signed_left > signed_right : left > right) ? 1U : 0U;
                return true;
            case TokenKind::LessEqual:
                *result = (signed_type ? signed_left <= signed_right : left <= right) ? 1U : 0U;
                return true;
            case TokenKind::GreaterEqual:
                *result = (signed_type ? signed_left >= signed_right : left >= right) ? 1U : 0U;
                return true;
            case TokenKind::LogicalAnd: *result = left != 0U && right != 0U ? 1U : 0U; return true;
            case TokenKind::LogicalOr: *result = left != 0U || right != 0U ? 1U : 0U; return true;
            default:
                break;
        }
        (void)comparison;
    }
    set_function_error(context,
        InstructionSelectionFunctionErrorKind::InvalidSignature,
        expression->location,
        "global initializer is not a supported compile-time constant expression");
    return false;
}

bool prepare_globals(InstructionSelectionFunctionContext* context,
    const Program* program) {
    for (std::size_t i = 0U; i < context->declarations->global_count; ++i) {
        const SemRegisteredGlobal& registered = context->declarations->globals[i];
        if (registered.declaration == nullptr || registered.symbol == nullptr) {
            set_function_error(context,
                InstructionSelectionFunctionErrorKind::MissingRegistration,
                SourceLocation{}, "global declaration has incomplete semantic registration");
            return false;
        }
        MachineGlobal global{};
        global.name = registered.symbol->name;
        global.is_mutable = registered.symbol->mutable_value;
        global.zero_initialized = true;
        if (!global_type_layout(context, registered.symbol->type,
                &global, registered.declaration->location)) return false;
        const Expr* initializer = registered.declaration->data.variable.initializer;
        if (initializer != nullptr) {
            if (global.is_aggregate) {
                set_function_error(context,
                    InstructionSelectionFunctionErrorKind::InvalidSignature,
                    initializer->location,
                    "aggregate global initializers are not supported; omit the initializer for zero-initialization");
                return false;
            }
            if (!evaluate_global_constant(context, initializer,
                    registered.symbol->type, &global.initial_value)) {
                if (context->error.kind == InstructionSelectionFunctionErrorKind::None) {
                    set_function_error(context,
                        InstructionSelectionFunctionErrorKind::InvalidSignature,
                        initializer->location,
                        "global initializer must be a compile-time constant");
                }
                return false;
            }
            global.zero_initialized = global.initial_value == 0U;
        }
        if (!machine_module_add_global(context->selection->module, &global)) {
            set_function_error(context,
                InstructionSelectionFunctionErrorKind::MachineIRFailure,
                registered.declaration->location,
                "unable to add global storage to Machine IR module");
            return false;
        }
    }
    (void)program;
    return true;
}

bool bind_all_globals(InstructionSelectionFunctionContext* context) {
    for (std::size_t i = 0U; i < context->declarations->global_count; ++i) {
        const SemRegisteredGlobal& global = context->declarations->globals[i];
        if (!instruction_selection_memory_bind_global_symbol(
                context->memory, global.symbol, global.symbol->name)) {
            const InstructionSelectionMemoryError* error =
                instruction_selection_memory_error(context->memory);
            set_function_error(context,
                InstructionSelectionFunctionErrorKind::MachineIRFailure,
                error == nullptr ? global.declaration->location : error->location,
                error == nullptr ? "unable to bind global storage"
                    : error->message);
            return false;
        }
    }
    return true;
}

bool prepare_one_function(
    InstructionSelectionFunctionContext* context,
    const Decl* declaration
) {
    const SemRegisteredFunction* registered =
        registered_function(context, declaration);
    if (registered == nullptr || registered->symbol == nullptr) {
        set_function_error(context,
            InstructionSelectionFunctionErrorKind::MissingRegistration,
            declaration->location,
            "function declaration has no semantic registration");
        return false;
    }

    MachineType* parameter_types = nullptr;
    if (registered->parameter_count != 0U) {
        void* memory = nullptr;
        if (!arena_allocate_array(context->arena, registered->parameter_count,
                sizeof(MachineType), alignof(MachineType), &memory)) {
            set_function_error(context,
                InstructionSelectionFunctionErrorKind::MachineIRFailure,
                declaration->location,
                "unable to allocate function parameter signature");
            return false;
        }
        parameter_types = static_cast<MachineType*>(memory);
    }
    MachineType return_type = MachineType::Void;
    if (!get_machine_signature(context, registered, parameter_types, &return_type)) {
        set_function_error(context,
            InstructionSelectionFunctionErrorKind::InvalidSignature,
            declaration->location,
            "function signature contains a type unsupported by Machine IR");
        return false;
    }

    MachineFunction* function = nullptr;
    if (!machine_module_add_function(context->selection->module,
            declaration->data.function.name, return_type,
            parameter_types, registered->parameter_count, &function)) {
        set_function_error(context,
            InstructionSelectionFunctionErrorKind::DuplicateFunction,
            declaration->location,
            "unable to register function in Machine IR module");
        return false;
    }

    for (std::size_t i = 0U; i < registered->parameter_count; ++i) {
        MachineFunctionParameter parameter{};
        if (!machine_function_add_parameter(context->selection->module,
                function, registered->parameters[i].name,
                parameter_types[i], &parameter)) {
            set_function_error(context,
                InstructionSelectionFunctionErrorKind::ParameterMismatch,
                registered->parameters[i].location,
                "unable to register Machine IR function parameter");
            return false;
        }
    }
    function->is_declaration = declaration->data.function.body == nullptr;
    return true;
}

bool emit_parameter_arguments(
    InstructionSelectionFunctionContext* context,
    const Decl* declaration,
    MachineFunction* function,
    MachineBasicBlock* entry
) {
    for (std::size_t i = 0U; i < function->parameter_count; ++i) {
        const MachineFunctionParameter& parameter = function->parameters[i];
        const MachineOperand operands[] = {
            machine_operand_vreg(parameter.virtual_register_id),
            machine_operand_immediate(static_cast<std::int64_t>(i))
        };
        const MachineInstruction argument = machine_instruction(
            MachineOpcode::ARG, operands, 2U);
        if (!machine_block_append_instruction(
                context->selection->module, entry, &argument)) {
            set_function_error(context,
                InstructionSelectionFunctionErrorKind::MachineIRFailure,
                declaration->location,
                "unable to emit function parameter ARG instruction");
            return false;
        }

        for (std::size_t j = 0U;
            j < context->resolution->identifier_count; ++j) {
            SemResolvedIdentifier& resolved = context->resolution->identifiers[j];
            SemSymbol* symbol = resolved.symbol;
            if (symbol == nullptr || symbol->kind != SemSymbolKind::Parameter
                || symbol->declaration != declaration
                || symbol->name != parameter.name) continue;

            if (!instruction_selection_expression_bind_symbol(
                    context->expressions, symbol,
                    parameter.virtual_register_id)) {
                set_function_error(context,
                    InstructionSelectionFunctionErrorKind::ParameterMismatch,
                    symbol->location,
                    "unable to bind parameter symbol to its incoming virtual register");
                return false;
            }
            MachineFrameIndex frame{};
            if (!instruction_selection_memory_bind_stack_symbol(
                    context->memory, symbol, true,
                    parameter.virtual_register_id, &frame)) {
                set_function_error(context,
                    InstructionSelectionFunctionErrorKind::MachineIRFailure,
                    symbol->location,
                    "unable to create parameter stack home");
                return false;
            }
        }
    }
    return true;
}

bool select_one_function(
    InstructionSelectionFunctionContext* context,
    const Decl* declaration
) {
    if (declaration->data.function.body == nullptr) return true;
    MachineFunction* function = find_function(
        context->selection->module, declaration->data.function.name);
    if (function == nullptr || function->is_declaration
        || function->parameter_count != function->signature_parameter_count) {
        set_function_error(context,
            InstructionSelectionFunctionErrorKind::MissingRegistration,
            declaration->location,
            "function definition has no prepared Machine IR signature");
        return false;
    }

    MachineBasicBlock* entry = nullptr;
    if (!machine_function_create_block(context->selection->module,
            function, "entry", &entry)) {
        set_function_error(context,
            InstructionSelectionFunctionErrorKind::MachineIRFailure,
            declaration->location,
            "unable to create function entry block");
        return false;
    }

    context->selection->current_function = function;
    context->selection->current_block = entry;
    context->selection->value_count = 0U;
    context->expressions->symbol_count = 0U;
    context->memory->binding_count = 0U;
    context->statements->loop_count = 0U;

    if (!bind_all_globals(context)) return false;

    if (!emit_parameter_arguments(context, declaration, function, entry)) {
        return false;
    }

    if (!instruction_selection_select_function_body(
            context->statements, declaration->data.function.body,
            function->return_type)) {
        const InstructionSelectionStatementError* statement_error =
            instruction_selection_statement_error(context->statements);
        set_function_error(context,
            InstructionSelectionFunctionErrorKind::BodySelectionFailure,
            statement_error == nullptr ? declaration->location
                : statement_error->location,
            statement_error == nullptr ? "function body selection failed"
                : statement_error->message);
        return false;
    }

    if (!instruction_selection_end_function(context->selection)) {
        set_function_error(context,
            InstructionSelectionFunctionErrorKind::MachineIRFailure,
            declaration->location,
            "unable to finish Machine IR function selection");
        return false;
    }
    return true;
}

} // namespace

bool instruction_selection_function_init(
    InstructionSelectionFunctionContext* context,
    Arena* arena,
    InstructionSelectionStatementContext* statements
) {
    if (context == nullptr || arena == nullptr || statements == nullptr
        || statements->arena != arena || statements->expressions == nullptr
        || statements->memory == nullptr
        || statements->expressions->arena != arena
        || statements->expressions->selection == nullptr
        || statements->expressions->selection->arena != arena
        || statements->expressions->semantic == nullptr
        || statements->expressions->semantic->declarations == nullptr
        || statements->expressions->semantic->resolution == nullptr) {
        return false;
    }
    context->arena = arena;
    context->selection = statements->expressions->selection;
    context->expressions = statements->expressions;
    context->memory = statements->memory;
    context->statements = statements;
    context->declarations = statements->expressions->semantic->declarations;
    context->resolution = statements->expressions->semantic->resolution;
    context->program = nullptr;
    context->prepared = false;
    context->error.kind = InstructionSelectionFunctionErrorKind::None;
    context->error.location = SourceLocation{};
    context->error.message = {};
    return true;
}

bool instruction_selection_prepare_functions(
    InstructionSelectionFunctionContext* context,
    const Program* program
) {
    if (context == nullptr || program == nullptr
        || context->selection == nullptr || context->prepared
        || context->selection->current_function != nullptr
        || context->resolution->program != program) {
        set_function_error(context,
            InstructionSelectionFunctionErrorKind::InvalidArgument,
            SourceLocation{},
            "invalid program function-preparation context");
        return false;
    }
    if (!prepare_globals(context, program)) return false;
    for (std::size_t i = 0U; i < program->declaration_count; ++i) {
        const Decl* declaration = program->declarations[i];
        if (declaration == nullptr) {
            set_function_error(context,
                InstructionSelectionFunctionErrorKind::InvalidArgument,
                SourceLocation{}, "program contains a null declaration");
            return false;
        }
        if (declaration->kind == DeclKind::Function
            && !prepare_one_function(context, declaration)) return false;
    }
    context->program = program;
    context->prepared = true;
    return true;
}

bool instruction_selection_select_program_functions(
    InstructionSelectionFunctionContext* context,
    const Program* program
) {
    if (context == nullptr || program == nullptr || !context->prepared
        || context->program != program) {
        set_function_error(context,
            InstructionSelectionFunctionErrorKind::InvalidArgument,
            SourceLocation{},
            "program functions must be prepared before selecting definitions");
        return false;
    }
    for (std::size_t i = 0U; i < program->declaration_count; ++i) {
        const Decl* declaration = program->declarations[i];
        if (declaration->kind == DeclKind::Function
            && !select_one_function(context, declaration)) return false;
    }
    return true;
}

const InstructionSelectionFunctionError*
instruction_selection_function_error(
    const InstructionSelectionFunctionContext* context
) {
    if (context == nullptr
        || context->error.kind == InstructionSelectionFunctionErrorKind::None) {
        return nullptr;
    }
    return &context->error;
}
