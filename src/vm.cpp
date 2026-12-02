#include "vm.hpp"

#include <cmath>
#include <cstdlib>
#include <ctime>
#include <ostream>

#include "bytecode.hpp"
#include "compiler.hpp"

namespace ms {
namespace {

// Same limit as the tree-walker so both backends accept the same programs.
constexpr std::size_t kMaxCallDepth = 500;
constexpr std::size_t kStackSlotsPerFrame = 512;  // headroom checked on every call
constexpr std::size_t kStackSize = (kMaxCallDepth + 2) * kStackSlotsPerFrame;
constexpr double kMaxRange = 10'000'000.0;

const char* opSymbol(OpCode op) {
    const char* name = "?";
    switch (op) {
        case OpCode::Add: name = "+"; break;
        case OpCode::Sub: name = "-"; break;
        case OpCode::Mul: name = "*"; break;
        case OpCode::Div: name = "/"; break;
        case OpCode::Mod: name = "%"; break;
        case OpCode::Lt: name = "<"; break;
        case OpCode::Le: name = "<="; break;
        case OpCode::Gt: name = ">"; break;
        case OpCode::Ge: name = ">="; break;
        default: break;
    }
    return name;
}

bool compareResult(OpCode op, int order) {
    bool result = false;
    switch (op) {
        case OpCode::Lt: result = order < 0; break;
        case OpCode::Le: result = order <= 0; break;
        case OpCode::Gt: result = order > 0; break;
        case OpCode::Ge: result = order >= 0; break;
        default: break;
    }
    return result;
}

bool isOrdering(OpCode op) {
    return op == OpCode::Lt || op == OpCode::Le || op == OpCode::Gt || op == OpCode::Ge;
}

const std::string& stringOf(const VValue& v) {
    return static_cast<const ObjString*>(v.as.obj)->text;
}

// ---- natives (same behaviour and messages as the tree-walker's stdlib) ------

VValue makeString(Heap& heap, std::string text) {
    return VValue::fromObj(heap.newString(std::move(text)));
}

VValue nativeLen(Heap&, VValue* args) {
    const VValue& v = args[0];
    if (v.isObjType(ObjType::String)) {
        return VValue::fromNumber(static_cast<double>(stringOf(v).size()));
    }
    if (v.isObjType(ObjType::List)) {
        return VValue::fromNumber(static_cast<double>(static_cast<const ObjList*>(v.as.obj)->items.size()));
    }
    if (v.isObjType(ObjType::Map)) {
        return VValue::fromNumber(static_cast<double>(static_cast<const ObjMap*>(v.as.obj)->entries.size()));
    }
    throw NativeError{std::string("expects a string, list or map, got ") + typeName(v)};
}

VValue nativePush(Heap&, VValue* args) {
    if (!args[0].isObjType(ObjType::List)) {
        throw NativeError{std::string("expects a list as its first argument, got ") + typeName(args[0])};
    }
    static_cast<ObjList*>(args[0].as.obj)->items.push_back(args[1]);
    return VValue();
}

VValue nativeKeys(Heap& heap, VValue* args) {
    if (!args[0].isObjType(ObjType::Map)) {
        throw NativeError{std::string("expects a map, got ") + typeName(args[0])};
    }
    ObjList* list = heap.newList();
    for (const auto& entry : static_cast<const ObjMap*>(args[0].as.obj)->entries) {
        list->items.push_back(makeString(heap, entry.first));
    }
    return VValue::fromObj(list);
}

VValue nativeStr(Heap& heap, VValue* args) {
    return makeString(heap, display(args[0]));
}

VValue nativeNum(Heap&, VValue* args) {
    const VValue& v = args[0];
    if (v.isNumber()) {
        return v;
    }
    if (!v.isObjType(ObjType::String)) {
        throw NativeError{std::string("expects a string or a number, got ") + typeName(v)};
    }
    const std::string& s = stringOf(v);
    if (s.empty()) {
        return VValue();
    }
    for (const char c : s) {
        const bool allowed = (c >= '0' && c <= '9') || c == '+' || c == '-' || c == '.' || c == 'e' || c == 'E';
        if (!allowed) {
            return VValue();
        }
    }
    char* end = nullptr;
    const double d = std::strtod(s.c_str(), &end);
    if (end != s.c_str() + s.size()) {
        return VValue();
    }
    return VValue::fromNumber(d);
}

VValue nativeClock(Heap&, VValue*) {
    return VValue::fromNumber(static_cast<double>(std::clock()) / static_cast<double>(CLOCKS_PER_SEC));
}

VValue nativeRange(Heap& heap, VValue* args) {
    const bool numbers = args[0].isNumber() && args[1].isNumber();
    if (!numbers || !std::isfinite(args[0].as.number) || !std::isfinite(args[1].as.number) ||
        args[0].as.number != std::floor(args[0].as.number) || args[1].as.number != std::floor(args[1].as.number)) {
        throw NativeError{"expects two integers"};
    }
    const double from = args[0].as.number;
    const double to = args[1].as.number;
    if (to - from > kMaxRange) {
        throw NativeError{"range is too large"};
    }
    ObjList* list = heap.newList();
    for (double i = from; i < to; i += 1.0) {
        list->items.push_back(VValue::fromNumber(i));
    }
    return VValue::fromObj(list);
}

}  // namespace

Vm::Vm(std::ostream& out, bool gcStress)
    : out_(out), stack_(std::make_unique<VValue[]>(kStackSize)), sp_(stack_.get()) {
    heap_.setStress(gcStress);
    frames_.reserve(kMaxCallDepth + 2);
    defineNative("len", 1, nativeLen);
    defineNative("push", 2, nativePush);
    defineNative("keys", 1, nativeKeys);
    defineNative("str", 1, nativeStr);
    defineNative("num", 1, nativeNum);
    defineNative("clock", 0, nativeClock);
    defineNative("range", 2, nativeRange);
}

Vm::~Vm() = default;

void Vm::defineNative(const char* name, std::size_t arity, VmNativeImpl impl) {
    globals_[name] = VValue::fromObj(heap_.newNative(name, arity, impl));
}

std::optional<std::string> Vm::run(const Program& program) {
    const bool endsWithExpression = !program.empty() && std::holds_alternative<ExprStmt>(program.back()->node);
    ObjFunction* script = compileProgram(program, heap_);
    const VValue result = execute(script);
    if (endsWithExpression && !result.isNil()) {
        return repr(result);
    }
    return std::nullopt;
}

VValue Vm::execute(ObjFunction* script) {
    sp_ = stack_.get();
    frames_.clear();
    openUpvalues_ = nullptr;
    ObjClosure* closure = heap_.newClosure(script);
    push(VValue::fromObj(closure));
    frames_.push_back(Frame{closure, script->chunk.code.data(), stack_.get()});
    try {
        return loop();
    } catch (...) {
        // Frames are gone; closures that escaped must not keep pointing into the dead stack.
        closeUpvalues(stack_.get());
        frames_.clear();
        throw;
    }
}

RuntimeError Vm::makeError(std::string message, std::string hint) const {
    RuntimeError err;
    err.message = std::move(message);
    err.hint = std::move(hint);
    for (const Frame& f : frames_) {
        const ObjFunction& fn = *f.closure->function;
        const std::size_t at = static_cast<std::size_t>(f.ip - fn.chunk.code.data()) - 1;
        err.trace.push_back(TraceFrame{fn.name.empty() ? "<anonymous>" : fn.name, fn.chunk.spans[at]});
    }
    err.span = err.trace.back().location;
    return err;
}

void Vm::fail(std::string message, std::string hint) const {
    throw makeError(std::move(message), std::move(hint));
}

void Vm::operandError(const char* op, const char* expected, const VValue& a, const VValue& b) const {
    fail(std::string("operands of '") + op + "' must be " + expected + ", got " + typeName(a) + " and " + typeName(b));
}

ObjUpvalue* Vm::captureUpvalue(VValue* slot) {
    ObjUpvalue* prev = nullptr;
    ObjUpvalue* up = openUpvalues_;
    while (up != nullptr && up->location > slot) {
        prev = up;
        up = up->nextOpen;
    }
    if (up != nullptr && up->location == slot) {
        return up;  // another closure already captured this variable: share it
    }
    ObjUpvalue* created = heap_.newUpvalue(slot);
    created->nextOpen = up;
    if (prev == nullptr) {
        openUpvalues_ = created;
    } else {
        prev->nextOpen = created;
    }
    return created;
}

void Vm::closeUpvalues(const VValue* last) {
    while (openUpvalues_ != nullptr && openUpvalues_->location >= last) {
        ObjUpvalue* up = openUpvalues_;
        up->closed = *up->location;
        up->location = &up->closed;
        openUpvalues_ = up->nextOpen;
    }
}

void Vm::callValue(const VValue& callee, std::size_t argc) {
    if (callee.isObjType(ObjType::Closure)) {
        ObjClosure* closure = static_cast<ObjClosure*>(callee.as.obj);
        const ObjFunction& fn = *closure->function;
        if (argc != fn.arity) {
            fail("function '" + (fn.name.empty() ? std::string("<anonymous>") : fn.name) + "' expects " +
                 std::to_string(fn.arity) + " argument(s) but got " + std::to_string(argc));
        }
        if (frames_.size() - 1 >= kMaxCallDepth) {
            fail("maximum call depth exceeded (" + std::to_string(kMaxCallDepth) + ")", "check for infinite recursion");
        }
        if (sp_ + kStackSlotsPerFrame > stack_.get() + kStackSize) {
            fail("stack overflow");
        }
        frames_.push_back(Frame{closure, fn.chunk.code.data(), sp_ - argc - 1});
        return;
    }
    if (callee.isObjType(ObjType::Native)) {
        const ObjNative* native = static_cast<const ObjNative*>(callee.as.obj);
        if (argc != native->arity) {
            fail(native->name + "() expects " + std::to_string(native->arity) + " argument(s) but got " +
                 std::to_string(argc));
        }
        VValue result;
        try {
            result = native->impl(heap_, sp_ - argc);
        } catch (const NativeError& ne) {
            fail(native->name + "() " + ne.message);
        }
        sp_ -= argc + 1;
        push(result);
        return;
    }
    fail(std::string("can only call functions, not ") + typeName(callee));
}

void Vm::binary(OpCode op) {
    const VValue b = peek(0);
    const VValue a = peek(1);
    VValue result;
    if (op == OpCode::Eq) {
        result = VValue::fromBool(valuesEqual(a, b));
    } else if (op == OpCode::Ne) {
        result = VValue::fromBool(!valuesEqual(a, b));
    } else if (op == OpCode::Add) {
        if (a.isNumber() && b.isNumber()) {
            result = VValue::fromNumber(a.as.number + b.as.number);
        } else if (a.isObjType(ObjType::String) && b.isObjType(ObjType::String)) {
            result = makeString(heap_, stringOf(a) + stringOf(b));
        } else if (a.isObjType(ObjType::List) && b.isObjType(ObjType::List)) {
            ObjList* joined = heap_.newList();
            const auto& la = static_cast<const ObjList*>(a.as.obj)->items;
            const auto& lb = static_cast<const ObjList*>(b.as.obj)->items;
            joined->items = la;
            joined->items.insert(joined->items.end(), lb.begin(), lb.end());
            result = VValue::fromObj(joined);
        } else {
            operandError("+", "two numbers, two strings or two lists", a, b);
        }
    } else if (isOrdering(op)) {
        if (a.isNumber() && b.isNumber()) {
            const int order = a.as.number < b.as.number ? -1 : (a.as.number > b.as.number ? 1 : 0);
            result = VValue::fromBool(compareResult(op, order));
        } else if (a.isObjType(ObjType::String) && b.isObjType(ObjType::String)) {
            result = VValue::fromBool(compareResult(op, stringOf(a).compare(stringOf(b))));
        } else {
            operandError(opSymbol(op), "two numbers or two strings", a, b);
        }
    } else {
        if (!a.isNumber() || !b.isNumber()) {
            operandError(opSymbol(op), "numbers", a, b);
        }
        double r = 0.0;
        switch (op) {
            case OpCode::Sub: r = a.as.number - b.as.number; break;
            case OpCode::Mul: r = a.as.number * b.as.number; break;
            case OpCode::Div:
                if (b.as.number == 0.0) {
                    fail("division by zero");
                }
                r = a.as.number / b.as.number;
                break;
            case OpCode::Mod:
                if (b.as.number == 0.0) {
                    fail("modulo by zero");
                }
                r = std::fmod(a.as.number, b.as.number);
                break;
            default: break;
        }
        result = VValue::fromNumber(r);
    }
    sp_ -= 2;
    push(result);
}

std::size_t Vm::checkedIndex(const VValue& key, std::size_t size, const char* what) const {
    if (!key.isNumber()) {
        fail(std::string(what) + " index must be a number, got " + typeName(key));
    }
    const double d = key.as.number;
    if (d != std::floor(d)) {
        fail(std::string(what) + " index must be an integer, got " + display(key));
    }
    if (d < 0.0 || d >= static_cast<double>(size)) {
        fail(std::string(what) + " index out of range: " + display(key) + " (length " + std::to_string(size) + ")");
    }
    return static_cast<std::size_t>(d);
}

const std::string& Vm::mapKey(const VValue& key) const {
    if (!key.isObjType(ObjType::String)) {
        fail(std::string("map keys must be strings, got ") + typeName(key));
    }
    return stringOf(key);
}

VValue Vm::getIndex(const VValue& object, const VValue& key) {
    if (object.isObjType(ObjType::List)) {
        const auto& items = static_cast<const ObjList*>(object.as.obj)->items;
        return items[checkedIndex(key, items.size(), "list")];
    }
    if (object.isObjType(ObjType::Map)) {
        const auto& entries = static_cast<const ObjMap*>(object.as.obj)->entries;
        const auto it = entries.find(mapKey(key));
        return it == entries.end() ? VValue() : it->second;
    }
    if (object.isObjType(ObjType::String)) {
        const std::string& s = stringOf(object);
        return makeString(heap_, std::string(1, s[checkedIndex(key, s.size(), "string")]));
    }
    fail(std::string("cannot index a value of type ") + typeName(object));
}

void Vm::setIndex(const VValue& object, const VValue& key, const VValue& value) {
    if (object.isObjType(ObjType::List)) {
        auto& items = static_cast<ObjList*>(object.as.obj)->items;
        items[checkedIndex(key, items.size(), "list")] = value;
        return;
    }
    if (object.isObjType(ObjType::Map)) {
        static_cast<ObjMap*>(object.as.obj)->entries[mapKey(key)] = value;
        return;
    }
    if (object.isObjType(ObjType::String)) {
        fail("strings are immutable");
    }
    fail(std::string("cannot assign into a value of type ") + typeName(object));
}

void Vm::collectGarbage() {
    heap_.collect([this](Heap& heap) {
        for (const VValue* slot = stack_.get(); slot < sp_; ++slot) {
            heap.mark(*slot);
        }
        for (const auto& global : globals_) {
            heap.mark(global.second);
        }
        for (const Frame& frame : frames_) {
            heap.mark(frame.closure);
        }
        for (ObjUpvalue* up = openUpvalues_; up != nullptr; up = up->nextOpen) {
            heap.mark(up);
        }
    });
}

VValue Vm::loop() {
    Frame* frame = &frames_.back();
    const std::uint8_t* ip = frame->ip;
    const auto readByte = [&]() -> std::uint8_t { return *ip++; };
    const auto readShort = [&]() -> std::size_t {
        ip += 2;
        return (static_cast<std::size_t>(ip[-2]) << 8U) | ip[-1];
    };
    const auto readConstant = [&]() -> VValue { return frame->closure->function->chunk.constants[readShort()]; };

    for (;;) {
        if (heap_.shouldCollect()) {
            collectGarbage();  // safe point: every live value is on the stack, in globals or in a frame
        }
        const auto op = static_cast<OpCode>(*ip++);
        frame->ip = ip;  // errors and calls read the current position from the frame
        switch (op) {
            case OpCode::Constant: push(readConstant()); break;
            case OpCode::Nil: push(VValue()); break;
            case OpCode::True: push(VValue::fromBool(true)); break;
            case OpCode::False: push(VValue::fromBool(false)); break;
            case OpCode::Pop: --sp_; break;
            case OpCode::GetLocal: push(frame->slots[readByte()]); break;
            case OpCode::SetLocal: frame->slots[readByte()] = peek(0); break;
            case OpCode::GetGlobal: {
                const VValue nameValue = readConstant();
                const std::string& name = stringOf(nameValue);
                const auto it = globals_.find(name);
                if (it == globals_.end()) {
                    fail("undefined variable '" + name + "'", "declare it first with: let " + name + " = ...;");
                }
                push(it->second);
                break;
            }
            case OpCode::DefineGlobal: {
                globals_[stringOf(readConstant())] = peek(0);
                --sp_;
                break;
            }
            case OpCode::SetGlobal: {
                const VValue nameValue = readConstant();
                const std::string& name = stringOf(nameValue);
                const auto it = globals_.find(name);
                if (it == globals_.end()) {
                    fail("assignment to undefined variable '" + name + "'", "declare it first with: let " + name + " = ...;");
                }
                it->second = peek(0);
                break;
            }
            case OpCode::GetUpvalue: push(*frame->closure->upvalues[readByte()]->location); break;
            case OpCode::SetUpvalue: *frame->closure->upvalues[readByte()]->location = peek(0); break;
            case OpCode::Add:
            case OpCode::Sub:
            case OpCode::Mul:
            case OpCode::Div:
            case OpCode::Mod:
            case OpCode::Eq:
            case OpCode::Ne:
            case OpCode::Lt:
            case OpCode::Le:
            case OpCode::Gt:
            case OpCode::Ge:
                binary(op);
                break;
            case OpCode::Neg: {
                if (!peek(0).isNumber()) {
                    fail(std::string("operand of unary '-' must be a number, got ") + typeName(peek(0)));
                }
                sp_[-1] = VValue::fromNumber(-peek(0).as.number);
                break;
            }
            case OpCode::Not: sp_[-1] = VValue::fromBool(!isTruthy(peek(0))); break;
            case OpCode::Print: {
                out_ << display(peek(0)) << '\n';
                --sp_;
                break;
            }
            case OpCode::Jump: {
                const std::size_t offset = readShort();
                ip += offset;
                break;
            }
            case OpCode::JumpIfFalse: {
                const std::size_t offset = readShort();
                if (!isTruthy(peek(0))) {
                    ip += offset;
                }
                break;
            }
            case OpCode::JumpIfTrue: {
                const std::size_t offset = readShort();
                if (isTruthy(peek(0))) {
                    ip += offset;
                }
                break;
            }
            case OpCode::Loop: {
                const std::size_t offset = readShort();
                ip -= offset;
                break;
            }
            case OpCode::IterPrep: {
                const VValue v = peek(0);
                if (v.isObjType(ObjType::Map)) {
                    ObjList* list = heap_.newList();
                    for (const auto& entry : static_cast<const ObjMap*>(v.as.obj)->entries) {
                        list->items.push_back(makeString(heap_, entry.first));
                    }
                    sp_[-1] = VValue::fromObj(list);
                } else if (!v.isObjType(ObjType::List) && !v.isObjType(ObjType::String)) {
                    fail(std::string("cannot iterate over a value of type ") + typeName(v),
                         "for loops accept lists, strings and maps");
                }
                break;
            }
            case OpCode::ForNext: {
                const std::size_t slot = readByte();
                const std::size_t offset = readShort();
                const VValue iterable = frame->slots[slot];
                const auto position = static_cast<std::size_t>(frame->slots[slot + 1].as.number);
                if (iterable.isObjType(ObjType::List)) {
                    const auto& items = static_cast<const ObjList*>(iterable.as.obj)->items;  // size re-read each step
                    if (position >= items.size()) {
                        ip += offset;
                        break;
                    }
                    push(items[position]);
                } else {
                    const std::string& text = stringOf(iterable);
                    if (position >= text.size()) {
                        ip += offset;
                        break;
                    }
                    push(makeString(heap_, std::string(1, text[position])));
                }
                frame->slots[slot + 1] = VValue::fromNumber(static_cast<double>(position + 1));
                break;
            }
            case OpCode::Call: {
                const std::size_t argc = readByte();
                frame->ip = ip;
                callValue(peek(argc), argc);
                frame = &frames_.back();
                ip = frame->ip;
                break;
            }
            case OpCode::Closure: {
                ObjFunction* fn = static_cast<ObjFunction*>(readConstant().as.obj);
                ObjClosure* closure = heap_.newClosure(fn);
                push(VValue::fromObj(closure));
                for (std::size_t i = 0; i < fn->upvalueCount; ++i) {
                    const std::uint8_t isLocal = readByte();
                    const std::uint8_t upIndex = readByte();
                    closure->upvalues[i] =
                        isLocal != 0 ? captureUpvalue(frame->slots + upIndex) : frame->closure->upvalues[upIndex];
                }
                break;
            }
            case OpCode::CloseUpvalue:
                closeUpvalues(sp_ - 1);
                --sp_;
                break;
            case OpCode::Return: {
                const VValue result = pop();
                closeUpvalues(frame->slots);
                VValue* base = frame->slots;
                frames_.pop_back();
                if (frames_.empty()) {
                    return result;
                }
                sp_ = base;
                push(result);
                frame = &frames_.back();
                ip = frame->ip;
                break;
            }
            case OpCode::BuildList: {
                const std::size_t count = readShort();
                ObjList* list = heap_.newList();
                list->items.assign(sp_ - count, sp_);
                sp_ -= count;
                push(VValue::fromObj(list));
                break;
            }
            case OpCode::BuildMap: {
                const std::size_t count = readShort();
                ObjMap* map = heap_.newMap();
                VValue* first = sp_ - 2 * count;
                for (std::size_t i = 0; i < count; ++i) {
                    map->entries[stringOf(first[2 * i])] = first[2 * i + 1];
                }
                sp_ -= 2 * count;
                push(VValue::fromObj(map));
                break;
            }
            case OpCode::GetIndex: {
                const VValue result = getIndex(peek(1), peek(0));
                sp_ -= 2;
                push(result);
                break;
            }
            case OpCode::SetIndex: {
                const VValue value = peek(0);
                setIndex(peek(2), peek(1), value);
                sp_ -= 3;
                push(value);
                break;
            }
        }
    }
}

}  // namespace ms
