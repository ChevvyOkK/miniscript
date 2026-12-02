#pragma once

#include "interpreter.hpp"

namespace ms {

// Registers len, push, keys, str, num, clock and range as globals.
void installStdlib(Interpreter& interpreter);

}  // namespace ms
