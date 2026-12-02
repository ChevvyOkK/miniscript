#include "lexer.hpp"

#include <cstdlib>
#include <string>
#include <unordered_map>

namespace ms {
namespace {

bool isDigit(char c) {
    return c >= '0' && c <= '9';
}

bool isIdentStart(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

bool isIdentPart(char c) {
    return isIdentStart(c) || isDigit(c);
}

bool isContinuationByte(char c) {
    return (static_cast<unsigned char>(c) & 0xC0U) == 0x80U;
}

TokenType keywordOrIdentifier(std::string_view text) {
    static const std::unordered_map<std::string_view, TokenType> keywords = {
        {"let", TokenType::Let},       {"fn", TokenType::Fn},         {"if", TokenType::If},
        {"else", TokenType::Else},     {"while", TokenType::While},   {"for", TokenType::For},
        {"in", TokenType::In},         {"return", TokenType::Return}, {"true", TokenType::True},
        {"false", TokenType::False},   {"nil", TokenType::Nil},       {"and", TokenType::And},
        {"or", TokenType::Or},         {"print", TokenType::Print},
        {"break", TokenType::Break},   {"continue", TokenType::Continue},
    };
    const auto it = keywords.find(text);
    return it == keywords.end() ? TokenType::Identifier : it->second;
}

class Lexer {
public:
    explicit Lexer(std::string_view source) : src_(source) {}

    LexResult run() {
        for (;;) {
            skipTrivia();
            if (atEnd()) {
                break;
            }
            scanToken();
        }
        Token eof;
        eof.type = TokenType::Eof;
        eof.span = Span{static_cast<std::uint32_t>(pos_), 0, line_, col_};
        result_.tokens.push_back(std::move(eof));
        return std::move(result_);
    }

private:
    bool atEnd() const { return pos_ >= src_.size(); }

    char peek(std::size_t ahead = 0) const {
        return pos_ + ahead < src_.size() ? src_[pos_ + ahead] : '\0';
    }

    char advance() {
        const char c = src_[pos_++];
        if (c == '\n') {
            ++line_;
            col_ = 1;
        } else if (!isContinuationByte(c)) {
            ++col_;
        }
        return c;
    }

    bool match(char expected) {
        if (atEnd() || src_[pos_] != expected) {
            return false;
        }
        advance();
        return true;
    }

    Span spanFrom(std::size_t start, std::uint32_t line, std::uint32_t col) const {
        return Span{static_cast<std::uint32_t>(start), static_cast<std::uint32_t>(pos_ - start), line, col};
    }

    void add(TokenType type, std::size_t start, std::uint32_t line, std::uint32_t col) {
        Token t;
        t.type = type;
        t.lexeme = src_.substr(start, pos_ - start);
        t.span = spanFrom(start, line, col);
        result_.tokens.push_back(std::move(t));
    }

    void error(std::string message, Span span, std::string hint = {}) {
        result_.diagnostics.push_back(Diagnostic{std::move(message), span, std::move(hint)});
    }

    void skipTrivia() {
        for (;;) {
            const char c = peek();
            if (atEnd()) {
                return;
            }
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                advance();
            } else if (c == '/' && peek(1) == '/') {
                while (!atEnd() && peek() != '\n') {
                    advance();
                }
            } else {
                return;
            }
        }
    }

    void scanToken() {
        const std::size_t start = pos_;
        const std::uint32_t line = line_;
        const std::uint32_t col = col_;
        const char c = advance();
        switch (c) {
            case '(': add(TokenType::LeftParen, start, line, col); break;
            case ')': add(TokenType::RightParen, start, line, col); break;
            case '{': add(TokenType::LeftBrace, start, line, col); break;
            case '}': add(TokenType::RightBrace, start, line, col); break;
            case '[': add(TokenType::LeftBracket, start, line, col); break;
            case ']': add(TokenType::RightBracket, start, line, col); break;
            case ',': add(TokenType::Comma, start, line, col); break;
            case ';': add(TokenType::Semicolon, start, line, col); break;
            case ':': add(TokenType::Colon, start, line, col); break;
            case '.': add(TokenType::Dot, start, line, col); break;
            case '+': add(TokenType::Plus, start, line, col); break;
            case '-': add(TokenType::Minus, start, line, col); break;
            case '*': add(TokenType::Star, start, line, col); break;
            case '/': add(TokenType::Slash, start, line, col); break;
            case '%': add(TokenType::Percent, start, line, col); break;
            case '!': add(match('=') ? TokenType::BangEqual : TokenType::Bang, start, line, col); break;
            case '=': add(match('=') ? TokenType::EqualEqual : TokenType::Equal, start, line, col); break;
            case '<': add(match('=') ? TokenType::LessEqual : TokenType::Less, start, line, col); break;
            case '>': add(match('=') ? TokenType::GreaterEqual : TokenType::Greater, start, line, col); break;
            case '"': scanString(start, line, col); break;
            default:
                if (isDigit(c)) {
                    scanNumber(start, line, col);
                } else if (isIdentStart(c)) {
                    scanIdentifier(start, line, col);
                } else {
                    scanUnexpected(c, start, line, col);
                }
                break;
        }
    }

    void scanUnexpected(char c, std::size_t start, std::uint32_t line, std::uint32_t col) {
        while (isContinuationByte(peek()) && !atEnd()) {
            advance();
        }
        const Span span = spanFrom(start, line, col);
        const auto uc = static_cast<unsigned char>(c);
        if (uc < 0x20U || uc == 0x7FU) {
            error("unexpected control character", span);
            return;
        }
        std::string hint;
        if (c == '&') {
            hint = "logical and is spelled 'and'";
        } else if (c == '|') {
            hint = "logical or is spelled 'or'";
        }
        error("unexpected character '" + std::string(src_.substr(start, pos_ - start)) + "'", span,
              std::move(hint));
    }

    void scanString(std::size_t start, std::uint32_t line, std::uint32_t col) {
        std::string value;
        bool ok = true;
        for (;;) {
            if (atEnd() || peek() == '\n') {
                error("unterminated string literal", spanFrom(start, line, col),
                      "add a closing '\"' on the same line");
                return;
            }
            const char c = advance();
            if (c == '"') {
                break;
            }
            if (c != '\\') {
                value += c;
                continue;
            }
            if (atEnd() || peek() == '\n') {
                continue;  // reported as unterminated at the top of the loop
            }
            const std::size_t escStart = pos_ - 1;
            const std::uint32_t escCol = col_ - 1;
            const char e = advance();
            switch (e) {
                case 'n': value += '\n'; break;
                case 't': value += '\t'; break;
                case 'r': value += '\r'; break;
                case '0': value += '\0'; break;
                case '"': value += '"'; break;
                case '\\': value += '\\'; break;
                default:
                    ok = false;
                    error(std::string("unknown escape sequence '\\") + e + "'",
                          Span{static_cast<std::uint32_t>(escStart), 2, line_, escCol},
                          "valid escapes: \\n \\t \\r \\0 \\\" \\\\");
                    break;
            }
        }
        if (ok) {
            add(TokenType::String, start, line, col);
            result_.tokens.back().text = std::move(value);
        }
    }

    void scanNumber(std::size_t start, std::uint32_t line, std::uint32_t col) {
        while (isDigit(peek())) {
            advance();
        }
        if (peek() == '.' && isDigit(peek(1))) {
            advance();
            while (isDigit(peek())) {
                advance();
            }
        }
        if (isIdentStart(peek())) {
            while (isIdentPart(peek())) {
                advance();
            }
            error("invalid number literal '" + std::string(src_.substr(start, pos_ - start)) + "'",
                  spanFrom(start, line, col), "separate the number from the identifier");
            return;
        }
        add(TokenType::Number, start, line, col);
        Token& t = result_.tokens.back();
        t.number = std::strtod(std::string(t.lexeme).c_str(), nullptr);
    }

    void scanIdentifier(std::size_t start, std::uint32_t line, std::uint32_t col) {
        while (isIdentPart(peek())) {
            advance();
        }
        add(keywordOrIdentifier(src_.substr(start, pos_ - start)), start, line, col);
    }

    std::string_view src_;
    std::size_t pos_ = 0;
    std::uint32_t line_ = 1;
    std::uint32_t col_ = 1;
    LexResult result_;
};

}  // namespace

LexResult lex(std::string_view source) {
    return Lexer(source).run();
}

const char* tokenTypeName(TokenType type) {
    const char* name = "?";
    switch (type) {
        case TokenType::LeftParen: name = "'('"; break;
        case TokenType::RightParen: name = "')'"; break;
        case TokenType::LeftBrace: name = "'{'"; break;
        case TokenType::RightBrace: name = "'}'"; break;
        case TokenType::LeftBracket: name = "'['"; break;
        case TokenType::RightBracket: name = "']'"; break;
        case TokenType::Comma: name = "','"; break;
        case TokenType::Semicolon: name = "';'"; break;
        case TokenType::Colon: name = "':'"; break;
        case TokenType::Dot: name = "'.'"; break;
        case TokenType::Plus: name = "'+'"; break;
        case TokenType::Minus: name = "'-'"; break;
        case TokenType::Star: name = "'*'"; break;
        case TokenType::Slash: name = "'/'"; break;
        case TokenType::Percent: name = "'%'"; break;
        case TokenType::Bang: name = "'!'"; break;
        case TokenType::BangEqual: name = "'!='"; break;
        case TokenType::Equal: name = "'='"; break;
        case TokenType::EqualEqual: name = "'=='"; break;
        case TokenType::Less: name = "'<'"; break;
        case TokenType::LessEqual: name = "'<='"; break;
        case TokenType::Greater: name = "'>'"; break;
        case TokenType::GreaterEqual: name = "'>='"; break;
        case TokenType::Identifier: name = "identifier"; break;
        case TokenType::String: name = "string"; break;
        case TokenType::Number: name = "number"; break;
        case TokenType::Let: name = "'let'"; break;
        case TokenType::Fn: name = "'fn'"; break;
        case TokenType::If: name = "'if'"; break;
        case TokenType::Else: name = "'else'"; break;
        case TokenType::While: name = "'while'"; break;
        case TokenType::For: name = "'for'"; break;
        case TokenType::In: name = "'in'"; break;
        case TokenType::Return: name = "'return'"; break;
        case TokenType::Break: name = "'break'"; break;
        case TokenType::Continue: name = "'continue'"; break;
        case TokenType::True: name = "'true'"; break;
        case TokenType::False: name = "'false'"; break;
        case TokenType::Nil: name = "'nil'"; break;
        case TokenType::And: name = "'and'"; break;
        case TokenType::Or: name = "'or'"; break;
        case TokenType::Print: name = "'print'"; break;
        case TokenType::Eof: name = "end of input"; break;
    }
    return name;
}

}  // namespace ms
