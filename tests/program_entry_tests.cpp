#include "program_entry.hpp"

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

struct EntryFixture {
    Decl declaration{};
    Stmt body{};
    Decl* program_declarations[1]{};
    Program program{};
    SemRegisteredFunction functions[1]{};
    SemDeclarationContext declarations{};
    SemType return_type{};
};

static void fixture_init(
    EntryFixture* fixture,
    PrimitiveType return_type,
    std::size_t parameter_count,
    bool has_body
) {
    fixture->declaration.kind = DeclKind::Function;
    fixture->declaration.location = SourceLocation{1U, 1U, 0U};
    fixture->declaration.data.function.name = "main";
    fixture->declaration.data.function.parameter_count = parameter_count;
    fixture->declaration.data.function.parameters = nullptr;
    fixture->declaration.data.function.body = has_body ? &fixture->body : nullptr;
    fixture->program_declarations[0] = &fixture->declaration;
    fixture->program.declarations = fixture->program_declarations;
    fixture->program.declaration_count = 1U;
    fixture->return_type.kind = SemTypeKind::Primitive;
    fixture->return_type.data.primitive = return_type;
    fixture->functions[0] = SemRegisteredFunction{
        &fixture->declaration, nullptr, nullptr, parameter_count,
        &fixture->return_type
    };
    fixture->declarations.functions = fixture->functions;
    fixture->declarations.function_count = 1U;
}

static void test_i32_entry() {
    EntryFixture fixture{};
    fixture_init(&fixture, PrimitiveType::I32, 0U, true);
    ProgramEntryError error{};
    check(program_entry_validate(&fixture.program, &fixture.declarations, &error),
        "parameterless i32 main is accepted");
}

static void test_void_entry() {
    EntryFixture fixture{};
    fixture_init(&fixture, PrimitiveType::Void, 0U, true);
    ProgramEntryError error{};
    check(program_entry_validate(&fixture.program, &fixture.declarations, &error),
        "parameterless void main is accepted");
}

static void test_parameter_rejected() {
    EntryFixture fixture{};
    fixture_init(&fixture, PrimitiveType::I32, 1U, true);
    ProgramEntryError error{};
    check(!program_entry_validate(&fixture.program, &fixture.declarations, &error)
        && error.kind == ProgramEntryErrorKind::EntryPointHasParameters,
        "main with parameters is rejected");
}

static void test_invalid_return_rejected() {
    EntryFixture fixture{};
    fixture_init(&fixture, PrimitiveType::I64, 0U, true);
    ProgramEntryError error{};
    check(!program_entry_validate(&fixture.program, &fixture.declarations, &error)
        && error.kind == ProgramEntryErrorKind::InvalidEntryPointReturnType,
        "main with non-i32 non-void return type is rejected");
}

static void test_missing_definition_rejected() {
    EntryFixture fixture{};
    fixture_init(&fixture, PrimitiveType::I32, 0U, false);
    ProgramEntryError error{};
    check(!program_entry_validate(&fixture.program, &fixture.declarations, &error)
        && error.kind == ProgramEntryErrorKind::EntryPointHasNoDefinition,
        "main declaration without a definition is rejected");
}

static void test_missing_main_rejected() {
    EntryFixture fixture{};
    fixture_init(&fixture, PrimitiveType::I32, 0U, true);
    fixture.declaration.data.function.name = "worker";
    ProgramEntryError error{};
    check(!program_entry_validate(&fixture.program, &fixture.declarations, &error)
        && error.kind == ProgramEntryErrorKind::MissingEntryPoint,
        "program without main is rejected");
}

int main() {
    test_i32_entry();
    test_void_entry();
    test_parameter_rejected();
    test_invalid_return_rejected();
    test_missing_definition_rejected();
    test_missing_main_rejected();
    std::printf("%d/%d tests passed\n", tests_run - failures, tests_run);
    return failures == 0 ? 0 : 1;
}
