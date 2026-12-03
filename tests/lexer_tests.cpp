
#include "lexer.hpp"
#include "token.hpp"

#include <cstddef>
#include <cstdio>
#include <initializer_list>
#include <string_view>

// ------------------------------------------------------------
// Test infrastructure
// ------------------------------------------------------------

struct ExpectedToken {
    TokenKind kind;
    std::string_view text;
};

static int tests_passed = 0;
static int tests_failed = 0;

static void report_result(std::string_view name, bool passed) {
    if (passed) {
        std::printf("[PASS] %.*s\n",
                    static_cast<int>(name.size()), name.data());

        ++tests_passed;
    }
    else {
        std::printf("[FAIL] %.*s\n",
                    static_cast<int>(name.size()), name.data());

        ++tests_failed;
    }
}

static bool check_tokens(
    std::string_view source,
    std::initializer_list<ExpectedToken> expected
) {
    Lexer lexer{
        source,
        0,
        1,
        1,
        {}
    };

    LexerError error{};

    if (!tokenize(&lexer, &error)) {
        std::printf("  Unexpected lexer error: %.*s\n",
                    static_cast<int>(error.message.size()),
                    error.message.data());

        return false;
    }

    if (lexer.tokens.size() != expected.size()) {
        std::printf(
            "  Expected %zu tokens, got %zu tokens.\n",
            expected.size(),
                    lexer.tokens.size()
        );

        return false;
    }

    std::size_t index = 0;

    for (const ExpectedToken& expected_token : expected) {
        const Token& actual_token = lexer.tokens[index];

        if (actual_token.kind != expected_token.kind
            || actual_token.text != expected_token.text) {

            std::printf(
                "  Token %zu mismatch. Expected %s '%.*s', got %s '%.*s'.\n",
                index,
                token_kind_name(expected_token.kind),
                        static_cast<int>(expected_token.text.size()),
                        expected_token.text.data(),
                        token_kind_name(actual_token.kind),
                        static_cast<int>(actual_token.text.size()),
                        actual_token.text.data()
            );

            return false;
            }

            ++index;
    }

    return true;
}

static bool check_token_location(
    std::string_view source,
    std::size_t token_index,
    SourceLocation expected
) {
    Lexer lexer{
        source,
        0,
        1,
        1,
        {}
    };

    LexerError error{};

    if (!tokenize(&lexer, &error)) {
        return false;
    }

    if (token_index >= lexer.tokens.size()) {
        return false;
    }

    const SourceLocation actual =
    lexer.tokens[token_index].location;

    return actual.line == expected.line
    && actual.column == expected.column
    && actual.offset == expected.offset;
}

// ------------------------------------------------------------
// Keywords
// ------------------------------------------------------------

static void test_keywords() {
    const std::string_view source =
    "let const fn if else for break continue return type struct sizeof "
    "true false nullptr "
    "i8 i16 i32 i64 "
    "u8 u16 u32 u64 "
    "bool void";

    report_result(
        "Keywords",
        check_tokens(source, {
            {TokenKind::KwLet, "let"},
            {TokenKind::KwConst, "const"},
            {TokenKind::KwFn, "fn"},
            {TokenKind::KwIf, "if"},
            {TokenKind::KwElse, "else"},
            {TokenKind::KwFor, "for"},
            {TokenKind::KwBreak, "break"},
            {TokenKind::KwContinue, "continue"},
            {TokenKind::KwReturn, "return"},
            {TokenKind::KwType, "type"},
            {TokenKind::KwStruct, "struct"},
            {TokenKind::KwSizeof, "sizeof"},

            {TokenKind::KwTrue, "true"},
            {TokenKind::KwFalse, "false"},
            {TokenKind::KwNullptr, "nullptr"},

            {TokenKind::KwI8, "i8"},
            {TokenKind::KwI16, "i16"},
            {TokenKind::KwI32, "i32"},
            {TokenKind::KwI64, "i64"},

            {TokenKind::KwU8, "u8"},
            {TokenKind::KwU16, "u16"},
            {TokenKind::KwU32, "u32"},
            {TokenKind::KwU64, "u64"},

            {TokenKind::KwBool, "bool"},
            {TokenKind::KwVoid, "void"},

            {TokenKind::EndOfFile, ""}
        })
    );
}

