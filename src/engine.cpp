#include "engine.hpp"

#include "interpreter.hpp"
#include "vm.hpp"

namespace ms {
namespace {

class TreeEngine : public Engine {
public:
    explicit TreeEngine(std::ostream& out) : interpreter_(out) {}

    std::optional<std::string> run(const Program& program) override {
        const std::optional<Value> value = interpreter_.run(program);
        if (value && !std::holds_alternative<Nil>(*value)) {
            return repr(*value);
        }
        return std::nullopt;
    }

private:
    Interpreter interpreter_;
};

class VmEngine : public Engine {
public:
    explicit VmEngine(std::ostream& out) : vm_(out) {}

    std::optional<std::string> run(const Program& program) override { return vm_.run(program); }

private:
    Vm vm_;
};

}  // namespace

std::unique_ptr<Engine> makeEngine(Backend backend, std::ostream& out) {
    if (backend == Backend::Vm) {
        return std::make_unique<VmEngine>(out);
    }
    return std::make_unique<TreeEngine>(out);
}

}  // namespace ms
