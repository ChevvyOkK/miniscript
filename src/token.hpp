#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace ms {

// A region of source text. `line` and `column` are 1-based; the column counts
// Unicode code points, not bytes, so carets line up under UTF-8 text.
struct Span {
    std::uint32_t offset = 0;
    std::uint32_t length = 0;
    std::uint32_t line = 1;
    std::uint32_t column = 1;
};

enum class TokenType {
    // punctuation
    LeftParen, RightParen, LeftBrace, RightBrace, LeftBracket, RightBracket,
    Comma, Semicolon, Colon, Dot,
    // operators
    Plus, Minus, Star, Slash, Percent,
    Bang, BangEqual, Equal, EqualEqual, Less, LessEqual, Greater, GreaterEqual,
    // literals
    Identifier, String, Number,
    // keywords
    Let, Fn, If, Else, While, For, In, Return, Break, Continue, True, False, Nil, And, Or, Print,
    Eof
};

struct Token {
    TokenType type = TokenType::Eof;
    std::string_view lexeme;  // view into the source text
    std::string text;         // decoded value of a string literal
    double number = 0.0;      // value of a number literal
    Span span;
};

const char* tokenTypeName(TokenType type);

}  // namespace ms
