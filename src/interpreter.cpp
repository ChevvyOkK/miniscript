#include "interpreter.hpp"

#include <cmath>
#include <ostream>
#include <utility>
#include <variant>

#include "diagnostic.hpp"
#include "environment.hpp"
#include "stdlib.hpp"

namespace ms {
namespace {

// Every MiniScript call nests several C++ frames, so recursion depth is capped
// well below what the native stack could hold in Debug/sanitizer builds.
constexpr std::size_t kMaxCallDepth = 500;

const char* opSymbol(BinaryOp op) {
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

bool compareResult(BinaryOp op, int order) {
    bool result = false;
    switch (op) {
        case BinaryOp::Lt: result = order < 0; break;
        case BinaryOp::Le: result = order <= 0; break;
        case BinaryOp::Gt: result = order > 0; break;
        case BinaryOp::Ge: result = order >= 0; break;
        default: break;
    }
    return result;
}

bool isOrdering(BinaryOp op) {
    return op == BinaryOp::Lt || op == BinaryOp::Le || op == BinaryOp::Gt || op == BinaryOp::Ge;
}

}  // namespace

class Interpreter::Impl {
public:
    explicit Impl(std::ostream& out) : out_(out), globals_(std::make_shared<Environment>(nullptr, &registry_)) {}

    // Closures stored in the scope they captured form reference cycles; break them on shutdown.
    // (Cycles made by the program itself, such as a list containing itself, are not covered.)
    ~Impl() {
        globals_->vars.clear();
        registry_.breakCycles();
    }

    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;

    void defineGlobal(const std::string& name, Value value) { globals_->define(name, std::move(value)); }

    std::optional<Value> run(const Program& program) {
        callStack_.clear();
        std::optional<Value> last;
        for (std::size_t i = 0; i < program.size(); ++i) {
            const Stmt& s = *program[i];
            if (i + 1 == program.size()) {
                if (const auto* es = std::get_if<ExprStmt>(&s.node)) {
                    last = eval(*es->expr, globals_);
                    continue;
                }
            }
            exec(s, globals_);
        }
        return last;
    }

private:
    enum class Flow { Normal, Return, Break, Continue };

    struct CallGuard {
        std::vector<TraceFrame>& stack;
        explicit CallGuard(std::vector<TraceFrame>& s) : stack(s) {}
        ~CallGuard() { stack.pop_back(); }
        CallGuard(const CallGuard&) = delete;
        CallGuard& operator=(const CallGuard&) = delete;
    };

    // ---- errors -------------------------------------------------------------

    // Builds the error together with the current stack trace. Frame i shows the
    // call site of frame i+1; the innermost frame shows where the error happened.
    RuntimeError makeError(std::string message, const Span& span, std::string hint = {}) const {
        RuntimeError err;
        err.message = std::move(message);
        err.span = span;
        err.hint = std::move(hint);
        err.trace.push_back(TraceFrame{"<script>", callStack_.empty() ? span : callStack_[0].location});
        for (std::size_t i = 0; i < callStack_.size(); ++i) {
            const Span& where = (i + 1 < callStack_.size()) ? callStack_[i + 1].location : span;
            err.trace.push_back(TraceFrame{callStack_[i].function, where});
        }
        return err;
    }

    RuntimeError operandError(const char* op, const char* expected, const Value& l, const Value& r,
                              const Span& span) const {
        return makeError(std::string("operands of '") + op + "' must be " + expected + ", got " + typeName(l) +
                             " and " + typeName(r),
                         span);
    }

    // ---- statements ---------------------------------------------------------

    Flow exec(const Stmt& s, const EnvPtr& env) {
        return std::visit([&](const auto& n) -> Flow { return execNode(n, env); }, s.node);
    }

    Flow execBlock(const std::vector<StmtPtr>& body, const EnvPtr& env) {
        for (const StmtPtr& s : body) {
            const Flow flow = exec(*s, env);
            if (flow != Flow::Normal) {
                return flow;
            }
        }
        return Flow::Normal;
    }

