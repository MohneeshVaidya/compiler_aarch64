#include "arena.hpp"

#include <cstddef>
#include <cstdlib>
#include <limits>
#include <memory>

struct alignas(std::max_align_t) ArenaChunk {
    ArenaChunk* next;
    std::size_t capacity;
    std::size_t used;
};

static constexpr std::size_t DEFAULT_CHUNK_CAPACITY = 64 * 1024;

static bool is_valid_alignment(std::size_t alignment) {
    return alignment != 0 &&
    (alignment & (alignment - 1)) == 0;
}

static unsigned char* chunk_data(ArenaChunk* chunk) {
    return reinterpret_cast<unsigned char*>(chunk + 1);
}

static bool allocate_from_chunk(
    ArenaChunk* chunk,
    std::size_t size,
    std::size_t alignment,
    void** result
) {
    unsigned char* base = chunk_data(chunk) + chunk->used;
    std::size_t available = chunk->capacity - chunk->used;

    void* aligned = base;

    if (std::align(alignment, size, aligned, available) == nullptr) {
        return false;
    }

    unsigned char* allocation =
    static_cast<unsigned char*>(aligned);

    std::size_t offset =
    static_cast<std::size_t>(allocation - chunk_data(chunk));

    chunk->used = offset + size;
    *result = allocation;

    return true;
}

static bool create_chunk(
    Arena* arena,
    std::size_t size,
    std::size_t alignment
) {
    std::size_t capacity = arena->default_chunk_capacity;

    if (size > capacity) {
        capacity = size;
    }

    const std::size_t alignment_padding = alignment - 1;

    if (capacity >
        std::numeric_limits<std::size_t>::max() - alignment_padding) {
        return false;
        }

        capacity += alignment_padding;

    if (capacity >
        std::numeric_limits<std::size_t>::max() - sizeof(ArenaChunk)) {
        return false;
        }

        std::size_t allocation_size = sizeof(ArenaChunk) + capacity;

    void* memory = std::malloc(allocation_size);

    if (memory == nullptr) {
        return false;
    }

    ArenaChunk* chunk = static_cast<ArenaChunk*>(memory);

    chunk->next = nullptr;
    chunk->capacity = capacity;
    chunk->used = 0;

    if (arena->first == nullptr) {
        arena->first = chunk;
    } else {
        arena->current->next = chunk;
    }

    arena->current = chunk;

    return true;
}

bool arena_init(Arena* arena) {
    if (arena == nullptr) {
        return false;
    }

    arena->first = nullptr;
    arena->current = nullptr;
    arena->default_chunk_capacity = DEFAULT_CHUNK_CAPACITY;

    return true;
}

bool arena_allocate(
    Arena* arena,
    std::size_t size,
    std::size_t alignment,
    void** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (arena == nullptr || !is_valid_alignment(alignment)) {
        return false;
    }

    if (size == 0) {
        return true;
    }

    if (arena->current != nullptr &&
        allocate_from_chunk(
            arena->current,
            size,
            alignment,
            result
        )) {
        return true;
        }

        if (!create_chunk(arena, size, alignment)) {
            return false;
        }

        return allocate_from_chunk(
            arena->current,
            size,
            alignment,
            result
        );
}

bool arena_allocate_array(
    Arena* arena,
    std::size_t count,
    std::size_t element_size,
    std::size_t alignment,
    void** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (count == 0 || element_size == 0) {
        return true;
    }

    if (count >
        std::numeric_limits<std::size_t>::max() / element_size) {
        return false;
        }

        const std::size_t total_size = count * element_size;

    return arena_allocate(
        arena,
        total_size,
        alignment,
        result
    );
}

void arena_reset(Arena* arena) {
    if (arena == nullptr) {
        return;
    }

    if (arena->first == nullptr) {
        arena->current = nullptr;
        return;
    }

    ArenaChunk* chunk = arena->first->next;

    while (chunk != nullptr) {
        ArenaChunk* next = chunk->next;
        std::free(chunk);
        chunk = next;
    }

    arena->first->next = nullptr;
    arena->first->used = 0;
    arena->current = arena->first;
}

void arena_destroy(Arena* arena) {
    if (arena == nullptr) {
        return;
    }

    ArenaChunk* chunk = arena->first;

    while (chunk != nullptr) {
        ArenaChunk* next = chunk->next;
        std::free(chunk);
        chunk = next;
    }

    arena->first = nullptr;
    arena->current = nullptr;
    arena->default_chunk_capacity = 0;
}
