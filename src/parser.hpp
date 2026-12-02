#pragma once

#include <string_view>
#include <vector>

#include "ast.hpp"
#include "diagnostic.hpp"

namespace ms {

struct ParseResult {
    Program program;
    // Lexical and syntax errors, ordered by position. When non-empty the
    // program is incomplete and must not be executed.
    std::vector<Diagnostic> diagnostics;
};

// Lexes and parses `source`. Never throws. After a syntax error the parser
// skips to the next statement boundary and keeps going, so one run reports
// every independent error.
ParseResult parse(std::string_view source);

}  // namespace ms
