#include "value.hpp"

#include "format.hpp"

namespace ms {
namespace {

constexpr int kMaxPrintDepth = 8;

std::string render(const Value& value, bool quoteStrings, int depth) {
    if (std::holds_alternative<Nil>(value)) {
        return "nil";
    }
    if (const bool* b = std::get_if<bool>(&value)) {
        return *b ? "true" : "false";
    }
    if (const double* d = std::get_if<double>(&value)) {
        return formatNumber(*d);
    }
    if (const std::string* s = std::get_if<std::string>(&value)) {
        return quoteStrings ? quoteString(*s) : *s;
    }
    if (const ListPtr* list = std::get_if<ListPtr>(&value)) {
        if (depth >= kMaxPrintDepth) {
            return "[...]";
        }
        std::string out = "[";
        bool first = true;
        for (const Value& item : (*list)->items) {
            if (!first) {
                out += ", ";
            }
            first = false;
            out += render(item, true, depth + 1);
        }
        return out + "]";
    }
    if (const MapPtr* map = std::get_if<MapPtr>(&value)) {
        if (depth >= kMaxPrintDepth) {
            return "{...}";
        }
        std::string out = "{";
        bool first = true;
        for (const auto& entry : (*map)->entries) {
            if (!first) {
                out += ", ";
            }
            first = false;
            out += quoteString(entry.first) + ": " + render(entry.second, true, depth + 1);
        }
        return out + "}";
    }
    if (const ClosurePtr* closure = std::get_if<ClosurePtr>(&value)) {
        const std::string& name = (*closure)->decl->name;
        return name.empty() ? "<fn>" : "<fn " + name + ">";
    }
    if (const NativePtr* native = std::get_if<NativePtr>(&value)) {
        return "<native " + (*native)->name + ">";
    }
    return "?";
}

}  // namespace

bool isTruthy(const Value& value) {
    if (std::holds_alternative<Nil>(value)) {
        return false;
    }
    if (const bool* b = std::get_if<bool>(&value)) {
        return *b;
    }
    return true;
}

const char* typeName(const Value& value) {
    const char* name = "?";
    if (std::holds_alternative<Nil>(value)) {
        name = "nil";
    } else if (std::holds_alternative<bool>(value)) {
        name = "bool";
    } else if (std::holds_alternative<double>(value)) {
        name = "number";
    } else if (std::holds_alternative<std::string>(value)) {
        name = "string";
    } else if (std::holds_alternative<ListPtr>(value)) {
        name = "list";
    } else if (std::holds_alternative<MapPtr>(value)) {
        name = "map";
    } else {
        name = "function";  // closures and natives
    }
    return name;
}

std::string display(const Value& value) {
    return render(value, false, 0);
}

std::string repr(const Value& value) {
    return render(value, true, 0);
}

bool valuesEqual(const Value& a, const Value& b) {
    if (a.index() != b.index()) {
        return false;
    }
    if (std::holds_alternative<Nil>(a)) {
        return true;
    }
    if (const bool* x = std::get_if<bool>(&a)) {
        return *x == std::get<bool>(b);
    }
    if (const double* x = std::get_if<double>(&a)) {
        return *x == std::get<double>(b);
    }
    if (const std::string* x = std::get_if<std::string>(&a)) {
        return *x == std::get<std::string>(b);
    }
    // lists, maps and functions compare by identity
    if (const ListPtr* x = std::get_if<ListPtr>(&a)) {
        return *x == std::get<ListPtr>(b);
    }
    if (const MapPtr* x = std::get_if<MapPtr>(&a)) {
        return *x == std::get<MapPtr>(b);
    }
    if (const ClosurePtr* x = std::get_if<ClosurePtr>(&a)) {
        return *x == std::get<ClosurePtr>(b);
    }
    return std::get<NativePtr>(a) == std::get<NativePtr>(b);
}

}  // namespace ms
