#pragma once

#include <iosfwd>
#include <memory>
#include <optional>
#include <string>

#include "ast.hpp"

namespace ms {

enum class Backend { Tree, Vm };

// One interface over both execution backends, so the CLI and the tests can run
// the same program through either. State (globals) persists between run() calls.
class Engine {
public:
    virtual ~Engine() = default;

    // Runs the program. If it ends with an expression statement whose value is
    // not nil, returns repr() of that value. Throws RuntimeError.
    virtual std::optional<std::string> run(const Program& program) = 0;
};

struct EngineOptions {
    bool gcStress = false;  // VM only: collect garbage after every allocation
};

std::unique_ptr<Engine> makeEngine(Backend backend, std::ostream& out, EngineOptions options = {});

}  // namespace ms
