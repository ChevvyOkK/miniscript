#pragma once

#include <string>
#include <string_view>

#include "token.hpp"

namespace ms {

struct Diagnostic {
    std::string message;
    Span span;
    std::string hint;  // optional "help:" line
};

// Renders a rustc-style message with the offending source line and a caret
// underline. If `source` is empty (or does not contain the span) only the
// header is printed.
std::string renderDiagnostic(const Diagnostic& diagnostic, std::string_view source,
                             std::string_view filename, std::string_view severity = "error");

}  // namespace ms
