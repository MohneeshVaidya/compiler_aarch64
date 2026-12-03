
#ifndef ARENA_HPP
#define ARENA_HPP
#include <cstddef>

struct ArenaChunk;

struct Arena {
    ArenaChunk* first;
    ArenaChunk* current;
    std::size_t default_chunk_capacity;
};

[[nodiscard]]
bool arena_init(Arena* arena);

[[nodiscard]]
bool arena_allocate(
    Arena* arena,
    std::size_t size,
    std::size_t alignment,
    void** result
);

[[nodiscard]]
bool arena_allocate_array(
    Arena* arena,
    std::size_t count,
    std::size_t element_size,
    std::size_t alignment,
    void** result
);

void arena_reset(Arena* arena);

void arena_destroy(Arena* arena);

#endif
