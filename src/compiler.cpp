#include "compiler.hpp"

#include <cstdio>
#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <variant>

#include "bytecode.hpp"
#include "format.hpp"

namespace ms {
namespace {

constexpr std::size_t kMaxLocals = 256;
constexpr std::size_t kMaxUpvalues = 256;
constexpr std::size_t kMaxConstants = 65536;
constexpr std::size_t kMaxJump = 65535;

struct Local {
    std::string name;
    int depth = 0;
    bool captured = false;
};

struct UpvalueDesc {
    std::uint8_t index = 0;
    bool isLocal = false;
};

struct LoopContext {
    int scopeDepth = 0;              // locals deeper than this are popped by break/continue
    std::size_t continueTarget = 0;  // bytecode offset to jump back to
    std::vector<std::size_t> breakJumps;
};

struct FunctionState {
    ObjFunction* function = nullptr;
    FunctionState* enclosing = nullptr;
    std::vector<Local> locals;
    std::vector<UpvalueDesc> upvalues;
    std::vector<LoopContext> loops;
    std::map<std::string, std::size_t> stringConstants;
    int scopeDepth = 0;
};

class Compiler {
public:
    explicit Compiler(Heap& heap) : heap_(heap) {}

    ObjFunction* compileScript(const Program& program) {
        FunctionState state;
        begin(state, "<script>", 0);
        for (std::size_t i = 0; i < program.size(); ++i) {
            const Stmt& s = *program[i];
            if (i + 1 == program.size()) {
                if (const auto* es = std::get_if<ExprStmt>(&s.node)) {
                    expr(*es->expr);  // the last expression statement is the script result
                    emit(OpCode::Return, s.span);
                    return finish();
                }
            }
            stmt(s);
        }
        emit(OpCode::Nil, Span{});
        emit(OpCode::Return, Span{});
        return finish();
    }

private:
    // ---- function state -----------------------------------------------------

    FunctionState& cur() { return *current_; }
    Chunk& chunk() { return current_->function->chunk; }

    void begin(FunctionState& state, std::string name, std::size_t arity) {
        state.function = heap_.newFunction(std::move(name), arity);
        state.enclosing = current_;
        state.locals.push_back(Local{"", 0, false});  // slot 0 holds the callee
        current_ = &state;
    }

    ObjFunction* finish() {
        ObjFunction* fn = current_->function;
        fn->upvalueCount = current_->upvalues.size();
        current_ = current_->enclosing;
        return fn;
    }

    [[noreturn]] void limit(const std::string& message, const Span& span) {
        RuntimeError err;
        err.message = "compile error: " + message;
        err.span = span;
        err.trace.push_back(TraceFrame{"<compiler>", span});
        throw err;
    }

    // ---- emitting -----------------------------------------------------------

    void emitByte(std::uint8_t byte, const Span& span) {
        chunk().code.push_back(byte);
        chunk().spans.push_back(span);
    }

    void emit(OpCode op, const Span& span) { emitByte(static_cast<std::uint8_t>(op), span); }

    void emit16(std::size_t value, const Span& span) {
        emitByte(static_cast<std::uint8_t>((value >> 8U) & 0xFFU), span);
        emitByte(static_cast<std::uint8_t>(value & 0xFFU), span);
    }

    void emitOp16(OpCode op, std::size_t operand, const Span& span) {
        if (operand > 0xFFFFU) {
            limit("too many elements in one expression", span);
        }
        emit(op, span);
        emit16(operand, span);
    }

    std::size_t addConstant(VValue value, const Span& span) {
        if (chunk().constants.size() >= kMaxConstants) {
            limit("too many constants in one function", span);
        }
        chunk().constants.push_back(value);
        return chunk().constants.size() - 1;
    }

    std::size_t stringConstant(const std::string& text, const Span& span) {
        auto& cache = cur().stringConstants;
        const auto it = cache.find(text);
        if (it != cache.end()) {
            return it->second;
        }
        const std::size_t index = addConstant(VValue::fromObj(heap_.newString(text)), span);
        cache[text] = index;
        return index;
    }

    // Emits a forward jump with a placeholder offset; returns the operand position to patch.
    std::size_t emitJump(OpCode op, const Span& span) {
        emit(op, span);
        emit16(0xFFFF, span);
        return chunk().code.size() - 2;
    }

