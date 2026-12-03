#include "compiler_pipeline.hpp"

#include "arena.hpp"
#include "ast.hpp"
#include "instruction_selection.hpp"
#include "instruction_selection_control_flow.hpp"
#include "instruction_selection_expr.hpp"
#include "instruction_selection_functions.hpp"
#include "instruction_selection_memory.hpp"
#include "lexer.hpp"
#include "machine_aarch64_emitter.hpp"
#include "machine_ir.hpp"
#include "parser.hpp"
#include "register_allocation.hpp"
#include "sema_aliases.hpp"
#include "sema_control_flow.hpp"
#include "sema_declarations.hpp"
#include "sema_expressions.hpp"
#include "sema_resolution.hpp"
#include "sema_structs.hpp"
#include "sema_symbols.hpp"
#include "sema_verify.hpp"

#include <cstddef>
#include <cstdio>
#include <string_view>
#include <vector>

namespace {

void set_error(
    CompilerPipelineError* error,
    CompilerPipelineStage stage,
    std::string_view message,
    SourceLocation location = SourceLocation{}
) {
    if (error == nullptr) return;
    error->stage = stage;
    error->line = location.line;
    error->column = location.column;
    error->message = message;
}



} // namespace

bool compiler_compile_source_to_assembly(
    std::string_view source,
    FILE* output,
    CompilerPipelineError* error
) {
    if (error != nullptr) *error = CompilerPipelineError{};
    if (output == nullptr || source.empty()) {
        set_error(error, CompilerPipelineStage::InvalidArgument,
            "source text and output stream must be non-empty");
        return false;
    }

    Arena arena{};
    if (!arena_init(&arena)) {
        set_error(error, CompilerPipelineStage::SemanticInitialization,
            "unable to initialize compiler arena");
        return false;
    }

    bool success = false;
    do {
        Lexer lexer{};
        lexer.source = source;
        LexerError lexer_error{};
        if (!tokenize(&lexer, &lexer_error)) {
            set_error(error, CompilerPipelineStage::Lexing,
                lexer_error.message, lexer_error.location);
            break;
        }

        Parser parser{};
        Program program{};
        if (!parser_init(&parser, lexer.tokens.data(), lexer.tokens.size(), &arena)
            || !parse_program(&parser, &program)) {
            const ParserError parser_error = parser.error;
            set_error(error, CompilerPipelineStage::Parsing,
                parser_error.message.empty() ? "unable to initialize parser" : parser_error.message,
                parser_error.location);
            break;
        }

        SemTypeContext types{};
        SemStructContext structures{};
        SemSymbolTable symbols{};
        SemDeclarationContext declarations{};
        SemResolutionContext resolution{};
        SemExpressionContext expressions{};
        if (!sema_type_context_init(&types, &arena)
            || !sema_struct_context_init(&structures, &types)
            || !sema_symbols_init(&symbols, &arena)
            || !sema_declarations_init(&declarations, &arena,
                &types, &structures, &symbols)
            || !sema_resolution_init(&resolution, &arena, &declarations)
            || !sema_expression_context_init(&expressions, &arena,
                &declarations, &resolution)) {
            set_error(error, CompilerPipelineStage::SemanticInitialization,
                "unable to initialize semantic-analysis contexts");
            break;
        }

        SemDeclarationError declaration_error{};
        if (!sema_register_program(&declarations, &program, &declaration_error)) {
            set_error(error, CompilerPipelineStage::DeclarationAnalysis,
                declaration_error.message, declaration_error.location);
            break;
        }

        SemResolutionError resolution_error{};
        if (!sema_resolve_program(&resolution, &program, &resolution_error)) {
            set_error(error, CompilerPipelineStage::NameResolution,
                resolution_error.message, resolution_error.location);
            break;
        }

        SemExpressionError expression_error{};
        if (!sema_type_program_expressions(&expressions, &program, &expression_error)) {
            set_error(error, CompilerPipelineStage::TypeAnalysis,
                expression_error.message, expression_error.location);
            break;
        }

        SemControlFlowError control_flow_error{};
        if (!sema_validate_control_flow(&declarations, &program, &control_flow_error)) {
            set_error(error, CompilerPipelineStage::ControlFlowValidation,
                control_flow_error.message, control_flow_error.location);
            break;
        }

        SemVerificationError semantic_verify_error{};
        if (!sema_verify_program(&program, &declarations, &resolution,
                &expressions, &semantic_verify_error)) {
            set_error(error, CompilerPipelineStage::SemanticVerification,
                semantic_verify_error.message, semantic_verify_error.location);
            break;
        }

        MachineModule module{};
        InstructionSelectionContext selection{};
        InstructionSelectionExpressionContext expression_selection{};
        InstructionSelectionMemoryContext memory_selection{};
        InstructionSelectionStatementContext statement_selection{};
        InstructionSelectionFunctionContext function_selection{};
        if (!machine_module_init(&module, &arena)
            || !instruction_selection_init(&selection, &arena, &module)
            || !instruction_selection_expression_init(&expression_selection,
                &arena, &selection, &expressions)
            || !instruction_selection_memory_init(&memory_selection,
                &arena, &expression_selection)
            || !instruction_selection_statement_init(&statement_selection,
                &arena, &memory_selection)
            || !instruction_selection_function_init(&function_selection,
                &arena, &statement_selection)) {
            set_error(error, CompilerPipelineStage::InstructionSelection,
                "unable to initialize instruction-selection contexts");
            break;
        }

        if (!instruction_selection_prepare_functions(&function_selection, &program)
            || !instruction_selection_select_program_functions(&function_selection, &program)) {
            const InstructionSelectionFunctionError* function_error =
                instruction_selection_function_error(&function_selection);
            set_error(error, CompilerPipelineStage::InstructionSelection,
                function_error == nullptr ? "instruction selection failed" : function_error->message,
                function_error == nullptr ? SourceLocation{} : function_error->location);
            break;
        }

        MachineIRError machine_error{};
        if (!machine_verify_module(&module, &machine_error)) {
            set_error(error, CompilerPipelineStage::MachineIRVerification,
                machine_error.message);
            break;
        }

        bool allocation_failed = false;
        for (std::size_t i = 0U; i < module.function_count; ++i) {
            MachineFunction* function = module.functions[i];
            if (function == nullptr) {
                set_error(error, CompilerPipelineStage::RegisterAllocation,
                    "Machine IR module contains a null function");
                allocation_failed = true;
                break;
            }
            if (function->is_declaration) continue;

            RAFunctionAllocationResult allocation{};
            if (!ra_allocate_function(&arena, &module, function, 64U, &allocation)) {
                set_error(error, CompilerPipelineStage::RegisterAllocation,
                    allocation.error.message.empty()
                        ? "register allocation failed" : allocation.error.message);
                allocation_failed = true;
                break;
            }
            if (!ra_apply_physical_registers(&allocation.final_context)) {
                set_error(error, CompilerPipelineStage::PhysicalRegisterApplication,
                    allocation.final_context.error.message.empty()
                        ? "unable to apply physical-register assignments"
                        : allocation.final_context.error.message);
                allocation_failed = true;
                break;
            }
        }
        if (allocation_failed) break;

        MachineAArch64EmissionError emission_error{};
        if (!machine_aarch64_emit_module(output, &arena, &module, &emission_error)) {
            set_error(error, CompilerPipelineStage::AssemblyEmission,
                emission_error.message);
            break;
        }
        success = true;
    } while (false);

    arena_destroy(&arena);
    return success;
}
