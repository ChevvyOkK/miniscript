#pragma once

#include <string_view>
#include <vector>

#include "diagnostic.hpp"
#include "token.hpp"

namespace ms {

struct LexResult {
    std::vector<Token> tokens;  // always terminated by an Eof token
    std::vector<Diagnostic> diagnostics;
};

// Tokenizes the whole input. The lexer never throws: invalid input produces a
// diagnostic, is skipped, and scanning continues, so one run reports every
// lexical error. Token lexemes are views into `source`, which must outlive them.
LexResult lex(std::string_view source);

}  // namespace ms
