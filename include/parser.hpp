#ifndef PARSER_HPP
#define PARSER_HPP

#include "ast.hpp"
#include "token.hpp"

#include <cstddef>
#include <string_view>

struct Arena;

struct ParserError {
    SourceLocation location;
    std::string_view message;
};

struct Parser {
    const Token* tokens;
    std::size_t token_count;

    std::size_t position;

    Arena* arena;

    std::string_view* type_names;
    std::size_t type_name_count;
    std::size_t type_name_capacity;

    ParserError error;
    bool has_error;
};


[[nodiscard]]
bool parser_init(
    Parser* parser,
    const Token* tokens,
    std::size_t token_count,
    Arena* arena
);


[[nodiscard]]
bool parse_program(
    Parser* parser,
    Program* program
);

#endif // PARSER_HPP
