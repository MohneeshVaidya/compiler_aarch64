#include "arena.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>

static int tests_passed = 0;
static int tests_failed = 0;

static void check(bool condition, const char* test_name) {
    if (condition) {
        ++tests_passed;
        std::printf("[PASS] %s\n", test_name);
    } else {
        ++tests_failed;
        std::printf("[FAIL] %s\n", test_name);
    }
}

static bool initialize_arena(Arena* arena, const char* test_name) {
    bool result = arena_init(arena);

    if (!result) {
        check(false, test_name);
    }

    return result;
}

static bool is_aligned(
    const void* pointer,
    std::size_t alignment
) {
    const std::uintptr_t address =
    reinterpret_cast<std::uintptr_t>(pointer);

    return address % alignment == 0;
}

// ------------------------------------------------------------
// Initialization
// ------------------------------------------------------------

static void test_arena_initialization() {
    Arena arena{};

    bool result = arena_init(&arena);

    check(
        result &&
        arena.first == nullptr &&
        arena.current == nullptr &&
        arena.default_chunk_capacity == 64 * 1024,
        "arena initialization"
    );

    arena_destroy(&arena);
}

static void test_null_arena_initialization() {
    check(
        !arena_init(nullptr),
          "null arena initialization"
    );
}

// ------------------------------------------------------------
// Basic allocation
// ------------------------------------------------------------

static void test_basic_allocation() {
    Arena arena{};

    if (!initialize_arena(&arena, "basic allocation initialization")) {
        return;
    }

    void* memory = nullptr;

    bool result = arena_allocate(
        &arena,
        sizeof(std::uint64_t),
                                 alignof(std::uint64_t),
                                 &memory
    );

    bool valid = result && memory != nullptr;

    if (valid) {
        auto* value = static_cast<std::uint64_t*>(memory);

        *value = 123456789;
        valid = *value == 123456789;
    }

    check(valid, "basic allocation and memory access");

    arena_destroy(&arena);
}

static void test_multiple_allocations() {
    Arena arena{};

    if (!initialize_arena(&arena, "multiple allocation initialization")) {
        return;
    }

    void* first = nullptr;
    void* second = nullptr;
    void* third = nullptr;

    bool result =
    arena_allocate(&arena, 32, 8, &first) &&
    arena_allocate(&arena, 64, 16, &second) &&
    arena_allocate(&arena, 128, 32, &third);

    bool valid =
    result &&
    first != nullptr &&
    second != nullptr &&
    third != nullptr &&
    first != second &&
    second != third &&
    first != third &&
    is_aligned(first, 8) &&
    is_aligned(second, 16) &&
    is_aligned(third, 32);

    check(valid, "multiple allocations");

    arena_destroy(&arena);
}

// ------------------------------------------------------------
// Alignment
// ------------------------------------------------------------

static void test_alignment() {
    Arena arena{};

    if (!initialize_arena(&arena, "alignment initialization")) {
        return;
    }

    void* memory = nullptr;

    bool result = arena_allocate(
        &arena,
        128,
        64,
        &memory
    );

    check(
        result && memory != nullptr && is_aligned(memory, 64),
          "64-byte alignment"
    );

    arena_destroy(&arena);
}

static void test_over_aligned_allocation() {
    Arena arena{};

    if (!initialize_arena(&arena, "over-aligned allocation initialization")) {
        return;
    }

    void* memory = nullptr;

    constexpr std::size_t alignment = 256;

    bool result = arena_allocate(
        &arena,
        512,
        alignment,
        &memory
    );

    check(
        result &&
        memory != nullptr &&
        is_aligned(memory, alignment),
          "256-byte over-aligned allocation"
    );

    arena_destroy(&arena);
}

// ------------------------------------------------------------
// Chunk growth
// ------------------------------------------------------------

