#include "token.hpp"

const char* token_kind_name(TokenKind kind) {
    switch (kind) {
        case TokenKind::EndOfFile:      return "EndOfFile";
        case TokenKind::Invalid:        return "Invalid";

        case TokenKind::Identifier:     return "Identifier";
        case TokenKind::IntegerLiteral: return "IntegerLiteral";

        case TokenKind::KwLet:          return "KwLet";
        case TokenKind::KwConst:        return "KwConst";
        case TokenKind::KwFn:           return "KwFn";
        case TokenKind::KwIf:           return "KwIf";
        case TokenKind::KwElse:         return "KwElse";
        case TokenKind::KwFor:          return "KwFor";
        case TokenKind::KwBreak:        return "KwBreak";
        case TokenKind::KwContinue:     return "KwContinue";
        case TokenKind::KwReturn:       return "KwReturn";
        case TokenKind::KwType:         return "KwType";
        case TokenKind::KwStruct:       return "KwStruct";
        case TokenKind::KwSizeof:       return "KwSizeof";

        case TokenKind::KwTrue:         return "KwTrue";
        case TokenKind::KwFalse:        return "KwFalse";
        case TokenKind::KwNullptr:      return "KwNullptr";

        case TokenKind::KwI8:           return "KwI8";
        case TokenKind::KwI16:          return "KwI16";
        case TokenKind::KwI32:          return "KwI32";
        case TokenKind::KwI64:          return "KwI64";
        case TokenKind::KwU8:           return "KwU8";
        case TokenKind::KwU16:          return "KwU16";
        case TokenKind::KwU32:          return "KwU32";
        case TokenKind::KwU64:          return "KwU64";
        case TokenKind::KwBool:         return "KwBool";
        case TokenKind::KwVoid:         return "KwVoid";

        case TokenKind::Plus:           return "Plus";
        case TokenKind::Minus:          return "Minus";
        case TokenKind::Star:           return "Star";
        case TokenKind::Slash:          return "Slash";
        case TokenKind::Percent:        return "Percent";

        case TokenKind::Ampersand:      return "Ampersand";
        case TokenKind::Pipe:           return "Pipe";
        case TokenKind::Caret:          return "Caret";
        case TokenKind::Tilde:          return "Tilde";
        case TokenKind::ShiftLeft:      return "ShiftLeft";
        case TokenKind::ShiftRight:     return "ShiftRight";

        case TokenKind::EqualEqual:     return "EqualEqual";
        case TokenKind::BangEqual:      return "BangEqual";
        case TokenKind::Less:           return "Less";
        case TokenKind::Greater:        return "Greater";
        case TokenKind::LessEqual:      return "LessEqual";
        case TokenKind::GreaterEqual:   return "GreaterEqual";

        case TokenKind::LogicalAnd:     return "LogicalAnd";
        case TokenKind::LogicalOr:      return "LogicalOr";
        case TokenKind::Bang:           return "Bang";

        case TokenKind::Equal:          return "Equal";

        case TokenKind::LeftParen:      return "LeftParen";
        case TokenKind::RightParen:     return "RightParen";
        case TokenKind::LeftBrace:      return "LeftBrace";
        case TokenKind::RightBrace:     return "RightBrace";
        case TokenKind::Colon:          return "Colon";
        case TokenKind::Semicolon:      return "Semicolon";
        case TokenKind::Comma:          return "Comma";
        case TokenKind::Dot:            return "Dot";

        case TokenKind::Arrow:          return "Arrow";
    }

    return "Unknown";
}
