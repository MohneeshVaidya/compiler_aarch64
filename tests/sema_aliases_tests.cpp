#include "sema_aliases.hpp"
#include "arena.hpp"

#include <cstdio>
#include <string_view>

static int tests_run = 0;
static int tests_failed = 0;

static void check(bool condition, const char* name) {
    ++tests_run;
    if (!condition) {
        ++tests_failed;
        std::printf("[FAIL] %s\n", name);
    } else {
        std::printf("[PASS] %s\n", name);
    }
}

static TypeNode make_primitive(PrimitiveType primitive) {
    TypeNode type{};
    type.kind = TypeKind::Primitive;
    type.data.primitive = primitive;
    return type;
}

static TypeNode make_named(std::string_view name) {
    TypeNode type{};
    type.kind = TypeKind::Named;
    type.data.named.name = name;
    return type;
}

static TypeNode make_pointer(TypeNode* pointee) {
    TypeNode type{};
    type.kind = TypeKind::Pointer;
    type.data.pointer.pointee = pointee;
    return type;
}

static TypeNode make_function(
    TypeNode** parameters,
    std::size_t parameter_count,
    TypeNode* return_type
) {
    TypeNode type{};
    type.kind = TypeKind::Function;
    type.data.function.parameter_types = parameters;
    type.data.function.parameter_count = parameter_count;
    type.data.function.return_type = return_type;
    return type;
}

int main() {
    Arena arena{};
    check(arena_init(&arena), "arena initialization");

    SemTypeContext context{};
    check(sema_type_context_init(&context, &arena), "initialize semantic type context");

    TypeNode u64_syntax = make_primitive(PrimitiveType::U64);
    SemType* user_id = nullptr;
    SemTypeError error{};
    check(sema_type_register_alias(&context, "UserID", &u64_syntax,
              &user_id, &error), "register primitive alias");
    check(user_id != nullptr && user_id->kind == SemTypeKind::Primitive
              && user_id->data.primitive == PrimitiveType::U64,
          "primitive alias resolves to underlying type");

    TypeNode user_id_syntax = make_named("UserID");
    SemType* file_id = nullptr;
    check(sema_type_register_alias(&context, "FileID", &user_id_syntax,
              &file_id, &error), "register alias to earlier alias");
    check(sema_type_equal(user_id, file_id), "alias chain is transparent");

    TypeNode i32_syntax = make_primitive(PrimitiveType::I32);
    TypeNode pointer_i32_syntax = make_pointer(&i32_syntax);
    SemType* pointer_i32 = nullptr;
    check(sema_type_resolve(&context, &pointer_i32_syntax,
              &pointer_i32, &error), "resolve pointer type");
    check(pointer_i32 != nullptr && pointer_i32->kind == SemTypeKind::Pointer
              && pointer_i32->data.pointer.pointee->data.primitive == PrimitiveType::I32,
          "pointer type resolves its pointee");

    TypeNode user_handle_target = make_pointer(&user_id_syntax);
    SemType* user_handle = nullptr;
    check(sema_type_register_alias(&context, "UserHandle", &user_handle_target,
              &user_handle, &error), "register pointer alias");
    check(user_handle != nullptr && user_handle->kind == SemTypeKind::Pointer
              && sema_type_equal(user_handle->data.pointer.pointee, user_id),
          "pointer alias resolves through alias target");

    SemType* structure_type = nullptr;
    check(sema_type_register_struct(&context, "Node", &structure_type, &error),
          "register nominal structure type name");
    TypeNode node_syntax = make_named("Node");
    SemType* resolved_node = nullptr;
    check(sema_type_resolve(&context, &node_syntax, &resolved_node, &error),
          "resolve registered structure name");
    check(resolved_node == structure_type, "structure name preserves nominal identity");

    TypeNode node_pointer_target = make_pointer(&node_syntax);
    SemType* node_pointer_alias = nullptr;
    check(sema_type_register_alias(&context, "NodePointer", &node_pointer_target,
              &node_pointer_alias, &error), "alias can refer to earlier structure");
    check(node_pointer_alias != nullptr
              && node_pointer_alias->kind == SemTypeKind::Pointer
              && node_pointer_alias->data.pointer.pointee == structure_type,
          "structure pointer alias preserves structure identity");

    TypeNode missing_syntax = make_named("NotDeclared");
    SemType* missing_type = nullptr;
    check(!sema_type_resolve(&context, &missing_syntax, &missing_type, &error),
          "reject unknown type name");
    check(error.kind == SemTypeErrorKind::UnknownTypeName,
          "unknown type reports correct error");
    check(missing_type == nullptr, "failed named type resolution clears output");

    TypeNode forward_syntax = make_named("LaterAlias");
    SemType* forward_result = nullptr;
    check(!sema_type_register_alias(&context, "EarlierAlias", &forward_syntax,
              &forward_result, &error), "reject reference to later alias");
    check(error.kind == SemTypeErrorKind::UnknownTypeName,
          "forward alias reference reports unknown type");
    check(sema_type_lookup_name(&context, "EarlierAlias") == nullptr,
          "failed alias registration leaves no entry");

    TypeNode self_name = make_named("Recursive");
    TypeNode self_pointer = make_pointer(&self_name);
    SemType* recursive_result = nullptr;
    check(!sema_type_register_alias(&context, "Recursive", &self_pointer,
              &recursive_result, &error), "reject self-referential pointer alias");
    check(error.kind == SemTypeErrorKind::CircularTypeAlias,
          "circular alias reports correct error");
    check(sema_type_lookup_name(&context, "Recursive") == nullptr,
          "failed circular alias leaves no entry");

    TypeNode duplicate_syntax = make_primitive(PrimitiveType::I32);
    SemType* duplicate_result = nullptr;
    check(!sema_type_register_alias(&context, "UserID", &duplicate_syntax,
              &duplicate_result, &error), "reject duplicate type name");
    check(error.kind == SemTypeErrorKind::DuplicateTypeName,
          "duplicate name reports correct error");

    TypeNode* function_parameters[] = {&user_id_syntax, &i32_syntax};
    TypeNode function_syntax = make_function(function_parameters, 2, &u64_syntax);
    SemType* function_type = nullptr;
    check(sema_type_resolve(&context, &function_syntax, &function_type, &error),
          "resolve function type containing aliases");
    check(function_type != nullptr && function_type->kind == SemTypeKind::Function
              && function_type->data.function.parameter_count == 2
              && sema_type_equal(function_type->data.function.parameter_types[0], user_id)
              && function_type->data.function.return_type->data.primitive == PrimitiveType::U64,
          "function type resolves all nested type names");

    TypeNode no_parameters_function = make_function(nullptr, 0, &u64_syntax);
    SemType* no_parameters_type = nullptr;
    check(sema_type_resolve(&context, &no_parameters_function,
              &no_parameters_type, &error), "resolve zero-parameter function type");
    check(no_parameters_type != nullptr
              && no_parameters_type->data.function.parameter_count == 0,
          "zero-parameter function has empty parameter list");

    SemTypeContext invalid_context{};
    check(!sema_type_context_init(&invalid_context, nullptr),
          "context rejects null arena");
    check(invalid_context.arena == nullptr, "failed context initialization is cleared");

    SemType* invalid_result = nullptr;
    check(!sema_type_register_alias(nullptr, "Bad", &i32_syntax,
              &invalid_result, &error), "alias registration rejects null context");
    check(invalid_result == nullptr, "null-context failure clears output");

    arena_destroy(&arena);

    std::printf("\n%d/%d tests passed.\n", tests_run - tests_failed, tests_run);
    return tests_failed == 0 ? 0 : 1;
}