static void test_chunk_growth() {
    Arena arena{};

    if (!initialize_arena(&arena, "chunk growth initialization")) {
        return;
    }

    constexpr std::size_t allocation_size = 48 * 1024;

    void* first = nullptr;
    void* second = nullptr;

    bool first_result = arena_allocate(
        &arena,
        allocation_size,
        alignof(std::max_align_t),
                                       &first
    );

    if (!first_result) {
        check(false, "chunk growth preserves previous allocations");
        arena_destroy(&arena);
        return;
    }

    auto* first_bytes = static_cast<unsigned char*>(first);

    first_bytes[0] = 0xAB;
    first_bytes[allocation_size - 1] = 0xCD;

    bool second_result = arena_allocate(
        &arena,
        allocation_size,
        alignof(std::max_align_t),
                                        &second
    );

    bool valid =
    second_result &&
    second != nullptr &&
    second != first &&
    first_bytes[0] == 0xAB &&
    first_bytes[allocation_size - 1] == 0xCD;

    check(
        valid,
        "chunk growth preserves previous allocations"
    );

    arena_destroy(&arena);
}

static void test_large_allocation() {
    Arena arena{};

    if (!initialize_arena(&arena, "large allocation initialization")) {
        return;
    }

    constexpr std::size_t large_size = 1024 * 1024;

    void* memory = nullptr;

    bool result = arena_allocate(
        &arena,
        large_size,
        alignof(std::max_align_t),
                                 &memory
    );

    bool valid = result && memory != nullptr;

    if (valid) {
        auto* bytes = static_cast<unsigned char*>(memory);

        bytes[0] = 0x12;
        bytes[large_size - 1] = 0x34;

        valid =
        bytes[0] == 0x12 &&
        bytes[large_size - 1] == 0x34;
    }

    check(valid, "large allocation");

    arena_destroy(&arena);
}

// ------------------------------------------------------------
// Array allocation
// ------------------------------------------------------------

static void test_array_allocation() {
    Arena arena{};

    if (!initialize_arena(&arena, "array allocation initialization")) {
        return;
    }

    void* memory = nullptr;

    constexpr std::size_t count = 128;

    bool result = arena_allocate_array(
        &arena,
        count,
        sizeof(std::uint32_t),
                                       alignof(std::uint32_t),
                                       &memory
    );

    bool valid = result && memory != nullptr;

    if (valid) {
        auto* values = static_cast<std::uint32_t*>(memory);

        for (std::size_t i = 0; i < count; ++i) {
            values[i] = static_cast<std::uint32_t>(i * 10);
        }

        for (std::size_t i = 0; i < count; ++i) {
            if (values[i] != static_cast<std::uint32_t>(i * 10)) {
                valid = false;
                break;
            }
        }
    }

    check(valid, "array allocation and access");

    arena_destroy(&arena);
}

static void test_array_size_overflow() {
    Arena arena{};

    if (!initialize_arena(&arena, "array overflow initialization")) {
        return;
    }

    void* memory = nullptr;

    bool result = arena_allocate_array(
        &arena,
        std::numeric_limits<std::size_t>::max(),
                                       2,
                                       alignof(std::uint64_t),
                                       &memory
    );

    check(
        !result && memory == nullptr,
        "array allocation size overflow"
    );

    arena_destroy(&arena);
}

// ------------------------------------------------------------
// Zero-size allocations
// ------------------------------------------------------------

static void test_zero_size_allocation() {
    Arena arena{};

    if (!initialize_arena(&arena, "zero-size allocation initialization")) {
        return;
    }

    void* memory = nullptr;

    bool result = arena_allocate(
        &arena,
        0,
        alignof(std::uint32_t),
                                 &memory
    );

    check(
        result && memory == nullptr,
        "zero-size allocation"
    );

    arena_destroy(&arena);
}

static void test_zero_count_array() {
    Arena arena{};

    if (!initialize_arena(&arena, "zero-count array initialization")) {
        return;
    }

    void* memory = nullptr;

    bool result = arena_allocate_array(
        &arena,
        0,
        sizeof(std::uint32_t),
                                       alignof(std::uint32_t),
                                       &memory
    );

    check(
        result && memory == nullptr,
        "zero-count array allocation"
    );

    arena_destroy(&arena);
}

// ------------------------------------------------------------
// Invalid arguments
// ------------------------------------------------------------

static void test_invalid_alignment() {
    Arena arena{};

    if (!initialize_arena(&arena, "invalid alignment initialization")) {
        return;
    }

    void* memory = nullptr;

    bool result = arena_allocate(
        &arena,
        32,
        3,
        &memory
    );

    check(
        !result && memory == nullptr,
        "invalid non-power-of-two alignment"
    );

    arena_destroy(&arena);
}