// ------------------------------------------------------------
// Identifiers and integer literals
// ------------------------------------------------------------

static void test_identifiers_and_integers() {
    const std::string_view source =
    "alpha _value value2 letter let_value alloc free 0 42 987654";

            report_result(
                "Identifiers and integer literals",
                check_tokens(source, {
                    {TokenKind::Identifier, "alpha"},
                    {TokenKind::Identifier, "_value"},
                    {TokenKind::Identifier, "value2"},
                    {TokenKind::Identifier, "letter"},
                    {TokenKind::Identifier, "let_value"},
                    {TokenKind::Identifier, "alloc"},
                    {TokenKind::Identifier, "free"},

                    {TokenKind::IntegerLiteral, "0"},
                    {TokenKind::IntegerLiteral, "42"},
                    {TokenKind::IntegerLiteral, "987654"},

                    {TokenKind::EndOfFile, ""},
                })
            );
}

// ------------------------------------------------------------
// Operators and punctuation
// ------------------------------------------------------------

static void test_operators_and_punctuation() {
    const std::string_view source =
    "+ - * / % "
    "& | ^ ~ "
    "<< >> "
    "== != < > <= >= "
    "&& || ! = "
    "( ) { } : ; , . ->";

    report_result(
        "Operators and punctuation",
        check_tokens(source, {
            {TokenKind::Plus, "+"},
            {TokenKind::Minus, "-"},
            {TokenKind::Star, "*"},
            {TokenKind::Slash, "/"},
            {TokenKind::Percent, "%"},

            {TokenKind::Ampersand, "&"},
            {TokenKind::Pipe, "|"},
            {TokenKind::Caret, "^"},
            {TokenKind::Tilde, "~"},

            {TokenKind::ShiftLeft, "<<"},
            {TokenKind::ShiftRight, ">>"},

            {TokenKind::EqualEqual, "=="},
            {TokenKind::BangEqual, "!="},
            {TokenKind::Less, "<"},
            {TokenKind::Greater, ">"},
            {TokenKind::LessEqual, "<="},
            {TokenKind::GreaterEqual, ">="},

            {TokenKind::LogicalAnd, "&&"},
            {TokenKind::LogicalOr, "||"},
            {TokenKind::Bang, "!"},
            {TokenKind::Equal, "="},

            {TokenKind::LeftParen, "("},
                     {TokenKind::RightParen, ")"},
                     {TokenKind::LeftBrace, "{"},
                     {TokenKind::RightBrace, "}"},
                     {TokenKind::Colon, ":"},
                     {TokenKind::Semicolon, ";"},
                     {TokenKind::Comma, ","},
                     {TokenKind::Dot, "."},
                     {TokenKind::Arrow, "->"},

                     {TokenKind::EndOfFile, ""}
        })
    );
}

// ------------------------------------------------------------
// Longest-match operator recognition
// ------------------------------------------------------------

static void test_overlapping_operators() {
    const std::string_view source =
    "< << <= > >> >= = == ! !=";

    report_result(
        "Overlapping operators",
        check_tokens(source, {
            {TokenKind::Less, "<"},
            {TokenKind::ShiftLeft, "<<"},
            {TokenKind::LessEqual, "<="},

            {TokenKind::Greater, ">"},
            {TokenKind::ShiftRight, ">>"},
            {TokenKind::GreaterEqual, ">="},

            {TokenKind::Equal, "="},
            {TokenKind::EqualEqual, "=="},

            {TokenKind::Bang, "!"},
            {TokenKind::BangEqual, "!="},

            {TokenKind::EndOfFile, ""}
        })
    );
}

// ------------------------------------------------------------
// Source locations
// ------------------------------------------------------------

