#pragma once

#include <string>

#include "ast.hpp"
#include "interpreter.hpp"  // RuntimeError, reused for compile-time limits
#include "vm_value.hpp"

namespace ms {

// Compiles a parsed program to bytecode. Returns the top-level "<script>"
// function; its value is the last expression statement, if the program ends
// with one (so the REPL can print it). Objects are allocated on `heap`.
// Throws RuntimeError only when a hard limit is exceeded (too many locals,
// constants or upvalues, or a jump that does not fit in 16 bits).
ObjFunction* compileProgram(const Program& program, Heap& heap);

// Human-readable listing of a function and, recursively, of the functions in its constants.
std::string disassemble(const ObjFunction& function);

}  // namespace ms