    Flow execNode(const ExprStmt& n, const EnvPtr& env) {
        eval(*n.expr, env);
        return Flow::Normal;
    }

    Flow execNode(const PrintStmt& n, const EnvPtr& env) {
        out_ << display(eval(*n.expr, env)) << '\n';
        return Flow::Normal;
    }

    Flow execNode(const LetStmt& n, const EnvPtr& env) {
        Value value;
        if (n.init) {
            value = eval(*n.init, env);
        }
        env->define(n.name, std::move(value));
        return Flow::Normal;
    }

    Flow execNode(const BlockStmt& n, const EnvPtr& env) {
        return execBlock(n.body, std::make_shared<Environment>(env, &registry_));
    }

    Flow execNode(const IfStmt& n, const EnvPtr& env) {
        if (isTruthy(eval(*n.condition, env))) {
            return exec(*n.thenBranch, env);
        }
        if (n.elseBranch) {
            return exec(*n.elseBranch, env);
        }
        return Flow::Normal;
    }

    Flow execNode(const WhileStmt& n, const EnvPtr& env) {
        while (isTruthy(eval(*n.condition, env))) {
            const Flow flow = exec(*n.body, env);
            if (flow == Flow::Return) {
                return Flow::Return;
            }
            if (flow == Flow::Break) {
                break;
            }
        }
        return Flow::Normal;
    }

    // Each iteration gets a fresh scope holding the loop variable, so closures
    // created in the body capture that iteration's value.
    Flow iterate(const ForStmt& n, const EnvPtr& env, Value item) {
        auto loopEnv = std::make_shared<Environment>(env, &registry_);
        loopEnv->define(n.variable, std::move(item));
        return exec(*n.body, loopEnv);
    }

    Flow execNode(const ForStmt& n, const EnvPtr& env) {
        const Value iterable = eval(*n.iterable, env);
        if (const ListPtr* lp = std::get_if<ListPtr>(&iterable)) {
            const ListPtr list = *lp;
            for (std::size_t i = 0; i < list->items.size(); ++i) {  // size re-checked: the body may push
                const Flow flow = iterate(n, env, list->items[i]);
                if (flow == Flow::Return) {
                    return Flow::Return;
                }
                if (flow == Flow::Break) {
                    break;
                }
            }
            return Flow::Normal;
        }
        if (const std::string* sp = std::get_if<std::string>(&iterable)) {
            const std::string text = *sp;
            for (const char c : text) {
                const Flow flow = iterate(n, env, Value{std::string(1, c)});
                if (flow == Flow::Return) {
                    return Flow::Return;
                }
                if (flow == Flow::Break) {
                    break;
                }
            }
            return Flow::Normal;
        }
        if (const MapPtr* mp = std::get_if<MapPtr>(&iterable)) {
            std::vector<std::string> keys;
            for (const auto& entry : (*mp)->entries) {
                keys.push_back(entry.first);
            }
            for (const std::string& key : keys) {
                const Flow flow = iterate(n, env, Value{key});
                if (flow == Flow::Return) {
                    return Flow::Return;
                }
                if (flow == Flow::Break) {
                    break;
                }
            }
            return Flow::Normal;
        }
        throw makeError(std::string("cannot iterate over a value of type ") + typeName(iterable), n.iterable->span,
                        "for loops accept lists, strings and maps");
    }

    Flow execNode(const FnStmt& n, const EnvPtr& env) {
        env->define(n.decl->name, Value{std::make_shared<Closure>(Closure{n.decl, env})});
        return Flow::Normal;
    }

    Flow execNode(const BreakStmt&, const EnvPtr&) { return Flow::Break; }
    Flow execNode(const ContinueStmt&, const EnvPtr&) { return Flow::Continue; }

    Flow execNode(const ReturnStmt& n, const EnvPtr& env) {
        returnValue_ = n.value ? eval(*n.value, env) : Value{};
        return Flow::Return;
    }

