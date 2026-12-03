#include "parser.hpp"
#include "arena.hpp"

#include <cstddef>
#include <limits>
#include <memory>

// ============================================================
// Parser initialization
// ============================================================

bool parser_init(
    Parser* parser,
    const Token* tokens,
    std::size_t token_count,
    Arena* arena
) {
    if (parser == nullptr) {
        return false;
    }

    *parser = Parser{};

    if (tokens == nullptr || token_count == 0 || arena == nullptr) {
        return false;
    }

    if (tokens[token_count - 1].kind != TokenKind::EndOfFile) {
        return false;
    }

    constexpr std::size_t INITIAL_TYPE_NAME_CAPACITY = 8;

    void* memory = nullptr;

    if (!arena_allocate_array(
        arena,
        INITIAL_TYPE_NAME_CAPACITY,
        sizeof(std::string_view),
                              alignof(std::string_view),
                              &memory
    )) {
        return false;
    }

    parser->tokens = tokens;
    parser->token_count = token_count;
    parser->position = 0;
    parser->arena = arena;

    parser->type_names = static_cast<std::string_view*>(memory);
    parser->type_name_count = 0;
    parser->type_name_capacity = INITIAL_TYPE_NAME_CAPACITY;

    parser->error = ParserError{
        tokens[0].location,
        {}
    };

    parser->has_error = false;

    for (std::size_t i = 0; i < INITIAL_TYPE_NAME_CAPACITY; ++i) {
        std::construct_at(&parser->type_names[i], std::string_view{});
    }

    return true;
}

// ============================================================
// Parser error handling
// ============================================================

static void set_parser_error(
    Parser* parser,
    SourceLocation location,
    std::string_view message
) {
    if (parser == nullptr || parser->has_error) {
        return;
    }

    parser->error = ParserError{
        location,
        message
    };

    parser->has_error = true;
}

// ============================================================
// Token navigation
// ============================================================

static const Token* current_token(const Parser* parser) {
    if (parser == nullptr ||
        parser->tokens == nullptr ||
        parser->token_count == 0) {
        return nullptr;
        }

        if (parser->position >= parser->token_count) {
            return &parser->tokens[parser->token_count - 1];
        }

        return &parser->tokens[parser->position];
}

[[maybe_unused]]
static const Token* peek_token(
    const Parser* parser,
    std::size_t lookahead
) {
    if (parser == nullptr ||
        parser->tokens == nullptr ||
        parser->token_count == 0) {
        return nullptr;
        }

        if (parser->position >= parser->token_count) {
            return &parser->tokens[parser->token_count - 1];
        }

        const std::size_t remaining =
        parser->token_count - parser->position;

        if (lookahead >= remaining) {
            return &parser->tokens[parser->token_count - 1];
        }

        return &parser->tokens[parser->position + lookahead];
}

static const Token* advance_token(Parser* parser) {
    const Token* token = current_token(parser);

    if (token == nullptr) {
        return nullptr;
    }

    if (token->kind != TokenKind::EndOfFile &&
        parser->position < parser->token_count - 1) {
        ++parser->position;
        }

        return token;
}

static bool match_token(Parser* parser, TokenKind kind) {
    const Token* token = current_token(parser);

    if (token == nullptr || token->kind != kind) {
        return false;
    }

    static_cast<void>(advance_token(parser));

    return true;
}

static bool expect_token(
    Parser* parser,
    TokenKind kind,
    std::string_view error_message
) {
    if (parser == nullptr || parser->has_error) {
        return false;
    }

    const Token* token = current_token(parser);

    if (token == nullptr) {
        return false;
    }

    if (token->kind != kind) {
        set_parser_error(parser, token->location, error_message);
        return false;
    }

    static_cast<void>(advance_token(parser));

    return true;
}

// ============================================================
// Type-name tracking
// ============================================================

static bool is_known_type_name(
    const Parser* parser,
    std::string_view name
) {
    if (parser == nullptr || name.empty()) {
        return false;
    }

    for (std::size_t i = 0; i < parser->type_name_count; ++i) {
        if (parser->type_names[i] == name) {
            return true;
        }
    }

    return false;
}

static bool register_type_name(
    Parser* parser,
    std::string_view name
) {
    if (parser == nullptr || parser->has_error || name.empty()) {
        return false;
    }

    if (is_known_type_name(parser, name)) {
        return true;
    }

    if (parser->type_name_count == parser->type_name_capacity) {
        if (parser->type_name_capacity >
            std::numeric_limits<std::size_t>::max() / 2) {
            const Token* token = current_token(parser);

        set_parser_error(
            parser,
            token != nullptr ? token->location : SourceLocation{},
            "type-name storage capacity overflow"
        );

        return false;
            }

            const std::size_t new_capacity =
            parser->type_name_capacity * 2;

            void* memory = nullptr;

            if (!arena_allocate_array(
                parser->arena,
                new_capacity,
                sizeof(std::string_view),
                                      alignof(std::string_view),
                                      &memory
            )) {
                const Token* token = current_token(parser);

                set_parser_error(
                    parser,
                    token != nullptr ? token->location : SourceLocation{},
                    "unable to allocate type-name storage"
                );

                return false;
            }

            auto* new_names = static_cast<std::string_view*>(memory);

            for (std::size_t i = 0; i < parser->type_name_count; ++i) {
                std::construct_at(
                    &new_names[i],
                    parser->type_names[i]
                );
            }

            for (std::size_t i = parser->type_name_count;
                 i < new_capacity;
        ++i) {
                std::construct_at(&new_names[i], std::string_view{});
        }

        parser->type_names = new_names;
        parser->type_name_capacity = new_capacity;
    }

    parser->type_names[parser->type_name_count] = name;
    ++parser->type_name_count;

    return true;
}

// ============================================================
// Primitive type parsing
// ============================================================

static bool parse_primitive_type(
    Parser* parser,
    PrimitiveType* primitive
) {
    if (parser == nullptr || primitive == nullptr) {
        return false;
    }

    const Token* token = current_token(parser);

    if (token == nullptr) {
        return false;
    }

    switch (token->kind) {
        case TokenKind::KwI8:
            *primitive = PrimitiveType::I8;
            break;

        case TokenKind::KwI16:
            *primitive = PrimitiveType::I16;
            break;

        case TokenKind::KwI32:
            *primitive = PrimitiveType::I32;
            break;

        case TokenKind::KwI64:
            *primitive = PrimitiveType::I64;
            break;

        case TokenKind::KwU8:
            *primitive = PrimitiveType::U8;
            break;

        case TokenKind::KwU16:
            *primitive = PrimitiveType::U16;
            break;

        case TokenKind::KwU32:
            *primitive = PrimitiveType::U32;
            break;

        case TokenKind::KwU64:
            *primitive = PrimitiveType::U64;
            break;

        case TokenKind::KwBool:
            *primitive = PrimitiveType::Bool;
            break;

        case TokenKind::KwVoid:
            *primitive = PrimitiveType::Void;
            break;

        default:
            return false;
    }

    static_cast<void>(advance_token(parser));

    return true;
}

