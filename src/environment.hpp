#pragma once

#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "value.hpp"

namespace ms {

struct EnvRegistry;

// One lexical scope: a name table plus a link to the enclosing scope.
// Every scope created through an interpreter is also linked into that
// interpreter's EnvRegistry, so cycles (a closure stored in the scope it
// captured) can be broken when the interpreter is destroyed.
struct Environment {
    std::unordered_map<std::string, Value> vars;
    EnvPtr parent;

    explicit Environment(EnvPtr parentScope = nullptr, EnvRegistry* owner = nullptr);
    ~Environment();
    Environment(const Environment&) = delete;
    Environment& operator=(const Environment&) = delete;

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

private:
    friend struct EnvRegistry;
    EnvRegistry* registry_ = nullptr;
    Environment* prevLive_ = nullptr;
    Environment* nextLive_ = nullptr;
};

// Intrusive list of the live scopes of one interpreter.
struct EnvRegistry {
    Environment* head = nullptr;

    // Empties every live scope so reference cycles through closures are released.
    // Scopes that are still referenced elsewhere stay valid (just empty and unregistered).
    void breakCycles() {
        std::vector<std::unordered_map<std::string, Value>> graveyard;
        Environment* env = head;
        head = nullptr;
        while (env != nullptr) {
            Environment* next = env->nextLive_;
            env->registry_ = nullptr;
            env->prevLive_ = nullptr;
            env->nextLive_ = nullptr;
            graveyard.emplace_back();
            graveyard.back().swap(env->vars);
            env = next;
        }
        graveyard.clear();  // destroys the values; scopes freed here are already unregistered
    }
};

inline Environment::Environment(EnvPtr parentScope, EnvRegistry* owner)
    : parent(std::move(parentScope)), registry_(owner) {
    if (registry_ != nullptr) {
        nextLive_ = registry_->head;
        if (nextLive_ != nullptr) {
            nextLive_->prevLive_ = this;
        }
        registry_->head = this;
    }
}

inline Environment::~Environment() {
    if (registry_ == nullptr) {
        return;
    }
    if (prevLive_ != nullptr) {
        prevLive_->nextLive_ = nextLive_;
    } else {
        registry_->head = nextLive_;
    }
    if (nextLive_ != nullptr) {
        nextLive_->prevLive_ = prevLive_;
    }
}

}  // namespace ms