    void patchJump(std::size_t operandPos, const Span& span) {
        const std::size_t distance = chunk().code.size() - operandPos - 2;
        if (distance > kMaxJump) {
            limit("jump is too far", span);
        }
        chunk().code[operandPos] = static_cast<std::uint8_t>((distance >> 8U) & 0xFFU);
        chunk().code[operandPos + 1] = static_cast<std::uint8_t>(distance & 0xFFU);
    }

    void emitLoop(std::size_t target, const Span& span) {
        emit(OpCode::Loop, span);
        const std::size_t distance = chunk().code.size() + 2 - target;
        if (distance > kMaxJump) {
            limit("loop body is too large", span);
        }
        emit16(distance, span);
    }

    // ---- scopes and variables -----------------------------------------------

    void beginScope() { ++cur().scopeDepth; }

    void endScope(const Span& span) {
        --cur().scopeDepth;
        while (!cur().locals.empty() && cur().locals.back().depth > cur().scopeDepth) {
            emit(cur().locals.back().captured ? OpCode::CloseUpvalue : OpCode::Pop, span);
            cur().locals.pop_back();
        }
    }

    // Pops (without forgetting) the locals declared deeper than `depth`; used by break/continue.
    void emitPopsDownTo(int depth, const Span& span) {
        for (std::size_t i = cur().locals.size(); i > 0; --i) {
            const Local& local = cur().locals[i - 1];
            if (local.depth <= depth) {
                break;
            }
            emit(local.captured ? OpCode::CloseUpvalue : OpCode::Pop, span);
        }
    }

    void addLocal(const std::string& name, const Span& span) {
        if (cur().locals.size() >= kMaxLocals) {
            limit("too many local variables in one function", span);
        }
        cur().locals.push_back(Local{name, cur().scopeDepth, false});
    }

    static int resolveLocal(FunctionState& state, const std::string& name) {
        for (std::size_t i = state.locals.size(); i > 0; --i) {
            if (state.locals[i - 1].name == name) {
                return static_cast<int>(i - 1);
            }
        }
        return -1;
    }

    int addUpvalue(FunctionState& state, std::uint8_t index, bool isLocal, const Span& span) {
        for (std::size_t i = 0; i < state.upvalues.size(); ++i) {
            if (state.upvalues[i].index == index && state.upvalues[i].isLocal == isLocal) {
                return static_cast<int>(i);
            }
        }
        if (state.upvalues.size() >= kMaxUpvalues) {
            limit("too many closure variables in one function", span);
        }
        state.upvalues.push_back(UpvalueDesc{index, isLocal});
        return static_cast<int>(state.upvalues.size() - 1);
    }

    int resolveUpvalue(FunctionState& state, const std::string& name, const Span& span) {
        if (state.enclosing == nullptr) {
            return -1;
        }
        const int local = resolveLocal(*state.enclosing, name);
        if (local >= 0) {
            state.enclosing->locals[static_cast<std::size_t>(local)].captured = true;
            return addUpvalue(state, static_cast<std::uint8_t>(local), true, span);
        }
        const int up = resolveUpvalue(*state.enclosing, name, span);
        if (up >= 0) {
            return addUpvalue(state, static_cast<std::uint8_t>(up), false, span);
        }
        return -1;
    }

    void emitGetVariable(const std::string& name, const Span& span) {
        const int local = resolveLocal(cur(), name);
        if (local >= 0) {
            emit(OpCode::GetLocal, span);
            emitByte(static_cast<std::uint8_t>(local), span);
            return;
        }
        const int up = resolveUpvalue(cur(), name, span);
        if (up >= 0) {
            emit(OpCode::GetUpvalue, span);
            emitByte(static_cast<std::uint8_t>(up), span);
            return;
        }
        emitOp16(OpCode::GetGlobal, stringConstant(name, span), span);
    }

    void emitSetVariable(const std::string& name, const Span& span) {
        const int local = resolveLocal(cur(), name);
        if (local >= 0) {
            emit(OpCode::SetLocal, span);
            emitByte(static_cast<std::uint8_t>(local), span);
            return;
        }
        const int up = resolveUpvalue(cur(), name, span);
        if (up >= 0) {
            emit(OpCode::SetUpvalue, span);
            emitByte(static_cast<std::uint8_t>(up), span);
            return;
        }
        emitOp16(OpCode::SetGlobal, stringConstant(name, span), span);
    }

