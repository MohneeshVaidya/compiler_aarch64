#include "compiler_pipeline.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

namespace {

struct CompilerOptions {
    fs::path input_path;
    fs::path output_path;
    bool has_output_path;
};

bool parse_arguments(int argc, char** argv, CompilerOptions* options) {
    if (options == nullptr || argc < 1 || argc > 4) {
        std::fprintf(stderr,
            "Usage:\n"
            "  compiler                        Compile all program/*.lang files\n"
            "  compiler <source-file>          Compile one source file\n"
            "  compiler <source-file> -o <out.s>\n"
            "  compiler <source-directory>     Compile all *.lang files in a directory\n");
        return false;
    }

    options->input_path = argc >= 2 ? fs::path(argv[1]) : fs::path("program");
    options->has_output_path = false;

    if (argc <= 2) return true;
    if (argc == 4 && std::string(argv[2]) == "-o") {
        options->output_path = fs::path(argv[3]);
        options->has_output_path = true;
        return !options->output_path.empty();
    }

    std::fprintf(stderr, "Error: invalid command-line arguments.\n");
    return false;
}

bool read_source_file(const fs::path& filename, std::string* source) {
    if (source == nullptr) return false;

    std::ifstream input(filename, std::ios::binary);
    if (!input.is_open()) {
        std::fprintf(stderr, "Error: unable to open source file '%s'.\n",
            filename.string().c_str());
        return false;
    }

    *source = std::string(std::istreambuf_iterator<char>(input),
        std::istreambuf_iterator<char>());
    if (input.bad()) {
        std::fprintf(stderr, "Error: failed while reading '%s'.\n",
            filename.string().c_str());
        return false;
    }
    return true;
}

const char* stage_name(CompilerPipelineStage stage) {
    switch (stage) {
        case CompilerPipelineStage::None: return "compiler";
        case CompilerPipelineStage::InvalidArgument: return "arguments";
        case CompilerPipelineStage::Lexing: return "lexer";
        case CompilerPipelineStage::Parsing: return "parser";
        case CompilerPipelineStage::SemanticInitialization: return "semantic initialization";
        case CompilerPipelineStage::DeclarationAnalysis: return "declarations";
        case CompilerPipelineStage::NameResolution: return "name resolution";
        case CompilerPipelineStage::TypeAnalysis: return "type analysis";
        case CompilerPipelineStage::ControlFlowValidation: return "control-flow validation";
        case CompilerPipelineStage::SemanticVerification: return "semantic verification";
        case CompilerPipelineStage::InstructionSelection: return "instruction selection";
        case CompilerPipelineStage::MachineIRVerification: return "Machine IR verification";
        case CompilerPipelineStage::RegisterAllocation: return "register allocation";
        case CompilerPipelineStage::PhysicalRegisterApplication: return "register assignment";
        case CompilerPipelineStage::AssemblyEmission: return "AArch64 assembly emission";
    }
    return "unknown";
}

bool compile_one_file(const fs::path& input_path, const fs::path& output_path) {
    std::string source;
    if (!read_source_file(input_path, &source)) return false;

    FILE* output = std::fopen(output_path.string().c_str(), "wb");
    if (output == nullptr) {
        std::fprintf(stderr, "Error: unable to create output file '%s'.\n",
            output_path.string().c_str());
        return false;
    }

    CompilerPipelineError error{};
    const bool compiled = compiler_compile_source_to_assembly(source, output, &error);
    const int close_result = std::fclose(output);
    if (!compiled || close_result != 0) {
        (void)std::remove(output_path.string().c_str());
        if (!compiled) {
            if (error.line != 0U) {
                std::fprintf(stderr, "%s error at %u:%u: %.*s\n",
                    stage_name(error.stage), error.line, error.column,
                    static_cast<int>(error.message.size()), error.message.data());
            } else {
                std::fprintf(stderr, "%s error: %.*s\n", stage_name(error.stage),
                    static_cast<int>(error.message.size()), error.message.data());
            }
        } else {
            std::fprintf(stderr, "Error: failed to close output file '%s'.\n",
                output_path.string().c_str());
        }
        return false;
    }

    std::printf("Compiled %s -> %s\n", input_path.string().c_str(),
        output_path.string().c_str());
    return true;
}

bool compile_directory(const fs::path& input_directory) {
    std::error_code ec;
    if (!fs::is_directory(input_directory, ec) || ec) {
        std::fprintf(stderr, "Error: '%s' is not an accessible source directory.\n",
            input_directory.string().c_str());
        return false;
    }

    const fs::path output_directory = input_directory / "compiled";
    fs::create_directories(output_directory, ec);
    if (ec) {
        std::fprintf(stderr, "Error: unable to create output directory '%s': %s\n",
            output_directory.string().c_str(), ec.message().c_str());
        return false;
    }

    std::vector<fs::path> source_files;
    fs::directory_iterator iterator(input_directory, ec);
    const fs::directory_iterator end;
    if (ec) {
        std::fprintf(stderr, "Error: unable to scan source directory '%s': %s\n",
            input_directory.string().c_str(), ec.message().c_str());
        return false;
    }

    for (; iterator != end; iterator.increment(ec)) {
        if (ec) {
            std::fprintf(stderr, "Error: directory scan failed: %s\n", ec.message().c_str());
            return false;
        }
        std::error_code status_error;
        if (!iterator->is_regular_file(status_error) || status_error) continue;
        if (iterator->path().extension() == ".lang") {
            source_files.push_back(iterator->path());
        }
    }
    if (ec) {
        std::fprintf(stderr, "Error: directory scan failed: %s\n", ec.message().c_str());
        return false;
    }

    std::sort(source_files.begin(), source_files.end());
    if (source_files.empty()) {
        std::fprintf(stderr, "No .lang source files found in '%s'.\n",
            input_directory.string().c_str());
        return false;
    }

    bool all_succeeded = true;
    std::size_t compiled_count = 0U;
    for (const fs::path& source_path : source_files) {
        const fs::path output_path = output_directory / (source_path.stem().string() + ".s");
        if (compile_one_file(source_path, output_path)) {
            ++compiled_count;
        } else {
            all_succeeded = false;
        }
    }

    std::printf("\nDirectory compilation: %zu/%zu source files compiled.\n",
        compiled_count, source_files.size());
    return all_succeeded;
}

} // namespace

int main(int argc, char** argv) {
    CompilerOptions options{};
    if (!parse_arguments(argc, argv, &options)) return 1;

    std::error_code ec;
    const bool is_directory = fs::is_directory(options.input_path, ec);
    if (ec) {
        std::fprintf(stderr, "Error: cannot inspect input path '%s': %s\n",
            options.input_path.string().c_str(), ec.message().c_str());
        return 1;
    }

    if (is_directory) {
        if (options.has_output_path) {
            std::fprintf(stderr, "Error: -o is only valid when compiling one source file.\n");
            return 1;
        }
        return compile_directory(options.input_path) ? 0 : 1;
    }

    fs::path output_path = options.output_path;
    if (!options.has_output_path) {
        output_path = options.input_path;
        output_path.replace_extension(".s");
    }
    return compile_one_file(options.input_path, output_path) ? 0 : 1;
}