// ============================================================
// Type parsing
// ============================================================

static bool parse_type(Parser* parser, TypeNode** result);

static bool parse_function_type(
    Parser* parser,
    SourceLocation location,
    TypeNode** result
) {
    if (parser == nullptr || result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (!expect_token(
        parser,
        TokenKind::LeftParen,
        "expected '(' after 'fn' in function type"
    )) {
        return false;
    }

    TypeNode** parameter_types = nullptr;
    std::size_t parameter_count = 0;
    std::size_t parameter_capacity = 0;

    while (true) {
        const Token* token = current_token(parser);

        if (token == nullptr || parser->has_error) {
            return false;
        }

        if (token->kind == TokenKind::RightParen) {
            break;
        }

        if (parameter_count == parameter_capacity) {
            constexpr std::size_t INITIAL_CAPACITY = 4;

            std::size_t new_capacity = INITIAL_CAPACITY;

            if (parameter_capacity != 0) {
                if (parameter_capacity >
                    std::numeric_limits<std::size_t>::max() / 2) {
                    set_parser_error(
                        parser,
                        token->location,
                        "function type parameter capacity overflow"
                    );

                return false;
                    }

                    new_capacity = parameter_capacity * 2;
            }

            void* memory = nullptr;

            if (!arena_allocate_array(
                parser->arena,
                new_capacity,
                sizeof(TypeNode*),
                                      alignof(TypeNode*),
                                      &memory
            )) {
                set_parser_error(
                    parser,
                    token->location,
                    "unable to allocate function type parameters"
                );

                return false;
            }

            auto** new_parameters = static_cast<TypeNode**>(memory);

            for (std::size_t i = 0; i < parameter_count; ++i) {
                std::construct_at(
                    &new_parameters[i],
                    parameter_types[i]
                );
            }

            for (std::size_t i = parameter_count;
                 i < new_capacity;
            ++i) {
                std::construct_at(&new_parameters[i], nullptr);
            }

            parameter_types = new_parameters;
            parameter_capacity = new_capacity;
        }

        TypeNode* parameter_type = nullptr;

        if (!parse_type(parser, &parameter_type)) {
            return false;
        }

        parameter_types[parameter_count] = parameter_type;
        ++parameter_count;

        if (match_token(parser, TokenKind::Comma)) {
            const Token* next = current_token(parser);

            if (next == nullptr) {
                return false;
            }

            if (next->kind == TokenKind::RightParen) {
                set_parser_error(
                    parser,
                    next->location,
                    "trailing comma is not allowed in function type"
                );

                return false;
            }

            continue;
        }

        break;
    }

    if (!expect_token(
        parser,
        TokenKind::RightParen,
        "expected ')' after function type parameters"
    )) {
        return false;
    }

    if (!expect_token(
        parser,
        TokenKind::Arrow,
        "expected '->' after function type parameters"
    )) {
        return false;
    }

    TypeNode* return_type = nullptr;

    if (!parse_type(parser, &return_type)) {
        return false;
    }

    if (!make_function_type(
        parser->arena,
        location,
        parameter_types,
        parameter_count,
        return_type,
        result
    )) {
        set_parser_error(
            parser,
            location,
            "unable to allocate function type node"
        );

        return false;
    }

    return true;
}

static bool parse_type(Parser* parser, TypeNode** result) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (parser == nullptr || parser->has_error) {
        return false;
    }

    const Token* token = current_token(parser);

    if (token == nullptr) {
        return false;
    }

    const SourceLocation location = token->location;

    // Pointer type: *type

    if (match_token(parser, TokenKind::Star)) {
        TypeNode* pointee = nullptr;

        if (!parse_type(parser, &pointee)) {
            return false;
        }

        if (!make_pointer_type(
            parser->arena,
            location,
            pointee,
            result
        )) {
            set_parser_error(
                parser,
                location,
                "unable to allocate pointer type node"
            );

            return false;
        }

        return true;
    }

    // Function type: fn(type, ...) -> type

    if (match_token(parser, TokenKind::KwFn)) {
        return parse_function_type(parser, location, result);
    }

    // Primitive type

    PrimitiveType primitive{};

    if (parse_primitive_type(parser, &primitive)) {
        if (!make_primitive_type(
            parser->arena,
            location,
            primitive,
            result
        )) {
            set_parser_error(
                parser,
                location,
                "unable to allocate primitive type node"
            );

            return false;
        }

        return true;
    }

    // Named type

    if (token->kind == TokenKind::Identifier) {
        if (!is_known_type_name(parser, token->text)) {
            set_parser_error(
                parser,
                location,
                "unknown type name"
            );

            return false;
        }

        static_cast<void>(advance_token(parser));

        if (!make_named_type(
            parser->arena,
            location,
            token->text,
            result
        )) {
            set_parser_error(
                parser,
                location,
                "unable to allocate named type node"
            );

            return false;
        }

        return true;
    }

    set_parser_error(parser, location, "expected a type");

    return false;
}


// ============================================================
// Primary expression parsing
// ============================================================

static bool parse_expression(Parser* parser, Expr** result);
static bool parse_unary_expression(Parser* parser, Expr** result);

static bool token_starts_type(const Parser* parser, std::size_t lookahead) {
    const Token* token = peek_token(parser, lookahead);

    if (token == nullptr) {
        return false;
    }

    switch (token->kind) {
        case TokenKind::Star:
        case TokenKind::KwFn:
        case TokenKind::KwI8:
        case TokenKind::KwI16:
        case TokenKind::KwI32:
        case TokenKind::KwI64:
        case TokenKind::KwU8:
        case TokenKind::KwU16:
        case TokenKind::KwU32:
        case TokenKind::KwU64:
        case TokenKind::KwBool:
        case TokenKind::KwVoid:
            return true;
        case TokenKind::Identifier:
            return is_known_type_name(parser, token->text);
        default:
            return false;
    }
}