    // The value is on the stack: at global scope store it, otherwise it becomes the next local slot.
    void defineVariable(const std::string& name, const Span& span) {
        if (cur().scopeDepth == 0) {
            emitOp16(OpCode::DefineGlobal, stringConstant(name, span), span);
        } else {
            addLocal(name, span);
        }
    }

    // ---- statements ---------------------------------------------------------

    void stmt(const Stmt& s) {
        std::visit([&](const auto& n) { stmtNode(n, s); }, s.node);
    }

    void stmtNode(const ExprStmt& n, const Stmt& s) {
        expr(*n.expr);
        emit(OpCode::Pop, s.span);
    }

    void stmtNode(const PrintStmt& n, const Stmt& s) {
        expr(*n.expr);
        emit(OpCode::Print, s.span);
    }

    void stmtNode(const LetStmt& n, const Stmt& s) {
        if (n.init) {
            expr(*n.init);
        } else {
            emit(OpCode::Nil, s.span);
        }
        defineVariable(n.name, s.span);
    }

    void stmtNode(const BlockStmt& n, const Stmt& s) {
        beginScope();
        for (const StmtPtr& inner : n.body) {
            stmt(*inner);
        }
        endScope(s.span);
    }

    void stmtNode(const IfStmt& n, const Stmt& s) {
        expr(*n.condition);
        const std::size_t elseJump = emitJump(OpCode::JumpIfFalse, s.span);
        emit(OpCode::Pop, s.span);
        stmt(*n.thenBranch);
        const std::size_t endJump = emitJump(OpCode::Jump, s.span);
        patchJump(elseJump, s.span);
        emit(OpCode::Pop, s.span);
        if (n.elseBranch) {
            stmt(*n.elseBranch);
        }
        patchJump(endJump, s.span);
    }

    void stmtNode(const WhileStmt& n, const Stmt& s) {
        const std::size_t loopStart = chunk().code.size();
        expr(*n.condition);
        const std::size_t exitJump = emitJump(OpCode::JumpIfFalse, s.span);
        emit(OpCode::Pop, s.span);
        cur().loops.push_back(LoopContext{cur().scopeDepth, loopStart, {}});
        stmt(*n.body);
        emitLoop(loopStart, s.span);
        patchJump(exitJump, s.span);
        emit(OpCode::Pop, s.span);  // the condition value on the exit path
        for (const std::size_t j : cur().loops.back().breakJumps) {
            patchJump(j, s.span);
        }
        cur().loops.pop_back();
    }

    // Layout: [iterable][index] hidden locals; each iteration the loop variable is a fresh
    // local in its own scope, so closures created in the body capture that iteration's value.
    void stmtNode(const ForStmt& n, const Stmt& s) {
        beginScope();
        expr(*n.iterable);
        emit(OpCode::IterPrep, n.iterable->span);
        addLocal("$iterable", s.span);
        const std::size_t slot = cur().locals.size() - 1;
        emitOp16(OpCode::Constant, addConstant(VValue::fromNumber(0.0), s.span), s.span);
        addLocal("$index", s.span);

        const std::size_t loopStart = chunk().code.size();
        emit(OpCode::ForNext, s.span);
        emitByte(static_cast<std::uint8_t>(slot), s.span);
        emit16(0xFFFF, s.span);
        const std::size_t exitJump = chunk().code.size() - 2;

        cur().loops.push_back(LoopContext{cur().scopeDepth, loopStart, {}});
        beginScope();
        addLocal(n.variable, s.span);  // ForNext pushed the element: it is the new local
        stmt(*n.body);
        endScope(s.span);
        emitLoop(loopStart, s.span);

        patchJump(exitJump, s.span);
        for (const std::size_t j : cur().loops.back().breakJumps) {
            patchJump(j, s.span);
        }
        cur().loops.pop_back();
        endScope(s.span);  // pops the hidden locals
    }

    void stmtNode(const FnStmt& n, const Stmt& s) {
        if (cur().scopeDepth > 0) {
            addLocal(n.decl->name, s.span);  // visible inside its own body, so recursion works
        }
        function(*n.decl);
        if (cur().scopeDepth == 0) {
            emitOp16(OpCode::DefineGlobal, stringConstant(n.decl->name, s.span), s.span);
        }
    }

    void stmtNode(const ReturnStmt& n, const Stmt& s) {
        if (n.value) {
            expr(*n.value);
        } else {
            emit(OpCode::Nil, s.span);
        }
        emit(OpCode::Return, s.span);
    }

