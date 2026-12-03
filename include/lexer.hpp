#ifndef LEXER_HPP
#define LEXER_HPP

#include "token.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

struct Lexer {
    std::string_view source;

    std::size_t position;

    std::uint32_t line;
    std::uint32_t column;

    std::vector<Token> tokens;
};

struct LexerError {
    SourceLocation location;
    std::string_view message;
};

[[nodiscard]]
bool tokenize(
    Lexer* lexer,
    LexerError* error
);

#endif
