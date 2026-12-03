#include "compiler_pipeline.hpp"

#include <cstdio>
#include <string>

static int tests_run = 0;
static int failures = 0;

static void check(bool condition, const char* name) {
    ++tests_run;
    if (condition) {
        std::printf("[PASS] %s\n", name);
    } else {
        std::printf("[FAIL] %s\n", name);
        ++failures;
    }
}

static bool compile_to_string(
    const char* source,
    std::string* assembly,
    CompilerPipelineError* error
) {
    if (source == nullptr || assembly == nullptr) return false;
    FILE* output = std::tmpfile();
    if (output == nullptr) return false;
    const bool compiled = compiler_compile_source_to_assembly(source, output, error);
    bool read_ok = false;
    if (compiled && std::fflush(output) == 0 && std::fseek(output, 0L, SEEK_END) == 0) {
        const long size = std::ftell(output);
        if (size >= 0L && std::fseek(output, 0L, SEEK_SET) == 0) {
            assembly->resize(static_cast<std::size_t>(size));
            read_ok = assembly->empty()
                || std::fread(assembly->data(), 1U, assembly->size(), output)
                    == assembly->size();
        }
    }
    (void)std::fclose(output);
    return compiled && read_ok;
}

static void test_arithmetic_source_to_assembly() {
    const char* source =
        "fn main() -> i32 { let x: i32 = 40; let y: i32 = 2; return x + y; }";
    std::string assembly;
    CompilerPipelineError error{};
    const bool compiled = compile_to_string(source, &assembly, &error);
    check(compiled && assembly.find(".arch armv8-a") != std::string::npos
        && assembly.find(".global main") != std::string::npos
        && assembly.find("add w") != std::string::npos
        && assembly.find(".Lmain_epilogue") != std::string::npos,
        "source arithmetic compiles through frontend, selection, allocation and emission");
}

static void test_direct_call_source_to_assembly() {
    const char* source =
        "fn increment(value: i32) -> i32 { return value + 1; }"
        "fn main() -> i32 { return increment(41); }";
    std::string assembly;
    CompilerPipelineError error{};
    const bool compiled = compile_to_string(source, &assembly, &error);
    check(compiled && assembly.find(".global increment") != std::string::npos
        && assembly.find("bl increment") != std::string::npos,
        "source direct call compiles and emits a linked-symbol branch instruction");
}

static void test_nine_argument_call_source_to_assembly() {
    const char* source =
        "fn sum(a: i64, b: i64, c: i64, d: i64, e: i64, f: i64, g: i64, h: i64, i: i64) -> i64 {"
        " return a + b + c + d + e + f + g + h + i; }"
        "fn main() -> i32 { let result: i64 = sum(1,2,3,4,5,6,7,8,9); return 0; }";
    std::string assembly;
    CompilerPipelineError error{};
    const bool compiled = compile_to_string(source, &assembly, &error);
    check(compiled && assembly.find("bl sum") != std::string::npos
        && assembly.find("[sp, #0]") != std::string::npos
        && assembly.find("[sp, #96]") != std::string::npos,
        "nine-argument source call exercises AAPCS64 register and stack arguments");
}

static void test_control_flow_source_to_assembly() {
    const char* source =
        "fn main() -> i32 { let value: i32 = 7; "
        "if (value > 3) { return 1; } else { return 0; } }";
    std::string assembly;
    CompilerPipelineError error{};
    const bool compiled = compile_to_string(source, &assembly, &error);
    check(compiled && assembly.find("cbz") != std::string::npos
        && assembly.find(".Lmain_1") != std::string::npos,
        "source conditional control flow compiles to AArch64 block labels and branches");
}

static void test_global_data_source_to_assembly() {
    const char* source =
        "let counter: i32 = 42; "
        "fn main() -> i32 { return counter; }";
    std::string assembly;
    CompilerPipelineError error{};
    const bool compiled = compile_to_string(source, &assembly, &error);
    check(compiled && assembly.find(".global counter") != std::string::npos
        && assembly.find(".word 42") != std::string::npos
        && assembly.find(":lo12:counter") != std::string::npos,
        "global scalar storage and symbol-address lowering survive the source pipeline");
}

static void test_loop_source_to_assembly() {
    const char* source =
        "fn main() -> i32 { let x: i32 = 0; "
        "for x < 3 { x = x + 1; } return x; }";
    std::string assembly;
    CompilerPipelineError error{};
    const bool compiled = compile_to_string(source, &assembly, &error);
    check(compiled && assembly.find("b .Lmain_1") != std::string::npos
        && assembly.find("cbz") != std::string::npos,
        "source loop compiles to a backward branch and conditional exit");
}

static void test_semantic_error_is_reported() {
    const char* source = "fn main() -> i32 { return missing_name; }";
    std::string assembly;
    CompilerPipelineError error{};
    const bool compiled = compile_to_string(source, &assembly, &error);
    check(!compiled && error.stage == CompilerPipelineStage::NameResolution
        && !error.message.empty(),
        "source semantic failure stops compilation with a stage-specific diagnostic");
}

static void test_syntax_error_is_reported() {
    const char* source = "fn main( -> i32 { return 0; }";
    std::string assembly;
    CompilerPipelineError error{};
    const bool compiled = compile_to_string(source, &assembly, &error);
    check(!compiled && error.stage == CompilerPipelineStage::Parsing
        && !error.message.empty(),
        "source syntax failure stops compilation with a parser diagnostic");
}

int main() {
    test_arithmetic_source_to_assembly();
    test_direct_call_source_to_assembly();
    test_nine_argument_call_source_to_assembly();
    test_control_flow_source_to_assembly();
    test_global_data_source_to_assembly();
    test_loop_source_to_assembly();
    test_semantic_error_is_reported();
    test_syntax_error_is_reported();
    std::printf("\n%d tests, %d failures\n", tests_run, failures);
    return failures == 0 ? 0 : 1;
}
