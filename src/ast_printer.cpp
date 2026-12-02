#include "ast_printer.hpp"

#include <variant>

#include "format.hpp"

namespace ms {
namespace {

const char* binaryOpName(BinaryOp op) {
    const char* name = "?";
    switch (op) {
        case BinaryOp::Add: name = "+"; break;
        case BinaryOp::Sub: name = "-"; break;
        case BinaryOp::Mul: name = "*"; break;
        case BinaryOp::Div: name = "/"; break;
        case BinaryOp::Mod: name = "%"; break;
        case BinaryOp::Eq: name = "=="; break;
        case BinaryOp::Ne: name = "!="; break;
        case BinaryOp::Lt: name = "<"; break;
        case BinaryOp::Le: name = "<="; break;
        case BinaryOp::Gt: name = ">"; break;
        case BinaryOp::Ge: name = ">="; break;
    }
    return name;
}

class Printer {
public:
    std::string expr(const Expr& e) {
        return std::visit([this](const auto& n) { return (*this)(n); }, e.node);
    }

    std::string stmt(const Stmt& s) {
        return std::visit([this](const auto& n) { return (*this)(n); }, s.node);
    }

    // expressions
    std::string operator()(const NumberLit& n) { return formatNumber(n.value); }
    std::string operator()(const StringLit& n) { return quoteString(n.value); }
    std::string operator()(const BoolLit& n) { return n.value ? "true" : "false"; }
    std::string operator()(const NilLit&) { return "nil"; }
    std::string operator()(const Variable& n) { return n.name; }
    std::string operator()(const Assign& n) { return "(= " + expr(*n.target) + " " + expr(*n.value) + ")"; }
    std::string operator()(const Unary& n) {
        return std::string(n.op == UnaryOp::Negate ? "(neg " : "(! ") + expr(*n.operand) + ")";
    }
    std::string operator()(const Binary& n) {
        return std::string("(") + binaryOpName(n.op) + " " + expr(*n.left) + " " + expr(*n.right) + ")";
    }
    std::string operator()(const Logical& n) {
        return std::string(n.op == LogicalOp::And ? "(and " : "(or ") + expr(*n.left) + " " + expr(*n.right) + ")";
    }
    std::string operator()(const Call& n) {
        std::string out = "(call " + expr(*n.callee);
        for (const ExprPtr& a : n.args) {
            out += " " + expr(*a);
        }
        return out + ")";
    }
    std::string operator()(const Index& n) { return "(index " + expr(*n.object) + " " + expr(*n.index) + ")"; }
    std::string operator()(const ListLit& n) {
        std::string out = "(list";
        for (const ExprPtr& e : n.elements) {
            out += " " + expr(*e);
        }
        return out + ")";
    }
    std::string operator()(const MapLit& n) {
        std::string out = "(map";
        for (const MapEntry& e : n.entries) {
            out += " (" + e.key + " " + expr(*e.value) + ")";
        }
        return out + ")";
    }
    std::string operator()(const FunctionExpr& n) { return function(*n.decl); }

    // statements
    std::string operator()(const ExprStmt& n) { return expr(*n.expr); }
    std::string operator()(const PrintStmt& n) { return "(print " + expr(*n.expr) + ")"; }
    std::string operator()(const LetStmt& n) {
        return "(let " + n.name + (n.init ? " " + expr(*n.init) : std::string()) + ")";
    }
    std::string operator()(const BlockStmt& n) { return "(block" + stmts(n.body) + ")"; }
    std::string operator()(const IfStmt& n) {
        std::string out = "(if " + expr(*n.condition) + " " + stmt(*n.thenBranch);
        if (n.elseBranch) {
            out += " " + stmt(*n.elseBranch);
        }
        return out + ")";
    }
    std::string operator()(const WhileStmt& n) { return "(while " + expr(*n.condition) + " " + stmt(*n.body) + ")"; }
    std::string operator()(const ForStmt& n) {
        return "(for " + n.variable + " " + expr(*n.iterable) + " " + stmt(*n.body) + ")";
    }
    std::string operator()(const FnStmt& n) { return function(*n.decl); }
    std::string operator()(const BreakStmt&) { return "(break)"; }
    std::string operator()(const ContinueStmt&) { return "(continue)"; }
    std::string operator()(const ReturnStmt& n) {
        return "(return" + (n.value ? " " + expr(*n.value) : std::string()) + ")";
    }

private:
    std::string stmts(const std::vector<StmtPtr>& list) {
        std::string out;
        for (const StmtPtr& s : list) {
            out += " " + stmt(*s);
        }
        return out;
    }

    std::string function(const FunctionDecl& f) {
        std::string out = "(fn";
        if (!f.name.empty()) {
            out += " " + f.name;
        }
        out += " (";
        for (std::size_t i = 0; i < f.params.size(); ++i) {
            out += (i == 0 ? "" : " ") + f.params[i];
        }
        out += ")" + stmts(f.body) + ")";
        return out;
    }
};

}  // namespace

std::string dump(const Expr& expr) {
    return Printer().expr(expr);
}

std::string dump(const Stmt& stmt) {
    return Printer().stmt(stmt);
}

std::string dump(const Program& program) {
    std::string out;
    Printer printer;
    for (const StmtPtr& s : program) {
        if (!out.empty()) {
            out += '\n';
        }
        out += printer.stmt(*s);
    }
    return out;
}

}  // namespace ms