static bool parse_primary_expression(
    Parser* parser,
    Expr** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (parser == nullptr || parser->has_error) {
        return false;
    }

    const Token* token = current_token(parser);

    if (token == nullptr) {
        return false;
    }

    const SourceLocation location = token->location;

    // --------------------------------------------------------
    // Identifier
    // --------------------------------------------------------

    if (token->kind == TokenKind::Identifier) {
        static_cast<void>(advance_token(parser));

        if (!make_identifier_expr(
            parser->arena,
            location,
            token->text,
            result
        )) {
            set_parser_error(
                parser,
                location,
                "unable to allocate identifier expression"
            );

            return false;
        }

        return true;
    }

    // --------------------------------------------------------
    // Integer literal
    // --------------------------------------------------------

    if (token->kind == TokenKind::IntegerLiteral) {
        static_cast<void>(advance_token(parser));

        if (!make_integer_literal_expr(
            parser->arena,
            location,
            token->text,
            result
        )) {
            set_parser_error(
                parser,
                location,
                "unable to allocate integer literal expression"
            );

            return false;
        }

        return true;
    }

    // --------------------------------------------------------
    // Boolean literals
    // --------------------------------------------------------

    if (token->kind == TokenKind::KwTrue ||
        token->kind == TokenKind::KwFalse) {
        const bool value = token->kind == TokenKind::KwTrue;

    static_cast<void>(advance_token(parser));

    if (!make_boolean_literal_expr(
        parser->arena,
        location,
        value,
        result
    )) {
        set_parser_error(
            parser,
            location,
            "unable to allocate boolean literal expression"
        );

        return false;
    }

    return true;
        }

        // --------------------------------------------------------
        // Null pointer literal
        // --------------------------------------------------------

        if (token->kind == TokenKind::KwNullptr) {
            static_cast<void>(advance_token(parser));

            if (!make_nullptr_literal_expr(
                parser->arena,
                location,
                result
            )) {
                set_parser_error(
                    parser,
                    location,
                    "unable to allocate nullptr expression"
                );

                return false;
            }

            return true;
        }

        // --------------------------------------------------------
        // sizeof(type)
        // --------------------------------------------------------

        if (match_token(parser, TokenKind::KwSizeof)) {
            if (!expect_token(
                parser,
                TokenKind::LeftParen,
                "expected '(' after sizeof"
            )) {
                return false;
            }

            TypeNode* type = nullptr;
            if (!parse_type(parser, &type)) {
                return false;
            }

            if (!expect_token(
                parser,
                TokenKind::RightParen,
                "expected ')' after sizeof type"
            )) {
                return false;
            }

            if (!make_sizeof_expr(parser->arena, location, type, result)) {
                set_parser_error(
                    parser,
                    location,
                    "unable to allocate sizeof expression"
                );
                return false;
            }

            return true;
        }

        // --------------------------------------------------------
        // Cast or parenthesized expression
        // --------------------------------------------------------

        if (match_token(parser, TokenKind::LeftParen)) {
            if (token_starts_type(parser, 0)) {
                TypeNode* target_type = nullptr;
                if (!parse_type(parser, &target_type)) {
                    return false;
                }

                if (!expect_token(
                    parser,
                    TokenKind::RightParen,
                    "expected ')' after cast type"
                )) {
                    return false;
                }

                Expr* operand = nullptr;
                if (!parse_unary_expression(parser, &operand)) {
                    return false;
                }

                if (!make_cast_expr(
                    parser->arena,
                    location,
                    target_type,
                    operand,
                    result
                )) {
                    set_parser_error(
                        parser,
                        location,
                        "unable to allocate cast expression"
                    );
                    return false;
                }

                return true;
            }

            if (!parse_expression(parser, result)) {
                return false;
            }

            if (!expect_token(
                parser,
                TokenKind::RightParen,
                "expected ')' after expression"
            )) {
                *result = nullptr;
                return false;
            }

            // Parentheses do not create an AST node.
            return true;
        }

        set_parser_error(
            parser,
            location,
            "expected a primary expression"
        );

        return false;
}


// ============================================================
// Postfix expression parsing
// ============================================================

static bool append_expression(
    Parser* parser,
    Expr*** expressions,
    std::size_t* count,
    std::size_t* capacity,
    Expr* expression
);

static bool parse_postfix_expression(
    Parser* parser,
    Expr** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (parser == nullptr || parser->has_error) {
        return false;
    }

    Expr* expression = nullptr;

    if (!parse_primary_expression(parser, &expression)) {
        return false;
    }

    while (!parser->has_error) {
        // ----------------------------------------------------
        // Function call
        // ----------------------------------------------------

        if (match_token(parser, TokenKind::LeftParen)) {
            Expr** arguments = nullptr;
            std::size_t argument_count = 0;
            std::size_t argument_capacity = 0;

            // Empty argument list: function()
            const Token* next_token = current_token(parser);

            if (next_token == nullptr) {
                return false;
            }

            if (next_token->kind != TokenKind::RightParen) {
                while (true) {
                    Expr* argument = nullptr;

                    if (!parse_expression(parser, &argument)) {
                        return false;
                    }

                    if (!append_expression(
                        parser,
                        &arguments,
                        &argument_count,
                        &argument_capacity,
                        argument
                    )) {
                        set_parser_error(
                            parser,
                            argument->location,
                            "unable to allocate function arguments"
                        );

                        return false;
                    }

                    if (!match_token(parser, TokenKind::Comma)) {
                        break;
                    }
                }
            }

            if (!expect_token(
                parser,
                TokenKind::RightParen,
                "expected ')' after function arguments"
            )) {
                return false;
            }

            SourceLocation location = expression->location;

            Expr* call = nullptr;

            if (!make_call_expr(
                parser->arena,
                location,
                expression,
                arguments,
                argument_count,
                &call
            )) {
                set_parser_error(
                    parser,
                    location,
                    "unable to allocate function call expression"
                );

                return false;
            }

            expression = call;
            continue;
        }

        // ----------------------------------------------------
        // Structure field access
        // ----------------------------------------------------

        if (match_token(parser, TokenKind::Dot)) {
            const Token* field_token = current_token(parser);

            if (field_token == nullptr ||
                field_token->kind != TokenKind::Identifier) {
                SourceLocation location = field_token != nullptr
                ? field_token->location
                : expression->location;

            set_parser_error(
                parser,
                location,
                "expected field name after '.'"
            );

            return false;
                }

                static_cast<void>(advance_token(parser));

                Expr* field_access = nullptr;

                if (!make_field_access_expr(
                    parser->arena,
                    expression->location,
                    expression,
                    field_token->text,
                    &field_access
                )) {
                    set_parser_error(
                        parser,
                        expression->location,
                        "unable to allocate field access expression"
                    );

                    return false;
                }

                expression = field_access;
                continue;
        }

        break;
    }

    *result = expression;

    return true;
}


// ============================================================
// Unary expression parsing
// ============================================================

static bool parse_unary_expression(
    Parser* parser,
    Expr** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (parser == nullptr || parser->has_error) {
        return false;
    }

    const Token* token = current_token(parser);

    if (token == nullptr) {
        return false;
    }

    const TokenKind kind = token->kind;
    const SourceLocation location = token->location;

    if (kind == TokenKind::Minus ||
        kind == TokenKind::Bang ||
        kind == TokenKind::Tilde ||
        kind == TokenKind::Ampersand ||
        kind == TokenKind::Star) {
        static_cast<void>(advance_token(parser));

    Expr* operand = nullptr;

    // Recursive call makes unary operators right-associative.
    if (!parse_unary_expression(parser, &operand)) {
        return false;
    }

    if (!make_unary_expr(
        parser->arena,
        location,
        kind,
        operand,
        result
    )) {
        set_parser_error(
            parser,
            location,
            "unable to allocate unary expression"
        );

        return false;
    }

    return true;
        }

        return parse_postfix_expression(parser, result);
}

