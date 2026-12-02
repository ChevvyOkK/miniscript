#include "parser.hpp"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>

#include "lexer.hpp"

namespace ms {
namespace {

Span join(const Span& a, const Span& b) {
    const std::uint32_t end = b.offset + b.length;
    Span s = a;
    s.length = end > a.offset ? end - a.offset : a.length;
    return s;
}

struct OpInfo {
    int precedence = 0;
    bool logical = false;
    BinaryOp binary = BinaryOp::Add;
    LogicalOp logic = LogicalOp::And;
};

OpInfo arith(int prec, BinaryOp op) {
    OpInfo i;
    i.precedence = prec;
    i.binary = op;
    return i;
}

OpInfo logic(int prec, LogicalOp op) {
    OpInfo i;
    i.precedence = prec;
    i.logical = true;
    i.logic = op;
    return i;
}

// Binding powers for the Pratt loop; all binary operators are left-associative.
std::optional<OpInfo> infixInfo(TokenType type) {
    switch (type) {
        case TokenType::Or: return logic(1, LogicalOp::Or);
        case TokenType::And: return logic(2, LogicalOp::And);
        case TokenType::EqualEqual: return arith(3, BinaryOp::Eq);
        case TokenType::BangEqual: return arith(3, BinaryOp::Ne);
        case TokenType::Less: return arith(4, BinaryOp::Lt);
        case TokenType::LessEqual: return arith(4, BinaryOp::Le);
        case TokenType::Greater: return arith(4, BinaryOp::Gt);
        case TokenType::GreaterEqual: return arith(4, BinaryOp::Ge);
        case TokenType::Plus: return arith(5, BinaryOp::Add);
        case TokenType::Minus: return arith(5, BinaryOp::Sub);
        case TokenType::Star: return arith(6, BinaryOp::Mul);
        case TokenType::Slash: return arith(6, BinaryOp::Div);
        case TokenType::Percent: return arith(6, BinaryOp::Mod);
        default: return std::nullopt;
    }
}

constexpr int kLowestPrecedence = 1;

class Parser {
public:
    Parser(std::vector<Token> tokens, std::vector<Diagnostic> diagnostics)
        : tokens_(std::move(tokens)), diagnostics_(std::move(diagnostics)) {}

    ParseResult run() {
        ParseResult result;
        while (!check(TokenType::Eof)) {
            if (StmtPtr s = declaration()) {
                result.program.push_back(std::move(s));
            }
        }
        std::stable_sort(diagnostics_.begin(), diagnostics_.end(),
                         [](const Diagnostic& a, const Diagnostic& b) { return a.span.offset < b.span.offset; });
        result.diagnostics = std::move(diagnostics_);
        return result;
    }

private:
    // Thrown after a diagnostic was recorded; caught in declaration() to resynchronize.
    struct ParseError {};

    struct DepthGuard {
        int& depth;
        explicit DepthGuard(int& d) : depth(d) { ++depth; }
        ~DepthGuard() { --depth; }
        DepthGuard(const DepthGuard&) = delete;
        DepthGuard& operator=(const DepthGuard&) = delete;
    };

    // ---- token helpers ------------------------------------------------------

    const Token& peek() const { return tokens_[current_]; }
    const Token& previous() const { return tokens_[current_ - 1]; }
    bool check(TokenType type) const { return peek().type == type; }

    const Token& advance() {
        if (!check(TokenType::Eof)) {
            ++current_;
        }
        return previous();
    }

    bool match(TokenType type) {
        if (!check(type)) {
            return false;
        }
        advance();
        return true;
    }

    void record(Span span, std::string message, std::string hint = {}) {
        diagnostics_.push_back(Diagnostic{std::move(message), span, std::move(hint)});
    }

    [[noreturn]] void fail(Span span, std::string message, std::string hint = {}) {
        record(span, std::move(message), std::move(hint));
        throw ParseError{};
    }

    // Where to point when a token is missing: at the end of the previous token if
    // the current one is on another line (or is the end of input), else at the current one.
    Span expectedSpan() const {
        const Token& cur = peek();
        if (current_ == 0) {
            return cur.span;
        }
        const Token& prev = tokens_[current_ - 1];
        if (cur.type == TokenType::Eof || cur.span.line != prev.span.line) {
            return prev.span;
        }
        return cur.span;
    }

    const Token& consume(TokenType type, const std::string& message, std::string hint = {}) {
        if (check(type)) {
            return advance();
        }
        fail(expectedSpan(), message, std::move(hint));
    }

