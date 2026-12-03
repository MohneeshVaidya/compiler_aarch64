#include "sema_types.hpp"
#include "arena.hpp"

#include <cstdio>

static int tests_run = 0;
static int tests_failed = 0;

static void check(bool condition, const char* name) {
    ++tests_run;
    if (!condition) {
        ++tests_failed;
        std::printf("[FAIL] %s\n", name);
    }
    else {
        std::printf("[PASS] %s\n", name);
    }
}

int main() {
    Arena arena{};
    check(arena_init(&arena), "arena initialization");

    SemType* i32_a = nullptr;
    SemType* i32_b = nullptr;
    SemType* i64 = nullptr;
    SemType* u32 = nullptr;
    SemType* boolean = nullptr;
    SemType* void_type = nullptr;

    check(sema_type_make_primitive(&arena, PrimitiveType::I32, &i32_a),
          "construct i32 type A");
    check(sema_type_make_primitive(&arena, PrimitiveType::I32, &i32_b),
          "construct i32 type B");
    check(sema_type_make_primitive(&arena, PrimitiveType::I64, &i64),
          "construct i64 type");
    check(sema_type_make_primitive(&arena, PrimitiveType::U32, &u32),
          "construct u32 type");
    check(sema_type_make_primitive(&arena, PrimitiveType::Bool, &boolean),
          "construct bool type");
    check(sema_type_make_primitive(&arena, PrimitiveType::Void, &void_type),
          "construct void type");

    check(sema_type_equal(i32_a, i32_b), "primitive equality");
    check(!sema_type_equal(i32_a, i64), "different primitive types differ");
    check(!sema_type_equal(i32_a, nullptr), "null type is not equal");
    check(sema_type_is_integer(i32_a), "signed integer classification");
    check(sema_type_is_integer(u32), "unsigned integer classification");
    check(!sema_type_is_integer(boolean), "bool is not an integer type");
    check(!sema_type_is_integer(void_type), "void is not an integer type");
    check(sema_type_is_signed_integer(i32_a), "signed integer predicate");
    check(!sema_type_is_signed_integer(u32), "unsigned is not signed");
    check(sema_type_is_unsigned_integer(u32), "unsigned integer predicate");
    check(!sema_type_is_unsigned_integer(i32_a), "signed is not unsigned");

    SemType* pointer_i32_a = nullptr;
    SemType* pointer_i32_b = nullptr;
    SemType* pointer_i64 = nullptr;
    SemType* pointer_pointer_i32 = nullptr;

    check(sema_type_make_pointer(&arena, i32_a, &pointer_i32_a),
          "construct pointer to i32");
    check(sema_type_make_pointer(&arena, i32_b, &pointer_i32_b),
          "construct second pointer to i32");
    check(sema_type_make_pointer(&arena, i64, &pointer_i64),
          "construct pointer to i64");
    check(sema_type_make_pointer(&arena, pointer_i32_a, &pointer_pointer_i32),
          "construct nested pointer");

    check(sema_type_equal(pointer_i32_a, pointer_i32_b),
          "pointer equality uses pointee equality");
    check(!sema_type_equal(pointer_i32_a, pointer_i64),
          "pointers to different types differ");
    check(sema_type_is_pointer(pointer_i32_a), "pointer predicate");
    check(!sema_type_is_pointer(i32_a), "primitive is not pointer");
    check(!sema_type_equal(pointer_i32_a, pointer_pointer_i32),
          "pointer nesting depth matters");

    SemType* parameters_a[] = {i32_a, pointer_i32_a};
    SemType* parameters_b[] = {i32_b, pointer_i32_b};
    SemType* parameters_c[] = {i32_a};
    SemType* function_a = nullptr;
    SemType* function_b = nullptr;
    SemType* function_c = nullptr;
    SemType* function_no_parameters = nullptr;

    check(sema_type_make_function(
              &arena, parameters_a, 2, i64, &function_a),
          "construct function type A");
    check(sema_type_make_function(
              &arena, parameters_b, 2, i64, &function_b),
          "construct function type B");
    check(sema_type_make_function(
              &arena, parameters_c, 1, i64, &function_c),
          "construct function type C");
    check(sema_type_make_function(
              &arena, nullptr, 0, void_type, &function_no_parameters),
          "construct zero-parameter function type");

    check(sema_type_equal(function_a, function_b),
          "function signatures compare structurally");
    check(!sema_type_equal(function_a, function_c),
          "function parameter count matters");
    check(!sema_type_equal(function_a, function_no_parameters),
          "different function signatures differ");

    SemType* structure_a1 = nullptr;
    SemType* structure_a2 = nullptr;
    SemType* structure_b = nullptr;
    check(sema_type_make_struct(&arena, 1, &structure_a1),
          "construct structure identity 1 A");
    check(sema_type_make_struct(&arena, 1, &structure_a2),
          "construct structure identity 1 B");
    check(sema_type_make_struct(&arena, 2, &structure_b),
          "construct structure identity 2");
    check(sema_type_equal(structure_a1, structure_a2),
          "same structure identity compares equal");
    check(!sema_type_equal(structure_a1, structure_b),
          "different nominal structures differ");

    SemType* invalid = nullptr;
    check(!sema_type_make_pointer(nullptr, i32_a, &invalid),
          "pointer constructor rejects null arena");
    check(invalid == nullptr, "failed pointer construction clears output");
    check(!sema_type_make_pointer(&arena, nullptr, &invalid),
          "pointer constructor rejects null pointee");
    check(invalid == nullptr, "null pointee failure clears output");
    check(!sema_type_make_function(
              &arena, nullptr, 1, void_type, &invalid),
          "function constructor rejects missing parameter array");
    check(!sema_type_make_function(
              &arena, parameters_a, 2, nullptr, &invalid),
          "function constructor rejects null return type");

    arena_destroy(&arena);

    std::printf("\n%d/%d tests passed.\n", tests_run - tests_failed, tests_run);
    return tests_failed == 0 ? 0 : 1;
}