// ============================================================
// Binary expression parsing (precedence climbing)
// ============================================================

static int binary_operator_precedence(TokenKind kind) {
    // Values increase with binding strength.
    // Assignment is intentionally excluded; it is parsed separately.
    switch (kind) {
        case TokenKind::LogicalOr:
            return 1;
        case TokenKind::LogicalAnd:
            return 2;
        case TokenKind::Pipe:
            return 3;
        case TokenKind::Caret:
            return 4;
        case TokenKind::Ampersand:
            return 5;
        case TokenKind::EqualEqual:
        case TokenKind::BangEqual:
            return 6;
        case TokenKind::Less:
        case TokenKind::Greater:
        case TokenKind::LessEqual:
        case TokenKind::GreaterEqual:
            return 7;
        case TokenKind::ShiftLeft:
        case TokenKind::ShiftRight:
            return 8;
        case TokenKind::Plus:
        case TokenKind::Minus:
            return 9;
        case TokenKind::Star:
        case TokenKind::Slash:
        case TokenKind::Percent:
            return 10;
        default:
            return 0;
    }
}

static bool parse_binary_expression(
    Parser* parser,
    int minimum_precedence,
    Expr** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (parser == nullptr || parser->has_error) {
        return false;
    }

    Expr* left = nullptr;

    if (!parse_unary_expression(parser, &left)) {
        return false;
    }

    while (!parser->has_error) {
        const Token* operator_token = current_token(parser);

        if (operator_token == nullptr) {
            return false;
        }

        const int precedence =
        binary_operator_precedence(operator_token->kind);

        if (precedence < minimum_precedence || precedence == 0) {
            break;
        }

        const TokenKind operator_kind = operator_token->kind;
        const SourceLocation operator_location = operator_token->location;

        static_cast<void>(advance_token(parser));

        Expr* right = nullptr;

        // Using precedence + 1 makes operators at the same level
        // left-associative, matching the source-language grammar.
        if (!parse_binary_expression(
            parser,
            precedence + 1,
            &right
        )) {
            return false;
        }

        Expr* binary = nullptr;

        if (!make_binary_expr(
            parser->arena,
            operator_location,
            operator_kind,
            left,
            right,
            &binary
        )) {
            set_parser_error(
                parser,
                operator_location,
                "unable to allocate binary expression"
            );

            return false;
        }

        left = binary;
    }

    *result = left;
    return true;
}

// ============================================================
// Assignment expression parsing
// ============================================================

