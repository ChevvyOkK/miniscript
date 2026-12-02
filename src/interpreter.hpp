#pragma once

#include <iosfwd>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "ast.hpp"
#include "value.hpp"

namespace ms {

struct TraceFrame {
    std::string function;  // "<script>" for top-level code
    Span location;         // where that function was executing when the error happened
};

struct RuntimeError {
    std::string message;
    Span span;
    std::string hint;
    std::vector<TraceFrame> trace;  // outermost frame first
};

// Message with source snippet, followed by the stack trace.
std::string renderRuntimeError(const RuntimeError& error, std::string_view source, std::string_view filename);

// Tree-walking interpreter. One instance keeps its global scope between run()
// calls, which is what the REPL needs.
class Interpreter {
public:
    explicit Interpreter(std::ostream& out);
    ~Interpreter();
    Interpreter(const Interpreter&) = delete;
    Interpreter& operator=(const Interpreter&) = delete;

    // Executes the program. If its last statement is an expression statement,
    // returns that expression's value. Throws RuntimeError.
    std::optional<Value> run(const Program& program);

    void defineGlobal(const std::string& name, Value value);

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace ms