    // ---- expressions --------------------------------------------------------

    Value eval(const Expr& e, const EnvPtr& env) {
        return std::visit([&](const auto& n) -> Value { return evalNode(n, e, env); }, e.node);
    }

    Value evalNode(const NumberLit& n, const Expr&, const EnvPtr&) { return Value{n.value}; }
    Value evalNode(const StringLit& n, const Expr&, const EnvPtr&) { return Value{n.value}; }
    Value evalNode(const BoolLit& n, const Expr&, const EnvPtr&) { return Value{n.value}; }
    Value evalNode(const NilLit&, const Expr&, const EnvPtr&) { return Value{}; }

    Value evalNode(const Variable& n, const Expr& e, const EnvPtr& env) {
        const Value* slot = env->find(n.name);
        if (slot == nullptr) {
            throw makeError("undefined variable '" + n.name + "'", e.span,
                            "declare it first with: let " + n.name + " = ...;");
        }
        return *slot;
    }

    Value evalNode(const Assign& n, const Expr&, const EnvPtr& env) {
        if (const auto* var = std::get_if<Variable>(&n.target->node)) {
            Value value = eval(*n.value, env);
            Value* slot = env->find(var->name);
            if (slot == nullptr) {
                throw makeError("assignment to undefined variable '" + var->name + "'", n.target->span,
                                "declare it first with: let " + var->name + " = ...;");
            }
            *slot = value;
            return value;
        }
        const auto& target = std::get<Index>(n.target->node);  // the parser only builds these two kinds
        const Value object = eval(*target.object, env);
        const Value key = eval(*target.index, env);
        Value value = eval(*n.value, env);
        setIndex(object, key, value, n.target->span);
        return value;
    }

    Value evalNode(const Unary& n, const Expr& e, const EnvPtr& env) {
        const Value operand = eval(*n.operand, env);
        if (n.op == UnaryOp::Not) {
            return Value{!isTruthy(operand)};
        }
        const double* d = std::get_if<double>(&operand);
        if (d == nullptr) {
            throw makeError(std::string("operand of unary '-' must be a number, got ") + typeName(operand), e.span);
        }
        return Value{-*d};
    }

    Value evalNode(const Logical& n, const Expr&, const EnvPtr& env) {
        Value left = eval(*n.left, env);
        const bool truthy = isTruthy(left);
        if ((n.op == LogicalOp::Or) == truthy) {
            return left;  // `or` stops at a truthy left, `and` at a falsy one
        }
        return eval(*n.right, env);
    }

    Value evalNode(const Binary& n, const Expr& e, const EnvPtr& env) {
        const Value left = eval(*n.left, env);
        const Value right = eval(*n.right, env);
        return binaryOp(n.op, left, right, e.span);
    }

