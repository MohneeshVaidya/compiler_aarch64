#include "lexer.hpp"

#include <limits>

// ------------------------------------------------------------
// Character access
// ------------------------------------------------------------

static bool is_at_end(const Lexer* lexer) {
    return lexer->position >= lexer->source.size();
}

static char peek(const Lexer* lexer) {
    if (is_at_end(lexer)) {
        return '\0';
    }

    return lexer->source[lexer->position];
}

static char advance(Lexer* lexer) {
    char c = lexer->source[lexer->position];

    ++lexer->position;

    if (c == '\r') {
        // Treat CRLF as a single newline.
        if (!is_at_end(lexer) && peek(lexer) == '\n') {
            ++lexer->position;
        }

        ++lexer->line;
        lexer->column = 1;
    }
    else if (c == '\n') {
        ++lexer->line;
        lexer->column = 1;
    }
    else {
        ++lexer->column;
    }

    return c;
}

static bool match(Lexer* lexer, char expected) {
    if (is_at_end(lexer)) {
        return false;
    }

    if (peek(lexer) != expected) {
        return false;
    }

    advance(lexer);

    return true;
}

// ------------------------------------------------------------
// Character classification
// ------------------------------------------------------------

static bool is_alpha(char c) {
    return (c >= 'a' && c <= 'z')
        || (c >= 'A' && c <= 'Z')
        || c == '_';
}

static bool is_digit(char c) {
    return c >= '0' && c <= '9';
}

static bool is_alphanumeric(char c) {
    return is_alpha(c) || is_digit(c);
}

static bool is_whitespace(char c) {
    return c == ' '
        || c == '\t'
        || c == '\n'
        || c == '\r'
        || c == '\v'
        || c == '\f';
}

// ------------------------------------------------------------
// Source locations
// ------------------------------------------------------------

static SourceLocation current_location(const Lexer* lexer) {
    return {
        lexer->line,
        lexer->column,
        static_cast<std::uint32_t>(lexer->position)
    };
}

// ------------------------------------------------------------
// Error handling
// ------------------------------------------------------------

static void set_error(
    Lexer* lexer,
    LexerError* error,
    SourceLocation location,
    std::string_view message
) {
    if (error != nullptr) {
        error->location = location;
        error->message = message;
    }

    lexer->tokens.clear();
}

// ------------------------------------------------------------
// Token creation
// ------------------------------------------------------------

static void add_token(
    Lexer* lexer,
    TokenKind kind,
    std::size_t start,
    SourceLocation location
) {
    std::size_t length = lexer->position - start;

    Token token{
        kind,
        lexer->source.substr(start, length),
        location
    };

    lexer->tokens.push_back(token);
}

// ------------------------------------------------------------
// Keyword recognition
// ------------------------------------------------------------

static TokenKind keyword_kind(std::string_view text) {
    if (text == "let")      return TokenKind::KwLet;
    if (text == "const")    return TokenKind::KwConst;
    if (text == "fn")       return TokenKind::KwFn;
    if (text == "if")       return TokenKind::KwIf;
    if (text == "else")     return TokenKind::KwElse;
    if (text == "for")      return TokenKind::KwFor;
    if (text == "break")    return TokenKind::KwBreak;
    if (text == "continue") return TokenKind::KwContinue;
    if (text == "return")   return TokenKind::KwReturn;
    if (text == "type")     return TokenKind::KwType;
    if (text == "struct")   return TokenKind::KwStruct;
    if (text == "sizeof")   return TokenKind::KwSizeof;

    if (text == "true")     return TokenKind::KwTrue;
    if (text == "false")    return TokenKind::KwFalse;
    if (text == "nullptr")  return TokenKind::KwNullptr;

    if (text == "i8")       return TokenKind::KwI8;
    if (text == "i16")      return TokenKind::KwI16;
    if (text == "i32")      return TokenKind::KwI32;
    if (text == "i64")      return TokenKind::KwI64;

    if (text == "u8")       return TokenKind::KwU8;
    if (text == "u16")      return TokenKind::KwU16;
    if (text == "u32")      return TokenKind::KwU32;
    if (text == "u64")      return TokenKind::KwU64;

    if (text == "bool")     return TokenKind::KwBool;
    if (text == "void")     return TokenKind::KwVoid;

    return TokenKind::Identifier;
}


// ------------------------------------------------------------
// Whitespace and comments
// ------------------------------------------------------------

static bool skip_line_comment(Lexer* lexer) {
    // Consume "//".
    advance(lexer);
    advance(lexer);

    while (!is_at_end(lexer)) {
        char c = peek(lexer);

        if (c == '\n' || c == '\r') {
            break;
        }

        advance(lexer);
    }

    return true;
}

static bool skip_block_comment(
    Lexer* lexer,
    LexerError* error,
    SourceLocation location
) {
    // Consume "/*".
    advance(lexer);
    advance(lexer);

    while (!is_at_end(lexer)) {
        if (peek(lexer) == '*'
            && lexer->position + 1 < lexer->source.size()
            && lexer->source[lexer->position + 1] == '/') {

            // Consume "*/".
            advance(lexer);
        advance(lexer);

        return true;
            }

            advance(lexer);
    }

    set_error(
        lexer,
        error,
        location,
        "Unterminated block comment."
    );

    return false;
}

