#include "stdlib.hpp"

#include <cmath>
#include <cstdlib>
#include <ctime>
#include <string>
#include <vector>

namespace ms {
namespace {

constexpr double kMaxRange = 10'000'000.0;

void def(Interpreter& interpreter, const char* name, std::size_t arity, NativeImpl impl) {
    interpreter.defineGlobal(name, Value{std::make_shared<const NativeFn>(NativeFn{name, arity, impl})});
}

bool isInteger(double d) {
    return std::isfinite(d) && d == std::floor(d);
}

Value nativeLen(std::vector<Value>& args) {
    const Value& v = args[0];
    if (const std::string* s = std::get_if<std::string>(&v)) {
        return Value{static_cast<double>(s->size())};
    }
    if (const ListPtr* l = std::get_if<ListPtr>(&v)) {
        return Value{static_cast<double>((*l)->items.size())};
    }
    if (const MapPtr* m = std::get_if<MapPtr>(&v)) {
        return Value{static_cast<double>((*m)->entries.size())};
    }
    throw NativeError{std::string("expects a string, list or map, got ") + typeName(v)};
}

Value nativePush(std::vector<Value>& args) {
    const ListPtr* l = std::get_if<ListPtr>(&args[0]);
    if (l == nullptr) {
        throw NativeError{std::string("expects a list as its first argument, got ") + typeName(args[0])};
    }
    (*l)->items.push_back(args[1]);
    return Value{};
}

Value nativeKeys(std::vector<Value>& args) {
    const MapPtr* m = std::get_if<MapPtr>(&args[0]);
    if (m == nullptr) {
        throw NativeError{std::string("expects a map, got ") + typeName(args[0])};
    }
    auto list = std::make_shared<ListObj>();
    for (const auto& entry : (*m)->entries) {
        list->items.push_back(Value{entry.first});
    }
    return Value{list};
}

Value nativeStr(std::vector<Value>& args) {
    return Value{display(args[0])};
}

Value nativeNum(std::vector<Value>& args) {
    const Value& v = args[0];
    if (std::holds_alternative<double>(v)) {
        return v;
    }
    const std::string* s = std::get_if<std::string>(&v);
    if (s == nullptr) {
        throw NativeError{std::string("expects a string or a number, got ") + typeName(v)};
    }
    if (s->empty()) {
        return Value{};
    }
    for (const char c : *s) {
        const bool allowed = (c >= '0' && c <= '9') || c == '+' || c == '-' || c == '.' || c == 'e' || c == 'E';
        if (!allowed) {
            return Value{};  // rejects spaces, "inf", "nan", hex
        }
    }
    char* end = nullptr;
    const double d = std::strtod(s->c_str(), &end);
    if (end != s->c_str() + s->size()) {
        return Value{};
    }
    return Value{d};
}

Value nativeClock(std::vector<Value>&) {
    return Value{static_cast<double>(std::clock()) / static_cast<double>(CLOCKS_PER_SEC)};
}

Value nativeRange(std::vector<Value>& args) {
    const double* from = std::get_if<double>(&args[0]);
    const double* to = std::get_if<double>(&args[1]);
    if (from == nullptr || to == nullptr || !isInteger(*from) || !isInteger(*to)) {
        throw NativeError{"expects two integers"};
    }
    if (*to - *from > kMaxRange) {
        throw NativeError{"range is too large"};
    }
    auto list = std::make_shared<ListObj>();
    for (double i = *from; i < *to; i += 1.0) {
        list->items.push_back(Value{i});
    }
    return Value{list};
}

}  // namespace

void installStdlib(Interpreter& interpreter) {
    def(interpreter, "len", 1, nativeLen);
    def(interpreter, "push", 2, nativePush);
    def(interpreter, "keys", 1, nativeKeys);
    def(interpreter, "str", 1, nativeStr);
    def(interpreter, "num", 1, nativeNum);
    def(interpreter, "clock", 0, nativeClock);
    def(interpreter, "range", 2, nativeRange);
}

}  // namespace ms
