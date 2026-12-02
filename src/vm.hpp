#pragma once

#include <iosfwd>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "ast.hpp"
#include "bytecode.hpp"
#include "interpreter.hpp"  // RuntimeError
#include "vm_value.hpp"

namespace ms {

// Stack-based bytecode virtual machine. One instance keeps its globals (and heap)
// between run() calls, which is what the REPL needs.
class Vm {
public:
    explicit Vm(std::ostream& out, bool gcStress = false);
    ~Vm();
    Vm(const Vm&) = delete;
    Vm& operator=(const Vm&) = delete;

    // Compiles and executes the program. If it ends with an expression statement
    // whose value is not nil, returns repr() of that value. Throws RuntimeError.
    std::optional<std::string> run(const Program& program);

    Heap& heap() { return heap_; }

private:
    struct Frame {
        ObjClosure* closure;
        const std::uint8_t* ip;
        VValue* slots;  // stack position of the callee; locals are slots[1..]
    };

    VValue execute(ObjFunction* script);
    VValue loop();
    void collectGarbage();

    void push(VValue v) { *sp_++ = v; }
    VValue pop() { return *--sp_; }
    const VValue& peek(std::size_t distance) const { return sp_[-1 - static_cast<std::ptrdiff_t>(distance)]; }

    RuntimeError makeError(std::string message, std::string hint = {}) const;
    [[noreturn]] void fail(std::string message, std::string hint = {}) const;
    [[noreturn]] void operandError(const char* op, const char* expected, const VValue& a, const VValue& b) const;

    void callValue(const VValue& callee, std::size_t argc);
    void binary(OpCode op);
    VValue getIndex(const VValue& object, const VValue& key);
    void setIndex(const VValue& object, const VValue& key, const VValue& value);
    std::size_t checkedIndex(const VValue& key, std::size_t size, const char* what) const;
    const std::string& mapKey(const VValue& key) const;
    ObjUpvalue* captureUpvalue(VValue* slot);
    void closeUpvalues(const VValue* last);
    void defineNative(const char* name, std::size_t arity, VmNativeImpl impl);

    std::ostream& out_;
    Heap heap_;
    std::unordered_map<std::string, VValue> globals_;
    std::unique_ptr<VValue[]> stack_;
    VValue* sp_ = nullptr;
    std::vector<Frame> frames_;
    ObjUpvalue* openUpvalues_ = nullptr;  // sorted by stack address, highest first
};

}  // namespace ms