static bool skip_trivia(Lexer* lexer, LexerError* error) {
    while (!is_at_end(lexer)) {
        char c = peek(lexer);

        if (is_whitespace(c)) {
            advance(lexer);
            continue;
        }

        if (c == '/'
            && lexer->position + 1 < lexer->source.size()) {

            char next = lexer->source[lexer->position + 1];

        if (next == '/') {
            skip_line_comment(lexer);
            continue;
        }

        if (next == '*') {
            SourceLocation location = current_location(lexer);

            if (!skip_block_comment(lexer, error, location)) {
                return false;
            }

            continue;
        }
            }

            break;
    }

    return true;
}


// ------------------------------------------------------------
// Identifier scanning
// ------------------------------------------------------------

static void scan_identifier(Lexer* lexer) {
    std::size_t start = lexer->position;
    SourceLocation location = current_location(lexer);

    advance(lexer);

    while (!is_at_end(lexer) && is_alphanumeric(peek(lexer))) {
        advance(lexer);
    }

    std::string_view text = lexer->source.substr(
        start,
        lexer->position - start
    );

    TokenKind kind = keyword_kind(text);

    add_token(lexer, kind, start, location);
}

// ------------------------------------------------------------
// Integer literal scanning
// ------------------------------------------------------------

static void scan_integer_literal(Lexer* lexer) {
    std::size_t start = lexer->position;
    SourceLocation location = current_location(lexer);

    while (!is_at_end(lexer) && is_digit(peek(lexer))) {
        advance(lexer);
    }

    add_token(
        lexer,
        TokenKind::IntegerLiteral,
        start,
        location
    );
}

// ------------------------------------------------------------
// Operator and punctuation scanning
// ------------------------------------------------------------

static bool scan_operator(
    Lexer* lexer,
    LexerError* error,
    std::size_t start,
    SourceLocation location
) {
    char c = advance(lexer);

    TokenKind kind = TokenKind::Invalid;

    switch (c) {
        case '+':
            kind = TokenKind::Plus;
            break;

        case '-':
            kind = match(lexer, '>')
                ? TokenKind::Arrow
                : TokenKind::Minus;
            break;

        case '*':
            kind = TokenKind::Star;
            break;

        case '/':
            kind = TokenKind::Slash;
            break;

        case '%':
            kind = TokenKind::Percent;
            break;

        case '&':
            kind = match(lexer, '&')
                ? TokenKind::LogicalAnd
                : TokenKind::Ampersand;
            break;

        case '|':
            kind = match(lexer, '|')
                ? TokenKind::LogicalOr
                : TokenKind::Pipe;
            break;

        case '^':
            kind = TokenKind::Caret;
            break;

        case '~':
            kind = TokenKind::Tilde;
            break;

        case '=':
            kind = match(lexer, '=')
                ? TokenKind::EqualEqual
                : TokenKind::Equal;
            break;

        case '!':
            kind = match(lexer, '=')
                ? TokenKind::BangEqual
                : TokenKind::Bang;
            break;

        case '<':
            if (match(lexer, '=')) {
                kind = TokenKind::LessEqual;
            }
            else if (match(lexer, '<')) {
                kind = TokenKind::ShiftLeft;
            }
            else {
                kind = TokenKind::Less;
            }
            break;

        case '>':
            if (match(lexer, '=')) {
                kind = TokenKind::GreaterEqual;
            }
            else if (match(lexer, '>')) {
                kind = TokenKind::ShiftRight;
            }
            else {
                kind = TokenKind::Greater;
            }
            break;

        case '(':
            kind = TokenKind::LeftParen;
            break;

        case ')':
            kind = TokenKind::RightParen;
            break;

        case '{':
            kind = TokenKind::LeftBrace;
            break;

        case '}':
            kind = TokenKind::RightBrace;
            break;

        case ':':
            kind = TokenKind::Colon;
            break;

        case ';':
            kind = TokenKind::Semicolon;
            break;

        case ',':
            kind = TokenKind::Comma;
            break;

        case '.':
            kind = TokenKind::Dot;
            break;

        default:
            set_error(
                lexer,
                error,
                location,
                "Invalid character in source."
            );

            return false;
    }

    add_token(lexer, kind, start, location);

    return true;
}

// ------------------------------------------------------------
// Main tokenization
// ------------------------------------------------------------

[[nodiscard]]
bool tokenize(Lexer* lexer, LexerError* error) {
    if (error != nullptr) {
        *error = {};
    }

    if (lexer == nullptr) {
        if (error != nullptr) {
            error->location = {1, 1, 0};
            error->message = "Invalid lexer state.";
        }

        return false;
    }

    lexer->tokens.clear();

    lexer->position = 0;
    lexer->line = 1;
    lexer->column = 1;

    // SourceLocation uses uint32_t for offsets.
    constexpr std::size_t max_source_size =
        static_cast<std::size_t>(
            std::numeric_limits<std::uint32_t>::max()
        ) - 1;

    if (lexer->source.size() > max_source_size) {
        set_error(
            lexer,
            error,
            {1, 1, 0},
            "Source file is too large."
        );

        return false;
    }

    while (!is_at_end(lexer)) {
        if (!skip_trivia(lexer, error)) {
            return false;
        }

        if (is_at_end(lexer)) {
            break;
        }

        std::size_t start = lexer->position;
        SourceLocation location = current_location(lexer);

        char c = peek(lexer);

        if (is_alpha(c)) {
            scan_identifier(lexer);
        }
        else if (is_digit(c)) {
            scan_integer_literal(lexer);
        }
        else {
            if (!scan_operator(
                    lexer,
                    error,
                    start,
                    location
                )) {
                return false;
            }
        }
    }

    // Always terminate the token stream with EOF.
    SourceLocation location = current_location(lexer);

    add_token(
        lexer,
        TokenKind::EndOfFile,
        lexer->position,
        location
    );

    return true;
}
