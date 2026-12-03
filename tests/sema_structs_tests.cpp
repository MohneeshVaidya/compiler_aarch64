#include "sema_structs.hpp"
#include "arena.hpp"

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <string_view>

static int tests_run = 0;
static int tests_failed = 0;

static void check(bool condition, std::string_view name) {
    ++tests_run;
    if (condition) {
        std::printf("[PASS] %.*s\n", static_cast<int>(name.size()), name.data());
    } else {
        ++tests_failed;
        std::printf("[FAIL] %.*s\n", static_cast<int>(name.size()), name.data());
    }
}

static bool make_primitive(Arena* arena, PrimitiveType kind, TypeNode** out) {
    return make_primitive_type(arena, SourceLocation{}, kind, out);
}

static bool make_named(Arena* arena, std::string_view name, TypeNode** out) {
    return make_named_type(arena, SourceLocation{}, name, out);
}

static bool make_pointer(Arena* arena, TypeNode* pointee, TypeNode** out) {
    return make_pointer_type(arena, SourceLocation{}, pointee, out);
}

int main() {
    Arena arena{};
    check(arena_init(&arena), "initialize arena");

    SemTypeContext types{};
    check(sema_type_context_init(&types, &arena), "initialize semantic type context");

    SemStructContext structs{};
    check(sema_struct_context_init(&structs, &types), "initialize structure context");

    SemType* node_type = nullptr;
    SemType* pair_type = nullptr;
    check(sema_type_register_struct(&types, "Node", &node_type, nullptr),
        "register Node identity");
    check(sema_type_register_struct(&types, "Pair", &pair_type, nullptr),
        "register Pair identity");

    TypeNode* i8 = nullptr;
    TypeNode* i32 = nullptr;
    TypeNode* i64 = nullptr;
    TypeNode* node_name = nullptr;
    TypeNode* node_pointer = nullptr;
    check(make_primitive(&arena, PrimitiveType::I8, &i8), "make i8 field syntax");
    check(make_primitive(&arena, PrimitiveType::I32, &i32), "make i32 field syntax");
    check(make_primitive(&arena, PrimitiveType::I64, &i64), "make i64 field syntax");
    check(make_named(&arena, "Node", &node_name), "make Node named type syntax");
    check(make_pointer(&arena, node_name, &node_pointer), "make Node pointer syntax");

    FieldDecl node_fields[2]{};
    check(make_field_decl("value", i32, SourceLocation{}, &node_fields[0]),
        "make Node value field");
    check(make_field_decl("next", node_pointer, SourceLocation{}, &node_fields[1]),
        "make Node next field");
    StructDeclData node_decl{"Node", node_fields, 2};
    check(sema_struct_define(&structs, &node_decl, nullptr),
        "define self-referential Node structure");

    std::size_t size = 0;
    std::size_t alignment = 0;
    check(sema_struct_get_layout(&structs, node_type, &size, &alignment, nullptr),
        "compute Node layout");
    check(size == 16 && alignment == 8, "Node layout has expected size and alignment");

    const SemStructField* value_field =
        sema_struct_lookup_field(&structs, node_type, "value");
    const SemStructField* next_field =
        sema_struct_lookup_field(&structs, node_type, "next");
    check(value_field != nullptr && value_field->offset == 0,
        "Node value field offset is zero");
    check(next_field != nullptr && next_field->offset == 8,
        "Node next pointer field offset is eight");
    check(sema_struct_lookup_field(&structs, node_type, "missing") == nullptr,
        "unknown field lookup returns null");

    FieldDecl pair_fields[3]{};
    check(make_field_decl("small", i8, SourceLocation{}, &pair_fields[0]),
        "make Pair small field");
    check(make_field_decl("wide", i64, SourceLocation{}, &pair_fields[1]),
        "make Pair wide field");
    check(make_field_decl("middle", i32, SourceLocation{}, &pair_fields[2]),
        "make Pair middle field");
    StructDeclData pair_decl{"Pair", pair_fields, 3};
    check(sema_struct_define(&structs, &pair_decl, nullptr),
        "define mixed-width Pair structure");
    check(sema_struct_get_layout(&structs, pair_type, &size, &alignment, nullptr),
        "compute Pair layout");
    check(size == 24 && alignment == 8, "Pair padding and final size are correct");
    const SemStructField* wide_field =
        sema_struct_lookup_field(&structs, pair_type, "wide");
    const SemStructField* middle_field =
        sema_struct_lookup_field(&structs, pair_type, "middle");
    check(wide_field != nullptr && wide_field->offset == 8,
        "Pair wide field aligned at offset eight");
    check(middle_field != nullptr && middle_field->offset == 16,
        "Pair middle field follows wide field");

    SemType* empty_type = nullptr;
    check(sema_type_register_struct(&types, "Empty", &empty_type, nullptr),
        "register empty structure");
    StructDeclData empty_decl{"Empty", nullptr, 0};
    check(sema_struct_define(&structs, &empty_decl, nullptr),
        "define empty structure");
    check(sema_struct_get_layout(&structs, empty_type, &size, &alignment, nullptr)
        && size == 0 && alignment == 1, "empty structure has zero size and alignment one");

    TypeNode* void_type = nullptr;
    check(make_primitive(&arena, PrimitiveType::Void, &void_type),
        "make void field syntax");
    FieldDecl invalid_fields[1]{};
    check(make_field_decl("bad", void_type, SourceLocation{}, &invalid_fields[0]),
        "make invalid void field");
    SemType* invalid_type = nullptr;
    check(sema_type_register_struct(&types, "Invalid", &invalid_type, nullptr),
        "register Invalid structure");
    StructDeclData invalid_decl{"Invalid", invalid_fields, 1};
    check(sema_struct_define(&structs, &invalid_decl, nullptr),
        "field declaration is recorded before layout validation");
    SemStructError error{};
    check(!sema_struct_get_layout(&structs, invalid_type, &size, &alignment, &error)
        && error.kind == SemStructErrorKind::InvalidFieldType,
        "void field rejected during layout");

    SemType* duplicate_type = nullptr;
    check(sema_type_register_struct(&types, "Duplicate", &duplicate_type, nullptr),
        "register Duplicate structure");
    FieldDecl duplicate_fields[2]{};
    check(make_field_decl("x", i32, SourceLocation{}, &duplicate_fields[0]),
        "make first duplicate field");
    check(make_field_decl("x", i32, SourceLocation{}, &duplicate_fields[1]),
        "make second duplicate field");
    StructDeclData duplicate_decl{"Duplicate", duplicate_fields, 2};
    check(!sema_struct_define(&structs, &duplicate_decl, &error)
        && error.kind == SemStructErrorKind::DuplicateField,
        "duplicate field names rejected");

    SemType* recursive_a = nullptr;
    SemType* recursive_b = nullptr;
    check(sema_type_register_struct(&types, "RecursiveA", &recursive_a, nullptr),
        "register RecursiveA");
    check(sema_type_register_struct(&types, "RecursiveB", &recursive_b, nullptr),
        "register RecursiveB");
    TypeNode* recursive_b_name = nullptr;
    TypeNode* recursive_a_name = nullptr;
    check(make_named(&arena, "RecursiveB", &recursive_b_name),
        "make RecursiveB field syntax");
    check(make_named(&arena, "RecursiveA", &recursive_a_name),
        "make RecursiveA field syntax");
    FieldDecl recursive_a_fields[1]{};
    FieldDecl recursive_b_fields[1]{};
    check(make_field_decl("b", recursive_b_name, SourceLocation{}, &recursive_a_fields[0]),
        "make recursive A field");
    check(make_field_decl("a", recursive_a_name, SourceLocation{}, &recursive_b_fields[0]),
        "make recursive B field");
    StructDeclData recursive_a_decl{"RecursiveA", recursive_a_fields, 1};
    StructDeclData recursive_b_decl{"RecursiveB", recursive_b_fields, 1};
    check(sema_struct_define(&structs, &recursive_a_decl, nullptr),
        "define RecursiveA");
    check(sema_struct_define(&structs, &recursive_b_decl, nullptr),
        "define RecursiveB");
    check(!sema_struct_get_layout(&structs, recursive_a, &size, &alignment, &error)
        && error.kind == SemStructErrorKind::RecursiveValueType,
        "mutually recursive by-value structures rejected");

    check(!sema_struct_context_init(nullptr, &types),
        "null structure context rejected");
    check(!sema_struct_context_init(&structs, nullptr),
        "null type context rejected");

    arena_destroy(&arena);

    std::printf("\n%d/%d tests passed.\n", tests_run - tests_failed, tests_run);
    return tests_failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