static void test_source_locations() {
    const std::string_view source =
    "\n  let x: i32 = 42;\n";

    Lexer lexer{
        source,
        0,
        1,
        1,
        {}
    };

    LexerError error{};

    bool passed = tokenize(&lexer, &error);

    const SourceLocation expected_locations[] = {
        {2, 3, 3},   // let
        {2, 7, 7},   // x
        {2, 8, 8},   // :
        {2, 10, 10}, // i32
        {2, 14, 14}, // =
        {2, 16, 16}, // 42
        {2, 18, 18}, // ;
        {3, 1, 20}   // EOF
    };

    if (passed && lexer.tokens.size() == 8) {
        for (std::size_t i = 0; i < 8; ++i) {
            const SourceLocation actual =
            lexer.tokens[i].location;

            const SourceLocation expected =
            expected_locations[i];

            if (actual.line != expected.line
                || actual.column != expected.column
                || actual.offset != expected.offset) {

                passed = false;

            std::printf(
                "  Location mismatch at token %zu.\n"
                "  Expected: line=%u column=%u offset=%u\n"
                "  Actual:   line=%u column=%u offset=%u\n",
                i,
                expected.line,
                expected.column,
                expected.offset,
                actual.line,
                actual.column,
                actual.offset
            );

            break;
                }
        }
    }
    else {
        passed = false;
    }

    report_result("Source locations", passed);
}

// ------------------------------------------------------------
// Empty input and EOF
// ------------------------------------------------------------

static void test_empty_input() {
    report_result(
        "Empty input and EOF",
        check_tokens("", {
            {TokenKind::EndOfFile, ""}
        })
    );
}

// ------------------------------------------------------------
// Invalid character
// ------------------------------------------------------------

static void test_invalid_character() {
    const std::string_view source = "let @ 1";

    Lexer lexer{
        source,
        0,
        1,
        1,
        {}
    };

    LexerError error{};

    bool passed = !tokenize(&lexer, &error);

    passed = passed
    && error.location.line == 1
    && error.location.column == 5
    && error.location.offset == 4
    && !error.message.empty()
    && lexer.tokens.empty();

    report_result("Invalid character", passed);
}

// ------------------------------------------------------------
// CRLF newline handling
// ------------------------------------------------------------

static void test_crlf_newlines() {
    const std::string_view source = "let\r\nvalue";

    report_result(
        "CRLF newline handling",
        check_tokens(source, {
            {TokenKind::KwLet, "let"},
            {TokenKind::Identifier, "value"},
            {TokenKind::EndOfFile, ""}
        })
        && check_token_location(source, 1, {2, 1, 5})
    );
}

// ------------------------------------------------------------
// Single-line comments
// ------------------------------------------------------------

static void test_single_line_comment() {
    const std::string_view source =
    "let x: i32 = 42; // this is a comment\n";

            report_result(
                "Single-line comment",
                check_tokens(source, {
                    {TokenKind::KwLet, "let"},
                    {TokenKind::Identifier, "x"},
                    {TokenKind::Colon, ":"},
                    {TokenKind::KwI32, "i32"},
                    {TokenKind::Equal, "="},
                    {TokenKind::IntegerLiteral, "42"},
                    {TokenKind::Semicolon, ";"},
                    {TokenKind::EndOfFile, ""}
                })
            );
}

// ------------------------------------------------------------
// Multiline comments
// ------------------------------------------------------------

static void test_multiline_comment() {
    const std::string_view source =
    "let /* comment\n"
    "spanning multiple\n"
    "lines */ x: i32 = 42;";

    bool passed = check_tokens(source, {
        {TokenKind::KwLet, "let"},
        {TokenKind::Identifier, "x"},
        {TokenKind::Colon, ":"},
        {TokenKind::KwI32, "i32"},
        {TokenKind::Equal, "="},
        {TokenKind::IntegerLiteral, "42"},
        {TokenKind::Semicolon, ";"},
        {TokenKind::EndOfFile, ""}
    });

    // x is on line 3, column 10.
    passed = passed
    && check_token_location(source, 1, {3, 10, 42});

    report_result("Multiline comment", passed);
}

