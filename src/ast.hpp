#pragma once

#include <memory>
#include <string>
#include <variant>
#include <vector>

#include "token.hpp"

namespace ms {

struct Expr;
struct Stmt;
struct FunctionDecl;

using ExprPtr = std::unique_ptr<Expr>;
using StmtPtr = std::unique_ptr<Stmt>;
// Functions are shared: a runtime closure keeps its declaration alive even
// after the surrounding AST (e.g. one REPL line) has been dropped.
using FunctionPtr = std::shared_ptr<const FunctionDecl>;

// ---- expressions -----------------------------------------------------------

struct NumberLit {
    double value = 0.0;
};
struct StringLit {
    std::string value;
};
struct BoolLit {
    bool value = false;
};
struct NilLit {};
struct Variable {
    std::string name;
};
// target is a Variable or an Index
struct Assign {
    ExprPtr target;
    ExprPtr value;
};

enum class UnaryOp { Negate, Not };
struct Unary {
    UnaryOp op = UnaryOp::Negate;
    ExprPtr operand;
};

enum class BinaryOp { Add, Sub, Mul, Div, Mod, Eq, Ne, Lt, Le, Gt, Ge };
struct Binary {
    BinaryOp op = BinaryOp::Add;
    ExprPtr left;
    ExprPtr right;
};

enum class LogicalOp { And, Or };
struct Logical {
    LogicalOp op = LogicalOp::And;
    ExprPtr left;
    ExprPtr right;
};

struct Call {
    ExprPtr callee;
    std::vector<ExprPtr> args;
};
struct Index {
    ExprPtr object;
    ExprPtr index;
};
struct ListLit {
    std::vector<ExprPtr> elements;
};
struct MapEntry {
    std::string key;
    ExprPtr value;
};
struct MapLit {
    std::vector<MapEntry> entries;
};
struct FunctionExpr {
    FunctionPtr decl;
};

// The AST is a closed set of node types held in a std::variant (see
// docs/adr/0001-ast-representation.md). Adding a node type makes every
// std::visit that forgets it fail to compile.
struct Expr {
    using Node = std::variant<NumberLit, StringLit, BoolLit, NilLit, Variable, Assign, Unary, Binary,
                              Logical, Call, Index, ListLit, MapLit, FunctionExpr>;
    Node node;
    Span span;  // source range of the whole expression
};

// ---- statements ------------------------------------------------------------

struct ExprStmt {
    ExprPtr expr;
};
struct PrintStmt {
    ExprPtr expr;
};
struct LetStmt {
    std::string name;
    ExprPtr init;  // may be null: `let x;`
};
struct BlockStmt {
    std::vector<StmtPtr> body;
};
struct IfStmt {
    ExprPtr condition;
    StmtPtr thenBranch;
    StmtPtr elseBranch;  // may be null
};
struct WhileStmt {
    ExprPtr condition;
    StmtPtr body;
};
struct ForStmt {
    std::string variable;
    ExprPtr iterable;
    StmtPtr body;
};
struct FnStmt {
    FunctionPtr decl;
};
struct ReturnStmt {
    ExprPtr value;  // may be null
};
struct BreakStmt {};
struct ContinueStmt {};

struct Stmt {
    using Node = std::variant<ExprStmt, PrintStmt, LetStmt, BlockStmt, IfStmt, WhileStmt, ForStmt, FnStmt,
                              ReturnStmt, BreakStmt, ContinueStmt>;
    Node node;
    Span span;
};

struct FunctionDecl {
    std::string name;  // empty for anonymous functions
    std::vector<std::string> params;
    std::vector<StmtPtr> body;
    Span span;
};

using Program = std::vector<StmtPtr>;

template <class T>
ExprPtr makeExpr(T node, Span span) {
    auto e = std::make_unique<Expr>();
    e->node = std::move(node);
    e->span = span;
    return e;
}

template <class T>
StmtPtr makeStmt(T node, Span span) {
    auto s = std::make_unique<Stmt>();
    s->node = std::move(node);
    s->span = span;
    return s;
}

}  // namespace ms