    Value binaryOp(BinaryOp op, const Value& l, const Value& r, const Span& span) {
        if (op == BinaryOp::Eq) {
            return Value{valuesEqual(l, r)};
        }
        if (op == BinaryOp::Ne) {
            return Value{!valuesEqual(l, r)};
        }
        const double* a = std::get_if<double>(&l);
        const double* b = std::get_if<double>(&r);
        if (op == BinaryOp::Add) {
            if (a != nullptr && b != nullptr) {
                return Value{*a + *b};
            }
            const std::string* sa = std::get_if<std::string>(&l);
            const std::string* sb = std::get_if<std::string>(&r);
            if (sa != nullptr && sb != nullptr) {
                return Value{*sa + *sb};
            }
            const ListPtr* la = std::get_if<ListPtr>(&l);
            const ListPtr* lb = std::get_if<ListPtr>(&r);
            if (la != nullptr && lb != nullptr) {
                auto joined = std::make_shared<ListObj>();
                joined->items = (*la)->items;
                joined->items.insert(joined->items.end(), (*lb)->items.begin(), (*lb)->items.end());
                return Value{joined};
            }
            throw operandError("+", "two numbers, two strings or two lists", l, r, span);
        }
        if (isOrdering(op)) {
            if (a != nullptr && b != nullptr) {
                const int order = *a < *b ? -1 : (*a > *b ? 1 : 0);
                return Value{compareResult(op, order)};
            }
            const std::string* sa = std::get_if<std::string>(&l);
            const std::string* sb = std::get_if<std::string>(&r);
            if (sa != nullptr && sb != nullptr) {
                return Value{compareResult(op, sa->compare(*sb))};
            }
            throw operandError(opSymbol(op), "two numbers or two strings", l, r, span);
        }
        // Sub, Mul, Div, Mod
        if (a == nullptr || b == nullptr) {
            throw operandError(opSymbol(op), "numbers", l, r, span);
        }
        double result = 0.0;
        switch (op) {
            case BinaryOp::Sub: result = *a - *b; break;
            case BinaryOp::Mul: result = *a * *b; break;
            case BinaryOp::Div:
                if (*b == 0.0) {
                    throw makeError("division by zero", span);
                }
                result = *a / *b;
                break;
            case BinaryOp::Mod:
                if (*b == 0.0) {
                    throw makeError("modulo by zero", span);
                }
                result = std::fmod(*a, *b);
                break;
            default: break;
        }
        return Value{result};
    }

    Value evalNode(const Call& n, const Expr& e, const EnvPtr& env) {
        const Value callee = eval(*n.callee, env);
        std::vector<Value> args;
        args.reserve(n.args.size());
        for (const ExprPtr& a : n.args) {
            args.push_back(eval(*a, env));
        }
        return call(callee, args, e.span);
    }

    Value call(const Value& callee, std::vector<Value>& args, const Span& span) {
        if (const ClosurePtr* cp = std::get_if<ClosurePtr>(&callee)) {
            const Closure& closure = **cp;
            const FunctionDecl& fn = *closure.decl;
            const std::string name = fn.name.empty() ? "<anonymous>" : fn.name;
            if (args.size() != fn.params.size()) {
                throw makeError("function '" + name + "' expects " + std::to_string(fn.params.size()) +
                                    " argument(s) but got " + std::to_string(args.size()),
                                span);
            }
            if (callStack_.size() >= kMaxCallDepth) {
                throw makeError("maximum call depth exceeded (" + std::to_string(kMaxCallDepth) + ")", span,
                                "check for infinite recursion");
            }
            callStack_.push_back(TraceFrame{name, span});
            const CallGuard guard(callStack_);
            auto scope = std::make_shared<Environment>(closure.env, &registry_);
            for (std::size_t i = 0; i < fn.params.size(); ++i) {
                scope->define(fn.params[i], std::move(args[i]));
            }
            returnValue_ = Value{};
            const Flow flow = execBlock(fn.body, scope);
            Value result = flow == Flow::Return ? std::move(returnValue_) : Value{};
            returnValue_ = Value{};
            return result;
        }
        if (const NativePtr* np = std::get_if<NativePtr>(&callee)) {
            const NativeFn& native = **np;
            if (args.size() != native.arity) {
                throw makeError(native.name + "() expects " + std::to_string(native.arity) +
                                    " argument(s) but got " + std::to_string(args.size()),
                                span);
            }
            try {
                return native.impl(args);
            } catch (const NativeError& ne) {
                throw makeError(native.name + "() " + ne.message, span);
            }
        }
        throw makeError(std::string("can only call functions, not ") + typeName(callee), span);
    }

    Value evalNode(const Index& n, const Expr& e, const EnvPtr& env) {
        const Value object = eval(*n.object, env);
        const Value key = eval(*n.index, env);
        return getIndex(object, key, e.span);
    }