// ------------------------------------------------------------
// Comments adjacent to operators
// ------------------------------------------------------------

static void test_comments_adjacent_to_operators() {
    const std::string_view source =
    "10/* comment */+20 // comment\n/ 2";

    report_result(
        "Comments adjacent to operators",
        check_tokens(source, {
            {TokenKind::IntegerLiteral, "10"},
            {TokenKind::Plus, "+"},
            {TokenKind::IntegerLiteral, "20"},
            {TokenKind::Slash, "/"},
            {TokenKind::IntegerLiteral, "2"},
            {TokenKind::EndOfFile, ""}
        })
    );
}

// ------------------------------------------------------------
// Division operator versus comments
// ------------------------------------------------------------

static void test_division_operator() {
    const std::string_view source = "20 / 5 / 2";

    report_result(
        "Division operator",
        check_tokens(source, {
            {TokenKind::IntegerLiteral, "20"},
            {TokenKind::Slash, "/"},
            {TokenKind::IntegerLiteral, "5"},
            {TokenKind::Slash, "/"},
            {TokenKind::IntegerLiteral, "2"},
            {TokenKind::EndOfFile, ""}
        })
    );
}

// ------------------------------------------------------------
// Comments at EOF
// ------------------------------------------------------------

static void test_line_comment_at_eof() {
    const std::string_view source =
    "let x: i32 = 10; // comment without newline";

            report_result(
                "Single-line comment at EOF",
                check_tokens(source, {
                    {TokenKind::KwLet, "let"},
                    {TokenKind::Identifier, "x"},
                    {TokenKind::Colon, ":"},
                    {TokenKind::KwI32, "i32"},
                    {TokenKind::Equal, "="},
                    {TokenKind::IntegerLiteral, "10"},
                    {TokenKind::Semicolon, ";"},
                    {TokenKind::EndOfFile, ""}
                })
            );
}

// ------------------------------------------------------------
// Unterminated multiline comment
// ------------------------------------------------------------

static void test_unterminated_block_comment() {
    const std::string_view source =
    "let x: i32 = 10; /* unfinished comment";

                    Lexer lexer{
                        source,
                        0,
                        1,
                        1,
                        {}
                    };

                    LexerError error{};

                    bool passed = !tokenize(&lexer, &error);

                    passed = passed
                    && error.location.line == 1
                    && error.location.column == 18
                    && error.location.offset == 17
                    && error.message == "Unterminated block comment."
                    && lexer.tokens.empty();

                    report_result("Unterminated block comment", passed);
}

// ------------------------------------------------------------
// Empty comments
// ------------------------------------------------------------

static void test_empty_block_comment() {
    const std::string_view source = "let/**/x";

    report_result(
        "Empty block comment",
        check_tokens(source, {
            {TokenKind::KwLet, "let"},
            {TokenKind::Identifier, "x"},
            {TokenKind::EndOfFile, ""}
        })
    );
}

// ------------------------------------------------------------
// Main test runner
// ------------------------------------------------------------

int main() {
    std::printf("\n========== Lexer Tests ==========\n\n");

    test_keywords();
    test_identifiers_and_integers();
    test_operators_and_punctuation();
    test_overlapping_operators();

    test_source_locations();
    test_empty_input();
    test_invalid_character();
    test_crlf_newlines();

    test_single_line_comment();
    test_multiline_comment();
    test_comments_adjacent_to_operators();
    test_division_operator();
    test_line_comment_at_eof();
    test_unterminated_block_comment();
    test_empty_block_comment();

    std::printf("\n========== Test Summary ==========\n");
    std::printf("Passed: %d\n", tests_passed);
    std::printf("Failed: %d\n", tests_failed);
    std::printf("Total:  %d\n", tests_passed + tests_failed);

    return tests_failed == 0 ? 0 : 1;
}