    void stmtNode(const BreakStmt&, const Stmt& s) {
        LoopContext& loop = cur().loops.back();  // the parser guarantees we are inside a loop
        emitPopsDownTo(loop.scopeDepth, s.span);
        loop.breakJumps.push_back(emitJump(OpCode::Jump, s.span));
    }

    void stmtNode(const ContinueStmt&, const Stmt& s) {
        const LoopContext& loop = cur().loops.back();
        emitPopsDownTo(loop.scopeDepth, s.span);
        emitLoop(loop.continueTarget, s.span);
    }

    // Compiles a function body and emits the instruction that creates its closure.
    void function(const FunctionDecl& decl) {
        FunctionState state;
        begin(state, decl.name, decl.params.size());
        beginScope();
        for (const std::string& param : decl.params) {
            addLocal(param, decl.span);
        }
        for (const StmtPtr& s : decl.body) {
            stmt(*s);
        }
        emit(OpCode::Nil, decl.span);
        emit(OpCode::Return, decl.span);
        const std::vector<UpvalueDesc> upvalues = state.upvalues;
        ObjFunction* fn = finish();

        emitOp16(OpCode::Closure, addConstant(VValue::fromObj(fn), decl.span), decl.span);
        for (const UpvalueDesc& uv : upvalues) {
            emitByte(static_cast<std::uint8_t>(uv.isLocal ? 1 : 0), decl.span);
            emitByte(uv.index, decl.span);
        }
    }

    // ---- expressions --------------------------------------------------------

    void expr(const Expr& e) {
        std::visit([&](const auto& n) { exprNode(n, e); }, e.node);
    }

    void exprNode(const NumberLit& n, const Expr& e) {
        emitOp16(OpCode::Constant, addConstant(VValue::fromNumber(n.value), e.span), e.span);
    }

    void exprNode(const StringLit& n, const Expr& e) {
        emitOp16(OpCode::Constant, stringConstant(n.value, e.span), e.span);
    }

    void exprNode(const BoolLit& n, const Expr& e) { emit(n.value ? OpCode::True : OpCode::False, e.span); }
    void exprNode(const NilLit&, const Expr& e) { emit(OpCode::Nil, e.span); }
    void exprNode(const Variable& n, const Expr& e) { emitGetVariable(n.name, e.span); }

    void exprNode(const Assign& n, const Expr&) {
        if (const auto* var = std::get_if<Variable>(&n.target->node)) {
            expr(*n.value);
            emitSetVariable(var->name, n.target->span);
            return;
        }
        const auto& target = std::get<Index>(n.target->node);
        expr(*target.object);
        expr(*target.index);
        expr(*n.value);
        emit(OpCode::SetIndex, n.target->span);
    }

    void exprNode(const Unary& n, const Expr& e) {
        expr(*n.operand);
        emit(n.op == UnaryOp::Negate ? OpCode::Neg : OpCode::Not, e.span);
    }

    void exprNode(const Binary& n, const Expr& e) {
        expr(*n.left);
        expr(*n.right);
        OpCode op = OpCode::Add;
        switch (n.op) {
            case BinaryOp::Add: op = OpCode::Add; break;
            case BinaryOp::Sub: op = OpCode::Sub; break;
            case BinaryOp::Mul: op = OpCode::Mul; break;
            case BinaryOp::Div: op = OpCode::Div; break;
            case BinaryOp::Mod: op = OpCode::Mod; break;
            case BinaryOp::Eq: op = OpCode::Eq; break;
            case BinaryOp::Ne: op = OpCode::Ne; break;
            case BinaryOp::Lt: op = OpCode::Lt; break;
            case BinaryOp::Le: op = OpCode::Le; break;
            case BinaryOp::Gt: op = OpCode::Gt; break;
            case BinaryOp::Ge: op = OpCode::Ge; break;
        }
        emit(op, e.span);
    }

    // `a and b`: if a is falsy the result is a, otherwise b. `or` is the mirror image.
    void exprNode(const Logical& n, const Expr& e) {
        expr(*n.left);
        const std::size_t end = emitJump(n.op == LogicalOp::And ? OpCode::JumpIfFalse : OpCode::JumpIfTrue, e.span);
        emit(OpCode::Pop, e.span);
        expr(*n.right);
        patchJump(end, e.span);
    }

