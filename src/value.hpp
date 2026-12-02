#pragma once

#include <cstddef>
#include <map>
#include <memory>
#include <string>
#include <variant>
#include <vector>

#include "ast.hpp"

namespace ms {

struct Nil {};

struct ListObj;
struct MapObj;
struct Closure;
struct NativeFn;
struct Environment;

using ListPtr = std::shared_ptr<ListObj>;
using MapPtr = std::shared_ptr<MapObj>;
using ClosurePtr = std::shared_ptr<Closure>;
using NativePtr = std::shared_ptr<const NativeFn>;
using EnvPtr = std::shared_ptr<Environment>;

// A runtime value. Lists, maps and functions have reference semantics
// (copying a Value copies the pointer, not the object). Reference counting
// cannot reclaim cycles (a closure stored in the scope it captured); that is
// what the mark-and-sweep collector of milestone M5 is for.
using Value = std::variant<Nil, bool, double, std::string, ListPtr, MapPtr, ClosurePtr, NativePtr>;

struct ListObj {
    std::vector<Value> items;
};

// std::map keeps keys sorted, which makes `keys()` and printing deterministic.
struct MapObj {
    std::map<std::string, Value> entries;
};

struct Closure {
    FunctionPtr decl;
    EnvPtr env;  // the scope the function was created in
};

using NativeImpl = Value (*)(std::vector<Value>& args);

struct NativeFn {
    std::string name;
    std::size_t arity;
    NativeImpl impl;
};

// Thrown by native functions; the interpreter turns it into a RuntimeError at the call site.
struct NativeError {
    std::string message;
};

bool isTruthy(const Value& value);          // only nil and false are falsy
const char* typeName(const Value& value);   // "nil", "bool", "number", "string", "list", "map", "function"
std::string display(const Value& value);    // what `print` shows: strings are raw
std::string repr(const Value& value);       // like display, but strings are quoted
bool valuesEqual(const Value& a, const Value& b);

}  // namespace ms