    // Skips tokens until a likely statement boundary. `startPos` is where the failed
    // declaration began; at least one token is consumed so the parser always progresses.
    void synchronize(std::size_t startPos) {
        if (current_ == startPos && !check(TokenType::Eof)) {
            advance();
        }
        while (!check(TokenType::Eof)) {
            if (previous().type == TokenType::Semicolon) {
                return;
            }
            switch (peek().type) {
                case TokenType::RightBrace:
                case TokenType::Let:
                case TokenType::Fn:
                case TokenType::If:
                case TokenType::While:
                case TokenType::For:
                case TokenType::Return:
                case TokenType::Break:
                case TokenType::Continue:
                case TokenType::Print:
                    return;
                default:
                    break;
            }
            advance();
        }
    }

    // ---- statements ---------------------------------------------------------

    StmtPtr declaration() {
        const std::size_t startPos = current_;
        try {
            if (match(TokenType::Let)) {
                return letDeclaration();
            }
            if (check(TokenType::Fn) && tokens_[current_ + 1].type == TokenType::Identifier) {
                advance();
                return fnDeclaration();
            }
            return statement();
        } catch (const ParseError&) {
            synchronize(startPos);
            return nullptr;
        }
    }

    StmtPtr letDeclaration() {
        const Span kw = previous().span;
        const Token& name = consume(TokenType::Identifier, "expected variable name after 'let'");
        ExprPtr init;
        if (match(TokenType::Equal)) {
            init = expression();
        }
        const Token& semi = consume(TokenType::Semicolon, "expected ';' after variable declaration",
                                    "add ';' at the end of the statement");
        return makeStmt(LetStmt{std::string(name.lexeme), std::move(init)}, join(kw, semi.span));
    }

    StmtPtr fnDeclaration() {
        const Span kw = previous().span;
        const Token& name = consume(TokenType::Identifier, "expected function name");
        FunctionPtr decl = function(std::string(name.lexeme), kw);
        return makeStmt(FnStmt{std::move(decl)}, kw);
    }

    // Parses `(params) { body }`; the name and `fn` keyword are already consumed.
    FunctionPtr function(std::string name, Span startSpan) {
        consume(TokenType::LeftParen, "expected '(' before function parameters");
        auto decl = std::make_shared<FunctionDecl>();
        decl->name = std::move(name);
        decl->span = startSpan;
        if (!check(TokenType::RightParen)) {
            do {
                const Token& p = consume(TokenType::Identifier, "expected parameter name");
                const std::string pname(p.lexeme);
                if (std::find(decl->params.begin(), decl->params.end(), pname) != decl->params.end()) {
                    record(p.span, "duplicate parameter '" + pname + "'");
                }
                decl->params.push_back(pname);
            } while (match(TokenType::Comma));
        }
        consume(TokenType::RightParen, "expected ')' after parameters");
        const Token& open = consume(TokenType::LeftBrace, "expected '{' before function body");
        DepthGuard guard(functionDepth_);
        const int savedLoopDepth = loopDepth_;
        loopDepth_ = 0;  // `break` inside a function body cannot leave an enclosing loop
        try {
            decl->body = blockBody(open);
        } catch (...) {
            loopDepth_ = savedLoopDepth;
            throw;
        }
        loopDepth_ = savedLoopDepth;
        return decl;
    }

    // Statements up to and including the closing '}' (the '{' is already consumed).
    std::vector<StmtPtr> blockBody(const Token& open) {
        std::vector<StmtPtr> body;
        while (!check(TokenType::RightBrace) && !check(TokenType::Eof)) {
            if (StmtPtr s = declaration()) {
                body.push_back(std::move(s));
            }
        }
        consume(TokenType::RightBrace, "expected '}' to close the block",
                "the block was opened on line " + std::to_string(open.span.line));
        return body;
    }

    StmtPtr block() {
        const Token& open = previous();  // the '{'
        const Span span = open.span;
        std::vector<StmtPtr> body = blockBody(open);
        return makeStmt(BlockStmt{std::move(body)}, span);
    }

    StmtPtr statement() {
        if (match(TokenType::Print)) {
            return printStatement();
        }
        if (match(TokenType::If)) {
            return ifStatement();
        }
        if (match(TokenType::While)) {
            return whileStatement();
        }
        if (match(TokenType::For)) {
            return forStatement();
        }
        if (match(TokenType::Return)) {
            return returnStatement();
        }
        if (match(TokenType::Break) || match(TokenType::Continue)) {
            return jumpStatement();
        }
        if (match(TokenType::LeftBrace)) {
            return block();
        }
        return expressionStatement();
    }

