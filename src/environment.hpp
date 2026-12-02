#pragma once

#include <string>
#include <unordered_map>
#include <utility>

#include "value.hpp"

namespace ms {

// One lexical scope: a name table plus a link to the enclosing scope.
struct Environment {
    std::unordered_map<std::string, Value> vars;
    EnvPtr parent;

    explicit Environment(EnvPtr parentScope = nullptr) : parent(std::move(parentScope)) {}

    void define(const std::string& name, Value value) { vars[name] = std::move(value); }

    // Nearest binding of `name` in this scope or an enclosing one, or nullptr.
    Value* find(const std::string& name) {
        for (Environment* scope = this; scope != nullptr; scope = scope->parent.get()) {
            const auto it = scope->vars.find(name);
            if (it != scope->vars.end()) {
                return &it->second;
            }
        }
        return nullptr;
    }
};

}  // namespace ms