    void exprNode(const Call& n, const Expr& e) {
        expr(*n.callee);
        for (const ExprPtr& a : n.args) {
            expr(*a);
        }
        if (n.args.size() > 255) {
            limit("too many call arguments", e.span);
        }
        emit(OpCode::Call, e.span);
        emitByte(static_cast<std::uint8_t>(n.args.size()), e.span);
    }

    void exprNode(const Index& n, const Expr& e) {
        expr(*n.object);
        expr(*n.index);
        emit(OpCode::GetIndex, e.span);
    }

    void exprNode(const ListLit& n, const Expr& e) {
        for (const ExprPtr& el : n.elements) {
            expr(*el);
        }
        emitOp16(OpCode::BuildList, n.elements.size(), e.span);
    }

    void exprNode(const MapLit& n, const Expr& e) {
        for (const MapEntry& entry : n.entries) {
            emitOp16(OpCode::Constant, stringConstant(entry.key, e.span), e.span);
            expr(*entry.value);
        }
        emitOp16(OpCode::BuildMap, n.entries.size(), e.span);
    }

    void exprNode(const FunctionExpr& n, const Expr&) { function(*n.decl); }

    Heap& heap_;
    FunctionState* current_ = nullptr;
};

void disassembleInto(const ObjFunction& fn, std::ostringstream& out) {
    out << "== " << (fn.name.empty() ? "<anonymous>" : fn.name) << " (arity " << fn.arity << ", upvalues "
        << fn.upvalueCount << ") ==\n";
    const Chunk& chunk = fn.chunk;
    auto u16 = [&](std::size_t at) { return (static_cast<std::size_t>(chunk.code[at]) << 8U) | chunk.code[at + 1]; };
    std::size_t i = 0;
    while (i < chunk.code.size()) {
        const auto op = static_cast<OpCode>(chunk.code[i]);
        char head[48];
        std::snprintf(head, sizeof head, "%04zu  %3u  ", i, static_cast<unsigned>(chunk.spans[i].line));
        out << head << opName(op);
        std::size_t len = 1;
        switch (op) {
            case OpCode::Constant:
            case OpCode::GetGlobal:
            case OpCode::DefineGlobal:
            case OpCode::SetGlobal: {
                const std::size_t k = u16(i + 1);
                out << ' ' << k << " (" << repr(chunk.constants[k]) << ')';
                len = 3;
                break;
            }
            case OpCode::GetLocal:
            case OpCode::SetLocal:
            case OpCode::GetUpvalue:
            case OpCode::SetUpvalue:
            case OpCode::Call:
                out << ' ' << static_cast<unsigned>(chunk.code[i + 1]);
                len = 2;
                break;
            case OpCode::Jump:
            case OpCode::JumpIfFalse:
            case OpCode::JumpIfTrue:
                out << " -> " << (i + 3 + u16(i + 1));
                len = 3;
                break;
            case OpCode::Loop:
                out << " -> " << (i + 3 - u16(i + 1));
                len = 3;
                break;
            case OpCode::ForNext:
                out << " slot " << static_cast<unsigned>(chunk.code[i + 1]) << " exit -> " << (i + 4 + u16(i + 2));
                len = 4;
                break;
            case OpCode::BuildList:
            case OpCode::BuildMap:
                out << ' ' << u16(i + 1);
                len = 3;
                break;
            case OpCode::Closure: {
                const std::size_t k = u16(i + 1);
                const auto* target = static_cast<const ObjFunction*>(chunk.constants[k].as.obj);
                out << ' ' << k << " (" << repr(chunk.constants[k]) << ')';
                len = 3;
                for (std::size_t u = 0; u < target->upvalueCount; ++u) {
                    out << (chunk.code[i + len] != 0 ? " local " : " upvalue ")
                        << static_cast<unsigned>(chunk.code[i + len + 1]);
                    len += 2;
                }
                break;
            }
            default:
                break;
        }
        out << '\n';
        i += len;
    }
    for (const VValue& c : chunk.constants) {
        if (c.isObjType(ObjType::Function)) {
            out << '\n';
            disassembleInto(*static_cast<const ObjFunction*>(c.as.obj), out);
        }
    }
}

}  // namespace

ObjFunction* compileProgram(const Program& program, Heap& heap) {
    return Compiler(heap).compileScript(program);
}

std::string disassemble(const ObjFunction& function) {
    std::ostringstream out;
    disassembleInto(function, out);
    return out.str();
}

}  // namespace ms