static bool parse_assignment_expression(
    Parser* parser,
    Expr** result
) {
    if (result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (parser == nullptr || parser->has_error) {
        return false;
    }

    // Assignment has lower precedence than every binary operator.
    Expr* target = nullptr;

    if (!parse_binary_expression(parser, 1, &target)) {
        return false;
    }

    const Token* operator_token = current_token(parser);

    if (operator_token == nullptr) {
        return false;
    }

    if (operator_token->kind != TokenKind::Equal) {
        *result = target;
        return true;
    }

    const SourceLocation operator_location = operator_token->location;
    static_cast<void>(advance_token(parser));

    // Recursion on the right-hand side makes assignment right-associative:
    // a = b = c becomes a = (b = c).
    Expr* value = nullptr;

    if (!parse_assignment_expression(parser, &value)) {
        return false;
    }

    if (!make_assignment_expr(
        parser->arena,
        operator_location,
        target,
        value,
        result
    )) {
        set_parser_error(
            parser,
            operator_location,
            "unable to allocate assignment expression"
        );

        return false;
    }

    return true;
}

// Public expression grammar entry point:
// expression = assignment_expression.
static bool parse_expression(
    Parser* parser,
    Expr** result
) {
    return parse_assignment_expression(parser, result);
}


// ============================================================
// Dynamic AST array helpers
// ============================================================

static bool append_expression(
    Parser* parser,
    Expr*** expressions,
    std::size_t* count,
    std::size_t* capacity,
    Expr* expression
) {
    if (parser == nullptr ||
        expressions == nullptr ||
        count == nullptr ||
        capacity == nullptr ||
        expression == nullptr) {
        return false;
        }

        if (*count == *capacity) {
            std::size_t new_capacity = (*capacity == 0)
            ? 4
            : *capacity * 2;

            if (new_capacity < *capacity ||
                new_capacity >
                static_cast<std::size_t>(-1) / sizeof(Expr*)) {
                return false;
                }

                void* memory = nullptr;

            if (!arena_allocate(
                parser->arena,
                new_capacity * sizeof(Expr*),
                                alignof(Expr*),
                                &memory
            )) {
                return false;
            }

            Expr** new_expressions = static_cast<Expr**>(memory);

            for (std::size_t i = 0; i < *count; ++i) {
                new_expressions[i] = (*expressions)[i];
            }

            *expressions = new_expressions;
            *capacity = new_capacity;
        }

        (*expressions)[*count] = expression;
        ++(*count);

        return true;
}


static bool append_field(
    Parser* parser,
    FieldDecl** fields,
    std::size_t* field_count,
    std::size_t* field_capacity,
    const FieldDecl* field
) {
    if (parser == nullptr ||
        fields == nullptr ||
        field_count == nullptr ||
        field_capacity == nullptr ||
        field == nullptr) {
        return false;
        }

        if (*field_count == *field_capacity) {
            constexpr std::size_t INITIAL_CAPACITY = 4;

            std::size_t new_capacity = INITIAL_CAPACITY;

            if (*field_capacity != 0) {
                if (*field_capacity >
                    std::numeric_limits<std::size_t>::max() / 2) {
                    const Token* token = current_token(parser);

                set_parser_error(
                    parser,
                    token != nullptr ? token->location : SourceLocation{},
                    "structure field capacity overflow"
                );

                return false;
                    }

                    new_capacity = *field_capacity * 2;
            }

            void* memory = nullptr;

            if (!arena_allocate_array(
                parser->arena,
                new_capacity,
                sizeof(FieldDecl),
                                      alignof(FieldDecl),
                                      &memory
            )) {
                const Token* token = current_token(parser);

                set_parser_error(
                    parser,
                    token != nullptr ? token->location : SourceLocation{},
                    "unable to allocate structure fields"
                );

                return false;
            }

            auto* new_fields = static_cast<FieldDecl*>(memory);

            for (std::size_t i = 0; i < *field_count; ++i) {
                std::construct_at(
                    &new_fields[i],
                    (*fields)[i]
                );
            }

            for (std::size_t i = *field_count; i < new_capacity; ++i) {
                std::construct_at(&new_fields[i], FieldDecl{});
            }

            *fields = new_fields;
            *field_capacity = new_capacity;
        }

        (*fields)[*field_count] = *field;
        ++(*field_count);

        return true;
}

static bool append_declaration(
    Parser* parser,
    Decl*** declarations,
    std::size_t* declaration_count,
    std::size_t* declaration_capacity,
    Decl* declaration
) {
    if (parser == nullptr ||
        declarations == nullptr ||
        declaration_count == nullptr ||
        declaration_capacity == nullptr ||
        declaration == nullptr) {
        return false;
        }

        if (*declaration_count == *declaration_capacity) {
            constexpr std::size_t INITIAL_CAPACITY = 8;

            std::size_t new_capacity = INITIAL_CAPACITY;

            if (*declaration_capacity != 0) {
                if (*declaration_capacity >
                    std::numeric_limits<std::size_t>::max() / 2) {
                    set_parser_error(
                        parser,
                        current_token(parser)->location,
                                     "declaration capacity overflow"
                    );

                return false;
                    }

                    new_capacity = *declaration_capacity * 2;
            }

            void* memory = nullptr;

            if (!arena_allocate_array(
                parser->arena,
                new_capacity,
                sizeof(Decl*),
                                      alignof(Decl*),
                                      &memory
            )) {
                set_parser_error(
                    parser,
                    current_token(parser)->location,
                                 "unable to allocate declaration storage"
                );

                return false;
            }

            auto** new_declarations = static_cast<Decl**>(memory);

            for (std::size_t i = 0; i < *declaration_count; ++i) {
                std::construct_at(
                    &new_declarations[i],
                    (*declarations)[i]
                );
            }

            for (std::size_t i = *declaration_count;
                 i < new_capacity;
            ++i) {
                std::construct_at(&new_declarations[i], nullptr);
            }

            *declarations = new_declarations;
            *declaration_capacity = new_capacity;
        }

        (*declarations)[*declaration_count] = declaration;
        ++(*declaration_count);

        return true;
}

// ============================================================
// Declaration parsing
// ============================================================

static bool parse_struct_declaration(
    Parser* parser,
    const Token* name_token,
    Decl** result
) {
    if (parser == nullptr || name_token == nullptr || result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (is_known_type_name(parser, name_token->text)) {
        set_parser_error(
            parser,
            name_token->location,
            "duplicate type name"
        );

        return false;
    }

    // Register before parsing fields to permit pointer-to-self fields.
    if (!register_type_name(parser, name_token->text)) {
        return false;
    }

    if (!expect_token(
        parser,
        TokenKind::LeftBrace,
        "expected '{' after struct"
    )) {
        return false;
    }

    FieldDecl* fields = nullptr;
    std::size_t field_count = 0;
    std::size_t field_capacity = 0;

    while (true) {
        const Token* token = current_token(parser);

        if (token == nullptr || parser->has_error) {
            return false;
        }

        if (token->kind == TokenKind::RightBrace) {
            break;
        }

        if (token->kind == TokenKind::EndOfFile) {
            set_parser_error(
                parser,
                token->location,
                "expected '}' before end of file"
            );

            return false;
        }

        if (token->kind != TokenKind::Identifier) {
            set_parser_error(
                parser,
                token->location,
                "expected structure field name"
            );

            return false;
        }

        const Token* field_name = advance_token(parser);

        if (!expect_token(
            parser,
            TokenKind::Colon,
            "expected ':' after structure field name"
        )) {
            return false;
        }

        TypeNode* field_type = nullptr;

        if (!parse_type(parser, &field_type)) {
            return false;
        }

        if (!expect_token(
            parser,
            TokenKind::Semicolon,
            "expected ';' after structure field"
        )) {
            return false;
        }

        FieldDecl field{};

        if (!make_field_decl(
            field_name->text,
            field_type,
            field_name->location,
            &field
        )) {
            set_parser_error(
                parser,
                field_name->location,
                "unable to construct structure field"
            );

            return false;
        }

        if (!append_field(
            parser,
            &fields,
            &field_count,
            &field_capacity,
            &field
        )) {
            return false;
        }
    }

    if (!expect_token(
        parser,
        TokenKind::RightBrace,
        "expected '}' after structure fields"
    )) {
        return false;
    }

    if (!expect_token(
        parser,
        TokenKind::Semicolon,
        "expected ';' after structure declaration"
    )) {
        return false;
    }

    if (!make_struct_decl(
        parser->arena,
        name_token->location,
        name_token->text,
        fields,
        field_count,
        result
    )) {
        set_parser_error(
            parser,
            name_token->location,
            "unable to allocate structure declaration"
        );

        return false;
    }

    return true;
}

static bool parse_type_declaration(
    Parser* parser,
    Decl** result
) {
    if (parser == nullptr || result == nullptr) {
        return false;
    }

    *result = nullptr;

    if (!expect_token(
        parser,
        TokenKind::KwType,
        "expected 'type'"
    )) {
        return false;
    }

    const Token* name_token = current_token(parser);

    if (name_token == nullptr) {
        return false;
    }

    if (name_token->kind != TokenKind::Identifier) {
        set_parser_error(
            parser,
            name_token->location,
            "expected type name"
        );

        return false;
    }

    static_cast<void>(advance_token(parser));

    if (!expect_token(
        parser,
        TokenKind::Equal,
        "expected '=' after type name"
    )) {
        return false;
    }

    if (match_token(parser, TokenKind::KwStruct)) {
        return parse_struct_declaration(parser, name_token, result);
    }

    if (is_known_type_name(parser, name_token->text)) {
        set_parser_error(
            parser,
            name_token->location,
            "duplicate type name"
        );

        return false;
    }

    TypeNode* target_type = nullptr;

    if (!parse_type(parser, &target_type)) {
        return false;
    }

    if (!expect_token(
        parser,
        TokenKind::Semicolon,
        "expected ';' after type alias declaration"
    )) {
        return false;
    }

    if (!make_type_alias_decl(
        parser->arena,
        name_token->location,
        name_token->text,
        target_type,
        result
    )) {
        set_parser_error(
            parser,
            name_token->location,
            "unable to allocate type alias declaration"
        );

        return false;
    }

    if (!register_type_name(parser, name_token->text)) {
        return false;
    }

    return true;
}

// ============================================================
// Variable declaration parsing
// ============================================================

static bool parse_variable_declaration(
    Parser* parser,
    Decl** result
) {
    if (parser == nullptr || result == nullptr) {
        return false;
    }

    *result = nullptr;

    const Token* keyword = current_token(parser);
    if (keyword == nullptr ||
        (keyword->kind != TokenKind::KwLet &&
        keyword->kind != TokenKind::KwConst)) {
        set_parser_error(
            parser,
            keyword != nullptr ? keyword->location : SourceLocation{},
            "expected 'let' or 'const'"
        );
    return false;
        }

        const VariableKind variable_kind =
        keyword->kind == TokenKind::KwLet
        ? VariableKind::Let
        : VariableKind::Const;
        static_cast<void>(advance_token(parser));

        const Token* name_token = current_token(parser);
        if (name_token == nullptr || name_token->kind != TokenKind::Identifier) {
            set_parser_error(
                parser,
                name_token != nullptr ? name_token->location : keyword->location,
                "expected variable name"
            );
            return false;
        }
        static_cast<void>(advance_token(parser));

        if (!expect_token(
            parser,
            TokenKind::Colon,
            "expected ':' after variable name"
        )) {
            return false;
        }

        TypeNode* type = nullptr;
        if (!parse_type(parser, &type)) {
            return false;
        }

        Expr* initializer = nullptr;
        const bool has_initializer = match_token(parser, TokenKind::Equal);

        if (has_initializer && !parse_expression(parser, &initializer)) {
            return false;
        }

        if (variable_kind == VariableKind::Const && !has_initializer) {
            const Token* token = current_token(parser);
            set_parser_error(
                parser,
                token != nullptr ? token->location : name_token->location,
                "constant declaration requires an initializer"
            );
            return false;
        }

        if (!expect_token(
            parser,
            TokenKind::Semicolon,
            "expected ';' after variable declaration"
        )) {
            return false;
        }

        VariableDeclData variable{};
        if (!make_variable_decl_data(
            variable_kind,
            name_token->text,
            type,
            initializer,
            &variable
        )) {
            set_parser_error(
                parser,
                name_token->location,
                "unable to construct variable declaration"
            );
            return false;
        }

        if (!make_variable_decl(
            parser->arena,
            keyword->location,
            &variable,
            result
        )) {
            set_parser_error(
                parser,
                keyword->location,
                "unable to allocate variable declaration"
            );
            return false;
        }

        return true;
}


// ============================================================
// Statement parsing: local declarations and expression statements
// ============================================================

static bool append_statement(
    Parser* parser,
    Stmt*** statements,
    std::size_t* count,
    std::size_t* capacity,
    Stmt* statement
) {
    if (parser == nullptr || statements == nullptr || count == nullptr ||
        capacity == nullptr || statement == nullptr) {
        return false;
        }

        if (*count == *capacity) {
            const std::size_t new_capacity = (*capacity == 0) ? 4 : *capacity * 2;
            if (new_capacity < *capacity ||
                new_capacity > std::numeric_limits<std::size_t>::max() / sizeof(Stmt*)) {
                set_parser_error(parser, current_token(parser)->location,
                                 "statement capacity overflow");
                return false;
                }

                void* memory = nullptr;
            if (!arena_allocate_array(parser->arena, new_capacity, sizeof(Stmt*),
                alignof(Stmt*), &memory)) {
                set_parser_error(parser, current_token(parser)->location,
                                 "unable to allocate statement storage");
                return false;
                }

                auto** new_statements = static_cast<Stmt**>(memory);
            for (std::size_t i = 0; i < *count; ++i) {
                new_statements[i] = (*statements)[i];
            }
            *statements = new_statements;
            *capacity = new_capacity;
        }

        (*statements)[*count] = statement;
        ++(*count);
        return true;
}

static bool parse_local_variable_declaration(Parser* parser, Stmt** result) {
    if (parser == nullptr || result == nullptr) {
        return false;
    }
    *result = nullptr;

    const Token* keyword = current_token(parser);
    if (keyword == nullptr ||
        (keyword->kind != TokenKind::KwLet && keyword->kind != TokenKind::KwConst)) {
        set_parser_error(parser, keyword != nullptr ? keyword->location : SourceLocation{},
                         "expected 'let' or 'const'");
        return false;
        }

        const VariableKind kind = keyword->kind == TokenKind::KwLet
        ? VariableKind::Let : VariableKind::Const;
    static_cast<void>(advance_token(parser));

    const Token* name = current_token(parser);
    if (name == nullptr || name->kind != TokenKind::Identifier) {
        set_parser_error(parser, name != nullptr ? name->location : keyword->location,
                         "expected variable name");
        return false;
    }
    static_cast<void>(advance_token(parser));

    if (!expect_token(parser, TokenKind::Colon, "expected ':' after variable name")) {
        return false;
    }

    TypeNode* type = nullptr;
    if (!parse_type(parser, &type)) {
        return false;
    }

    Expr* initializer = nullptr;
    const bool has_initializer = match_token(parser, TokenKind::Equal);
    if (has_initializer && !parse_expression(parser, &initializer)) {
        return false;
    }
    if (kind == VariableKind::Const && !has_initializer) {
        const Token* token = current_token(parser);
        set_parser_error(parser, token != nullptr ? token->location : name->location,
                         "constant declaration requires an initializer");
        return false;
    }

    if (!expect_token(parser, TokenKind::Semicolon,
        "expected ';' after variable declaration")) {
        return false;
        }

        VariableDeclData variable{};
    if (!make_variable_decl_data(kind, name->text, type, initializer, &variable)) {
        set_parser_error(parser, name->location, "unable to construct variable declaration");
        return false;
    }
    if (!make_variable_decl_stmt(parser->arena, keyword->location, &variable, result)) {
        set_parser_error(parser, keyword->location, "unable to allocate variable declaration statement");
        return false;
    }
    return true;
}

static bool parse_block_statement(Parser* parser, Stmt** result);
static bool parse_statement(Parser* parser, Stmt** result);

static bool parse_if_statement(Parser* parser, Stmt** result) {
    if (parser == nullptr || result == nullptr) {
        return false;
    }
    *result = nullptr;

    const Token* keyword = current_token(parser);
    if (keyword == nullptr || keyword->kind != TokenKind::KwIf) {
        set_parser_error(parser, keyword != nullptr ? keyword->location : SourceLocation{},
                         "expected 'if'");
        return false;
    }
    static_cast<void>(advance_token(parser));

    Expr* condition = nullptr;
    if (!parse_expression(parser, &condition)) {
        return false;
    }

    Stmt* then_branch = nullptr;
    if (!parse_block_statement(parser, &then_branch)) {
        return false;
    }

    Stmt* else_branch = nullptr;
    if (match_token(parser, TokenKind::KwElse)) {
        if (current_token(parser)->kind == TokenKind::KwIf) {
            if (!parse_if_statement(parser, &else_branch)) {
                return false;
            }
        } else if (!parse_block_statement(parser, &else_branch)) {
            return false;
        }
    }

    if (!make_if_stmt(parser->arena, keyword->location, condition,
        then_branch, else_branch, result)) {
        set_parser_error(parser, keyword->location, "unable to allocate if statement");
    return false;
        }
        return true;
}

static bool parse_for_initializer(Parser* parser, ForInitializer* result) {
    if (parser == nullptr || result == nullptr) {
        return false;
    }

    const Token* token = current_token(parser);
    if (token == nullptr) {
        return false;
    }

    if (token->kind == TokenKind::KwLet || token->kind == TokenKind::KwConst) {
        const VariableKind kind = token->kind == TokenKind::KwLet
        ? VariableKind::Let : VariableKind::Const;
        static_cast<void>(advance_token(parser));

        const Token* name = current_token(parser);
        if (name == nullptr || name->kind != TokenKind::Identifier) {
            set_parser_error(parser, name != nullptr ? name->location : token->location,
                             "expected variable name in for initializer");
            return false;
        }
        static_cast<void>(advance_token(parser));
        if (!expect_token(parser, TokenKind::Colon,
            "expected ':' after for initializer variable name")) {
            return false;
            }
            TypeNode* type = nullptr;
        if (!parse_type(parser, &type)) {
            return false;
        }
        Expr* initializer = nullptr;
        const bool has_initializer = match_token(parser, TokenKind::Equal);
        if (has_initializer && !parse_expression(parser, &initializer)) {
            return false;
        }
        if (kind == VariableKind::Const && !has_initializer) {
            set_parser_error(parser, name->location,
                             "constant for initializer requires an initializer");
            return false;
        }
        if (!make_for_initializer_variable(kind, name->text, type,
            initializer, result)) {
            set_parser_error(parser, name->location,
                             "unable to construct for initializer variable");
            return false;
            }
            return true;
    }

    Expr* expression = nullptr;
    if (!parse_expression(parser, &expression)) {
        return false;
    }
    if (!make_for_initializer_expression(expression, result)) {
        set_parser_error(parser, token->location,
                         "unable to construct for initializer expression");
        return false;
    }
    return true;
}

static bool parse_for_statement(Parser* parser, Stmt** result) {
    if (parser == nullptr || result == nullptr) {
        return false;
    }
    *result = nullptr;

    const Token* keyword = current_token(parser);
    if (keyword == nullptr || keyword->kind != TokenKind::KwFor) {
        set_parser_error(parser, keyword != nullptr ? keyword->location : SourceLocation{},
                         "expected 'for'");
        return false;
    }
    static_cast<void>(advance_token(parser));

    const Token* first = current_token(parser);
    if (first == nullptr) {
        return false;
    }

    ForInitializer initializer{};
    make_for_initializer_none(&initializer);
    bool c_style = false;

    if (first->kind == TokenKind::Semicolon) {
        c_style = true;
    } else if (first->kind == TokenKind::KwLet ||
        first->kind == TokenKind::KwConst) {
        c_style = true;
    if (!parse_for_initializer(parser, &initializer)) {
        return false;
    }
        } else {
            // Parse once to distinguish `for condition {}` from an expression
            // initializer in `for expression; condition; update {}`.
            Expr* first_expression = nullptr;
            if (!parse_expression(parser, &first_expression)) {
                return false;
            }
            if (current_token(parser)->kind == TokenKind::Semicolon) {
                c_style = true;
                if (!make_for_initializer_expression(first_expression, &initializer)) {
                    set_parser_error(parser, first->location,
                                     "unable to construct for initializer expression");
                    return false;
                }
            } else {
                Stmt* body = nullptr;
                if (!parse_block_statement(parser, &body)) {
                    return false;
                }
                if (!make_condition_for_stmt(parser->arena, keyword->location,
                    first_expression, body, result)) {
                    set_parser_error(parser, keyword->location,
                                     "unable to allocate condition-based for statement");
                    return false;
                    }
                    return true;
            }
        }

        if (!c_style || !expect_token(parser, TokenKind::Semicolon,
            "expected ';' after for initializer")) {
            return false;
            }

            Expr* condition = nullptr;
        if (current_token(parser)->kind != TokenKind::Semicolon &&
            !parse_expression(parser, &condition)) {
            return false;
            }
            if (!expect_token(parser, TokenKind::Semicolon,
                "expected ';' after for condition")) {
                return false;
                }

                Expr* update = nullptr;
            if (current_token(parser)->kind != TokenKind::LeftBrace &&
                !parse_expression(parser, &update)) {
                return false;
                }

                Stmt* body = nullptr;
            if (!parse_block_statement(parser, &body)) {
                return false;
            }
            if (!make_c_style_for_stmt(parser->arena, keyword->location,
                &initializer, condition, update, body, result)) {
                set_parser_error(parser, keyword->location,
                                 "unable to allocate C-style for statement");
                return false;
                }
                return true;
}

static bool parse_statement(Parser* parser, Stmt** result) {
    if (parser == nullptr || result == nullptr) {
        return false;
    }
    *result = nullptr;

    const Token* token = current_token(parser);
    if (token == nullptr) {
        return false;
    }

    switch (token->kind) {
        case TokenKind::KwLet:
        case TokenKind::KwConst:
            return parse_local_variable_declaration(parser, result);

        case TokenKind::LeftBrace:
            return parse_block_statement(parser, result);

        case TokenKind::KwIf:
            return parse_if_statement(parser, result);

        case TokenKind::KwFor:
            return parse_for_statement(parser, result);

        case TokenKind::KwBreak:
            static_cast<void>(advance_token(parser));
            if (!expect_token(parser, TokenKind::Semicolon,
                "expected ';' after break")) {
                return false;
                }
                if (!make_break_stmt(parser->arena, token->location, result)) {
                    set_parser_error(parser, token->location,
                                     "unable to allocate break statement");
                    return false;
                }
                return true;

        case TokenKind::KwContinue:
            static_cast<void>(advance_token(parser));
            if (!expect_token(parser, TokenKind::Semicolon,
                "expected ';' after continue")) {
                return false;
                }
                if (!make_continue_stmt(parser->arena, token->location, result)) {
                    set_parser_error(parser, token->location,
                                     "unable to allocate continue statement");
                    return false;
                }
                return true;

        case TokenKind::KwReturn: {
            static_cast<void>(advance_token(parser));
            Expr* value = nullptr;
            if (current_token(parser)->kind != TokenKind::Semicolon &&
                !parse_expression(parser, &value)) {
                return false;
                }
                if (!expect_token(parser, TokenKind::Semicolon,
                    "expected ';' after return statement")) {
                    return false;
                    }
                    if (!make_return_stmt(parser->arena, token->location, value, result)) {
                        set_parser_error(parser, token->location,
                                         "unable to allocate return statement");
                        return false;
                    }
                    return true;
        }

        default:
            break;
    }

    Expr* expression = nullptr;
    if (!parse_expression(parser, &expression)) {
        return false;
    }
    if (!expect_token(parser, TokenKind::Semicolon,
        "expected ';' after expression")) {
        return false;
        }
        if (!make_expression_stmt(parser->arena, token->location, expression, result)) {
            set_parser_error(parser, token->location,
                             "unable to allocate expression statement");
            return false;
        }
        return true;
}

static bool parse_block_statement(Parser* parser, Stmt** result) {
    if (parser == nullptr || result == nullptr) {
        return false;
    }
    *result = nullptr;

    const Token* opening = current_token(parser);
    if (!expect_token(parser, TokenKind::LeftBrace, "expected '{' to begin block")) {
        return false;
    }

    Stmt** statements = nullptr;
    std::size_t count = 0;
    std::size_t capacity = 0;

    while (true) {
        const Token* token = current_token(parser);
        if (token == nullptr) {
            return false;
        }
        if (token->kind == TokenKind::RightBrace) {
            break;
        }
        if (token->kind == TokenKind::EndOfFile) {
            set_parser_error(parser, token->location, "expected '}' before end of file");
            return false;
        }

        Stmt* statement = nullptr;
        if (!parse_statement(parser, &statement)) {
            return false;
        }
        if (!append_statement(parser, &statements, &count, &capacity, statement)) {
            return false;
        }
    }

    static_cast<void>(advance_token(parser));
    if (!make_block_stmt(parser->arena, opening->location, statements, count, result)) {
        set_parser_error(parser, opening->location, "unable to allocate block statement");
        return false;
    }
    return true;
}

// ============================================================
// Function declaration parsing
// ============================================================

static bool append_parameter(
    Parser* parser,
    Parameter** parameters,
    std::size_t* count,
    std::size_t* capacity,
    const Parameter* parameter
) {
    if (*count == *capacity) {
        const std::size_t new_capacity = (*capacity == 0) ? 4 : *capacity * 2;
        if (new_capacity < *capacity ||
            new_capacity > std::numeric_limits<std::size_t>::max() / sizeof(Parameter)) {
            set_parser_error(parser, current_token(parser)->location,
                             "parameter capacity overflow");
            return false;
            }
            void* memory = nullptr;
        if (!arena_allocate_array(parser->arena, new_capacity, sizeof(Parameter),
            alignof(Parameter), &memory)) {
            set_parser_error(parser, current_token(parser)->location,
                             "unable to allocate parameter storage");
            return false;
            }
            auto* new_parameters = static_cast<Parameter*>(memory);
        for (std::size_t i = 0; i < *count; ++i) {
            std::construct_at(&new_parameters[i], (*parameters)[i]);
        }
        *parameters = new_parameters;
        *capacity = new_capacity;
    }
    std::construct_at(&(*parameters)[*count], *parameter);
    ++(*count);
    return true;
}

static bool parse_function_declaration(Parser* parser, Decl** result) {
    const Token* keyword = current_token(parser);
    if (keyword == nullptr || keyword->kind != TokenKind::KwFn) {
        set_parser_error(parser, keyword != nullptr ? keyword->location : SourceLocation{},
                         "expected 'fn'");
        return false;
    }
    static_cast<void>(advance_token(parser));

    const Token* name = current_token(parser);
    if (name == nullptr || name->kind != TokenKind::Identifier) {
        set_parser_error(parser, name != nullptr ? name->location : keyword->location,
                         "expected function name");
        return false;
    }
    static_cast<void>(advance_token(parser));
    if (!expect_token(parser, TokenKind::LeftParen, "expected '(' after function name")) {
        return false;
    }

    Parameter* parameters = nullptr;
    std::size_t parameter_count = 0;
    std::size_t parameter_capacity = 0;

    if (current_token(parser)->kind != TokenKind::RightParen) {
        while (true) {
            const Token* parameter_name = current_token(parser);
            if (parameter_name == nullptr || parameter_name->kind != TokenKind::Identifier) {
                set_parser_error(parser, parameter_name != nullptr ? parameter_name->location : name->location,
                                 "expected parameter name");
                return false;
            }
            static_cast<void>(advance_token(parser));
            if (!expect_token(parser, TokenKind::Colon, "expected ':' after parameter name")) {
                return false;
            }
            TypeNode* parameter_type = nullptr;
            if (!parse_type(parser, &parameter_type)) {
                return false;
            }
            Parameter parameter{};
            if (!make_parameter(parameter_name->text, parameter_type,
                parameter_name->location, &parameter) ||
                !append_parameter(parser, &parameters, &parameter_count,
                                  &parameter_capacity, &parameter)) {
                return false;
                                  }
                                  if (!match_token(parser, TokenKind::Comma)) {
                                      break;
                                  }
        }
    }

    if (!expect_token(parser, TokenKind::RightParen, "expected ')' after parameters") ||
        !expect_token(parser, TokenKind::Arrow, "expected '->' before return type")) {
        return false;
        }
        TypeNode* return_type = nullptr;
    if (!parse_type(parser, &return_type)) {
        return false;
    }
    Stmt* body = nullptr;
    if (!parse_block_statement(parser, &body)) {
        return false;
    }
    if (!make_function_decl(parser->arena, keyword->location, name->text,
        parameters, parameter_count, return_type, body, result)) {
        set_parser_error(parser, keyword->location, "unable to allocate function declaration");
    return false;
        }
        return true;
}

// ============================================================
// Program parsing
// ============================================================

bool parse_program(
    Parser* parser,
    Program* program
) {
    if (program != nullptr) {
        *program = Program{};
    }

    if (parser == nullptr ||
        program == nullptr ||
        parser->has_error ||
        parser->tokens == nullptr ||
        parser->token_count == 0 ||
        parser->arena == nullptr) {
        return false;
        }

        Decl** declarations = nullptr;
    std::size_t declaration_count = 0;
    std::size_t declaration_capacity = 0;

    while (true) {
        const Token* token = current_token(parser);

        if (token == nullptr) {
            return false;
        }

        if (token->kind == TokenKind::EndOfFile) {
            break;
        }

        Decl* declaration = nullptr;

        if (token->kind == TokenKind::KwType) {
            if (!parse_type_declaration(parser, &declaration)) {
                return false;
            }
        } else if (token->kind == TokenKind::KwLet ||
            token->kind == TokenKind::KwConst) {
            if (!parse_variable_declaration(parser, &declaration)) {
                return false;
            }
            } else if (token->kind == TokenKind::KwFn) {
                if (!parse_function_declaration(parser, &declaration)) {
                    return false;
                }
            } else {
                set_parser_error(
                    parser,
                    token->location,
                    "expected a type, variable, or function declaration"
                );

                return false;
            }

            if (!append_declaration(
                parser,
                &declarations,
                &declaration_count,
                &declaration_capacity,
                declaration
            )) {
                return false;
            }
    }

    if (!make_program(
        declarations,
        declaration_count,
        program
    )) {
        set_parser_error(
            parser,
            current_token(parser)->location,
                         "unable to construct program"
        );

        return false;
    }

    return true;
}