    std::size_t checkedIndex(const Value& key, std::size_t size, const char* what, const Span& span) const {
        const double* d = std::get_if<double>(&key);
        if (d == nullptr) {
            throw makeError(std::string(what) + " index must be a number, got " + typeName(key), span);
        }
        if (*d != std::floor(*d)) {
            throw makeError(std::string(what) + " index must be an integer, got " + display(key), span);
        }
        if (*d < 0.0 || *d >= static_cast<double>(size)) {
            throw makeError(std::string(what) + " index out of range: " + display(key) + " (length " +
                                std::to_string(size) + ")",
                            span);
        }
        return static_cast<std::size_t>(*d);
    }

    const std::string& mapKey(const Value& key, const Span& span) const {
        const std::string* k = std::get_if<std::string>(&key);
        if (k == nullptr) {
            throw makeError(std::string("map keys must be strings, got ") + typeName(key), span);
        }
        return *k;
    }

    Value getIndex(const Value& object, const Value& key, const Span& span) const {
        if (const ListPtr* l = std::get_if<ListPtr>(&object)) {
            return (*l)->items[checkedIndex(key, (*l)->items.size(), "list", span)];
        }
        if (const MapPtr* m = std::get_if<MapPtr>(&object)) {
            const auto it = (*m)->entries.find(mapKey(key, span));
            return it == (*m)->entries.end() ? Value{} : it->second;
        }
        if (const std::string* s = std::get_if<std::string>(&object)) {
            return Value{std::string(1, (*s)[checkedIndex(key, s->size(), "string", span)])};
        }
        throw makeError(std::string("cannot index a value of type ") + typeName(object), span);
    }

    void setIndex(const Value& object, const Value& key, const Value& value, const Span& span) const {
        if (const ListPtr* l = std::get_if<ListPtr>(&object)) {
            (*l)->items[checkedIndex(key, (*l)->items.size(), "list", span)] = value;
            return;
        }
        if (const MapPtr* m = std::get_if<MapPtr>(&object)) {
            (*m)->entries[mapKey(key, span)] = value;
            return;
        }
        if (std::holds_alternative<std::string>(object)) {
            throw makeError("strings are immutable", span);
        }
        throw makeError(std::string("cannot assign into a value of type ") + typeName(object), span);
    }

    Value evalNode(const ListLit& n, const Expr&, const EnvPtr& env) {
        auto list = std::make_shared<ListObj>();
        list->items.reserve(n.elements.size());
        for (const ExprPtr& el : n.elements) {
            list->items.push_back(eval(*el, env));
        }
        return Value{list};
    }

    Value evalNode(const MapLit& n, const Expr&, const EnvPtr& env) {
        auto map = std::make_shared<MapObj>();
        for (const MapEntry& entry : n.entries) {
            map->entries[entry.key] = eval(*entry.value, env);
        }
        return Value{map};
    }

    Value evalNode(const FunctionExpr& n, const Expr&, const EnvPtr& env) {
        return Value{std::make_shared<Closure>(Closure{n.decl, env})};
    }

    std::ostream& out_;
    EnvRegistry registry_;  // declared before globals_: outlives every scope
    EnvPtr globals_;
    std::vector<TraceFrame> callStack_;
    Value returnValue_;
};

Interpreter::Interpreter(std::ostream& out) : impl_(std::make_unique<Impl>(out)) {
    installStdlib(*this);
}

Interpreter::~Interpreter() = default;

std::optional<Value> Interpreter::run(const Program& program) {
    return impl_->run(program);
}

void Interpreter::defineGlobal(const std::string& name, Value value) {
    impl_->defineGlobal(name, std::move(value));
}

std::string renderRuntimeError(const RuntimeError& error, std::string_view source, std::string_view filename) {
    std::string out =
        renderDiagnostic(Diagnostic{error.message, error.span, error.hint}, source, filename, "runtime error");
    out += "stack trace (most recent call last):\n";
    for (const TraceFrame& frame : error.trace) {
        out += "  at " + frame.function + " (" + std::string(filename) + ":" + std::to_string(frame.location.line) +
               ":" + std::to_string(frame.location.column) + ")\n";
    }
    return out;
}

}  // namespace ms
