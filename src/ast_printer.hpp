#pragma once

#include <string>

#include "ast.hpp"

namespace ms {

// S-expression dump of the tree, e.g. `1 + 2 * 3` -> `(+ 1 (* 2 3))`.
// Used by `miniscript --ast` and by the parser tests.
std::string dump(const Expr& expr);
std::string dump(const Stmt& stmt);
std::string dump(const Program& program);  // one statement per line

}  // namespace ms