    StmtPtr printStatement() {
        const Span kw = previous().span;
        ExprPtr value = expression();
        consume(TokenType::Semicolon, "expected ';' after the printed value", "add ';' at the end of the statement");
        return makeStmt(PrintStmt{std::move(value)}, kw);
    }

    StmtPtr ifStatement() {
        const Span kw = previous().span;
        ExprPtr cond = expression();
        consume(TokenType::LeftBrace, "expected '{' after the 'if' condition");
        StmtPtr thenBranch = block();
        StmtPtr elseBranch;
        if (match(TokenType::Else)) {
            if (match(TokenType::If)) {
                elseBranch = ifStatement();
            } else {
                consume(TokenType::LeftBrace, "expected '{' or 'if' after 'else'");
                elseBranch = block();
            }
        }
        return makeStmt(IfStmt{std::move(cond), std::move(thenBranch), std::move(elseBranch)}, kw);
    }

    StmtPtr whileStatement() {
        const Span kw = previous().span;
        ExprPtr cond = expression();
        consume(TokenType::LeftBrace, "expected '{' after the 'while' condition");
        DepthGuard loop(loopDepth_);
        StmtPtr body = block();
        return makeStmt(WhileStmt{std::move(cond), std::move(body)}, kw);
    }

    StmtPtr forStatement() {
        const Span kw = previous().span;
        const Token& var = consume(TokenType::Identifier, "expected loop variable after 'for'");
        const std::string name(var.lexeme);
        consume(TokenType::In, "expected 'in' after the loop variable", "loops look like: for x in items { ... }");
        ExprPtr iterable = expression();
        consume(TokenType::LeftBrace, "expected '{' after the 'for' iterable");
        DepthGuard loop(loopDepth_);
        StmtPtr body = block();
        return makeStmt(ForStmt{name, std::move(iterable), std::move(body)}, kw);
    }

    StmtPtr returnStatement() {
        const Token& kw = previous();
        if (functionDepth_ == 0) {
            record(kw.span, "'return' outside of a function");
        }
        ExprPtr value;
        if (!check(TokenType::Semicolon)) {
            value = expression();
        }
        consume(TokenType::Semicolon, "expected ';' after return value", "add ';' at the end of the statement");
        return makeStmt(ReturnStmt{std::move(value)}, kw.span);
    }

    StmtPtr jumpStatement() {
        const Token& kw = previous();
        const bool isBreak = kw.type == TokenType::Break;
        const Span span = kw.span;
        if (loopDepth_ == 0) {
            record(span, std::string("'") + (isBreak ? "break" : "continue") + "' outside of a loop");
        }
        consume(TokenType::Semicolon, std::string("expected ';' after '") + (isBreak ? "break" : "continue") + "'");
        if (isBreak) {
            return makeStmt(BreakStmt{}, span);
        }
        return makeStmt(ContinueStmt{}, span);
    }

    StmtPtr expressionStatement() {
        ExprPtr expr = expression();
        const Span span = expr->span;
        consume(TokenType::Semicolon, "expected ';' after expression", "add ';' at the end of the statement");
        return makeStmt(ExprStmt{std::move(expr)}, span);
    }

    // ---- expressions --------------------------------------------------------

    ExprPtr expression() { return assignment(); }

    ExprPtr assignment() {
        ExprPtr target = binary(kLowestPrecedence);
        if (match(TokenType::Equal)) {
            ExprPtr value = assignment();  // right-associative
            const bool assignable =
                std::holds_alternative<Variable>(target->node) || std::holds_alternative<Index>(target->node);
            if (!assignable) {
                record(target->span, "invalid assignment target",
                       "only variables, list/map elements and fields can be assigned to");
                return target;
            }
            const Span span = join(target->span, value->span);
            return makeExpr(Assign{std::move(target), std::move(value)}, span);
        }
        return target;
    }

    // Pratt loop: keep absorbing infix operators whose precedence is at least minPrec.
    ExprPtr binary(int minPrec) {
        ExprPtr left = unary();
        for (;;) {
            const std::optional<OpInfo> info = infixInfo(peek().type);
            if (!info || info->precedence < minPrec) {
                break;
            }
            advance();
            ExprPtr right = binary(info->precedence + 1);
            const Span span = join(left->span, right->span);
            if (info->logical) {
                left = makeExpr(Logical{info->logic, std::move(left), std::move(right)}, span);
            } else {
                left = makeExpr(Binary{info->binary, std::move(left), std::move(right)}, span);
            }
        }
        return left;
    }