static void test_zero_alignment() {
    Arena arena{};

    if (!initialize_arena(&arena, "zero alignment initialization")) {
        return;
    }

    void* memory = nullptr;

    bool result = arena_allocate(
        &arena,
        32,
        0,
        &memory
    );

    check(
        !result && memory == nullptr,
        "zero alignment rejected"
    );

    arena_destroy(&arena);
}

static void test_null_result_pointer() {
    Arena arena{};

    if (!initialize_arena(&arena, "null result initialization")) {
        return;
    }

    bool result = arena_allocate(
        &arena,
        32,
        alignof(std::uint32_t),
                                 nullptr
    );

    check(
        !result,
        "null allocation result pointer"
    );

    arena_destroy(&arena);
}

static void test_null_arena_allocation() {
    void* memory = nullptr;

    bool result = arena_allocate(
        nullptr,
        32,
        alignof(std::uint32_t),
                                 &memory
    );

    check(
        !result && memory == nullptr,
        "null arena allocation"
    );
}

// ------------------------------------------------------------
// Reset
// ------------------------------------------------------------

static void test_reset() {
    Arena arena{};

    if (!initialize_arena(&arena, "reset initialization")) {
        return;
    }

    constexpr std::size_t allocation_size = 48 * 1024;

    void* first = nullptr;
    void* second = nullptr;

    bool first_result = arena_allocate(
        &arena,
        allocation_size,
        alignof(std::max_align_t),
                                       &first
    );

    bool second_result = arena_allocate(
        &arena,
        allocation_size,
        alignof(std::max_align_t),
                                        &second
    );

    if (!first_result || !second_result) {
        check(false, "arena reset and reuse");
        arena_destroy(&arena);
        return;
    }

    arena_reset(&arena);

    void* after_reset = nullptr;

    bool reset_allocation = arena_allocate(
        &arena,
        allocation_size,
        alignof(std::max_align_t),
                                           &after_reset
    );

    bool valid =
    reset_allocation &&
    after_reset != nullptr &&
    after_reset == first;

    check(
        valid,
        "arena reset and reuse"
    );

    arena_destroy(&arena);
}

// ------------------------------------------------------------
// Destruction
// ------------------------------------------------------------

static void test_destroy() {
    Arena arena{};

    if (!initialize_arena(&arena, "destruction initialization")) {
        return;
    }

    void* memory = nullptr;

    bool result = arena_allocate(
        &arena,
        1024,
        alignof(std::max_align_t),
                                 &memory
    );

    if (!result || memory == nullptr) {
        check(false, "arena destruction");
        arena_destroy(&arena);
        return;
    }

    arena_destroy(&arena);

    check(
        arena.first == nullptr &&
        arena.current == nullptr &&
        arena.default_chunk_capacity == 0,
        "arena destruction"
    );
}

static void test_destroy_empty_arena() {
    Arena arena{};

    if (!initialize_arena(&arena, "empty arena initialization")) {
        return;
    }

    arena_destroy(&arena);

    check(
        arena.first == nullptr &&
        arena.current == nullptr,
        "destroy empty arena"
    );
}

// ------------------------------------------------------------
// Test runner
// ------------------------------------------------------------

int main() {
    std::printf("Running arena tests...\n\n");

    test_arena_initialization();
    test_null_arena_initialization();

    test_basic_allocation();
    test_multiple_allocations();

    test_alignment();
    test_over_aligned_allocation();

    test_chunk_growth();
    test_large_allocation();

    test_array_allocation();
    test_array_size_overflow();

    test_zero_size_allocation();
    test_zero_count_array();

    test_invalid_alignment();
    test_zero_alignment();
    test_null_result_pointer();
    test_null_arena_allocation();

    test_reset();

    test_destroy();
    test_destroy_empty_arena();

    std::printf("\n------------------------------\n");
    std::printf("Tests passed: %d\n", tests_passed);
    std::printf("Tests failed: %d\n", tests_failed);
    std::printf("------------------------------\n");

    return tests_failed == 0 ? 0 : 1;
}
