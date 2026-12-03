#ifndef TOKEN_HPP
#define TOKEN_HPP

#include <cstdint>
#include <string_view>

enum class TokenKind : std::uint16_t {
    // Special tokens
    EndOfFile,
    Invalid,

    // Identifiers and literals
    Identifier,
    IntegerLiteral,

    // Keywords
    KwLet,
    KwConst,
    KwFn,
    KwIf,
    KwElse,
    KwFor,
    KwBreak,
    KwContinue,
    KwReturn,
    KwType,
    KwStruct,
    KwSizeof,

    // Boolean and null literals
    KwTrue,
    KwFalse,
    KwNullptr,

    // Primitive types
    KwI8,
    KwI16,
    KwI32,
    KwI64,
    KwU8,
    KwU16,
    KwU32,
    KwU64,
    KwBool,
    KwVoid,

    // Arithmetic operators
    Plus,
    Minus,
    Star,
    Slash,
    Percent,

    // Bitwise operators
    Ampersand,
    Pipe,
    Caret,
    Tilde,
    ShiftLeft,
    ShiftRight,

    // Comparison operators
    EqualEqual,
    BangEqual,
    Less,
    Greater,
    LessEqual,
    GreaterEqual,

    // Logical operators
    LogicalAnd,
    LogicalOr,
    Bang,

    // Assignment operator
    Equal,

    // Punctuation
    LeftParen,
    RightParen,
    LeftBrace,
    RightBrace,
    Colon,
    Semicolon,
    Comma,
    Dot,

    // Function type and return syntax
    Arrow
};

[[nodiscard]]
const char* token_kind_name(TokenKind kind);

struct SourceLocation {
    std::uint32_t line;
    std::uint32_t column;
    std::uint32_t offset;
};

struct Token {
    TokenKind kind;
    std::string_view text;
    SourceLocation location;
};

#endif