    ExprPtr unary() {
        if (match(TokenType::Minus) || match(TokenType::Bang)) {
            const Token& op = previous();
            const UnaryOp kind = op.type == TokenType::Minus ? UnaryOp::Negate : UnaryOp::Not;
            const Span opSpan = op.span;
            ExprPtr operand = unary();
            const Span span = join(opSpan, operand->span);
            return makeExpr(Unary{kind, std::move(operand)}, span);
        }
        return postfix();
    }

    ExprPtr postfix() {
        ExprPtr expr = primary();
        for (;;) {
            if (match(TokenType::LeftParen)) {
                std::vector<ExprPtr> args;
                if (!check(TokenType::RightParen)) {
                    do {
                        args.push_back(expression());
                    } while (match(TokenType::Comma));
                }
                const Token& close = consume(TokenType::RightParen, "expected ')' after call arguments");
                const Span span = join(expr->span, close.span);
                expr = makeExpr(Call{std::move(expr), std::move(args)}, span);
            } else if (match(TokenType::LeftBracket)) {
                ExprPtr index = expression();
                const Token& close = consume(TokenType::RightBracket, "expected ']' after index");
                const Span span = join(expr->span, close.span);
                expr = makeExpr(Index{std::move(expr), std::move(index)}, span);
            } else if (match(TokenType::Dot)) {
                const Token& name = consume(TokenType::Identifier, "expected a field name after '.'");
                ExprPtr key = makeExpr(StringLit{std::string(name.lexeme)}, name.span);
                const Span span = join(expr->span, name.span);
                expr = makeExpr(Index{std::move(expr), std::move(key)}, span);
            } else {
                break;
            }
        }
        return expr;
    }

    ExprPtr primary() {
        const Token& t = peek();
        switch (t.type) {
            case TokenType::Number:
                advance();
                return makeExpr(NumberLit{t.number}, t.span);
            case TokenType::String:
                advance();
                return makeExpr(StringLit{t.text}, t.span);
            case TokenType::True:
                advance();
                return makeExpr(BoolLit{true}, t.span);
            case TokenType::False:
                advance();
                return makeExpr(BoolLit{false}, t.span);
            case TokenType::Nil:
                advance();
                return makeExpr(NilLit{}, t.span);
            case TokenType::Identifier:
                advance();
                return makeExpr(Variable{std::string(t.lexeme)}, t.span);
            case TokenType::LeftParen: {
                advance();
                ExprPtr inner = expression();
                consume(TokenType::RightParen, "expected ')' after expression");
                return inner;
            }
            case TokenType::LeftBracket:
                advance();
                return listLiteral(t.span);
            case TokenType::LeftBrace:
                advance();
                return mapLiteral(t.span);
            case TokenType::Fn: {
                advance();
                FunctionPtr decl = function(std::string(), t.span);
                return makeExpr(FunctionExpr{std::move(decl)}, t.span);
            }
            default:
                break;
        }
        fail(t.span, std::string("expected expression, found ") + tokenTypeName(t.type));
    }

    ExprPtr listLiteral(Span open) {
        std::vector<ExprPtr> elements;
        while (!check(TokenType::RightBracket) && !check(TokenType::Eof)) {
            elements.push_back(expression());
            if (!match(TokenType::Comma)) {
                break;
            }
        }
        const Token& close = consume(TokenType::RightBracket, "expected ']' to close the list",
                                     "the list was opened on line " + std::to_string(open.line));
        return makeExpr(ListLit{std::move(elements)}, join(open, close.span));
    }

    ExprPtr mapLiteral(Span open) {
        std::vector<MapEntry> entries;
        while (!check(TokenType::RightBrace) && !check(TokenType::Eof)) {
            std::string key;
            if (match(TokenType::Identifier)) {
                key = std::string(previous().lexeme);
            } else if (match(TokenType::String)) {
                key = previous().text;
            } else {
                fail(peek().span, "expected a map key (identifier or string)");
            }
            consume(TokenType::Colon, "expected ':' after the map key");
            ExprPtr value = expression();
            entries.push_back(MapEntry{std::move(key), std::move(value)});
            if (!match(TokenType::Comma)) {
                break;
            }
        }
        const Token& close = consume(TokenType::RightBrace, "expected '}' to close the map",
                                     "the map was opened on line " + std::to_string(open.line));
        return makeExpr(MapLit{std::move(entries)}, join(open, close.span));
    }

    std::vector<Token> tokens_;
    std::vector<Diagnostic> diagnostics_;
    std::size_t current_ = 0;
    int functionDepth_ = 0;
    int loopDepth_ = 0;
};

}  // namespace

ParseResult parse(std::string_view source) {
    LexResult lexed = lex(source);
    return Parser(std::move(lexed.tokens), std::move(lexed.diagnostics)).run();
}

}  // namespace ms
