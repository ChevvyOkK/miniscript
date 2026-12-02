#include "diagnostic.hpp"

#include <algorithm>
#include <string>

namespace ms {
namespace {

bool isContinuationByte(char c) {
    return (static_cast<unsigned char>(c) & 0xC0U) == 0x80U;
}

std::size_t countCodePoints(std::string_view text) {
    std::size_t n = 0;
    for (char c : text) {
        if (!isContinuationByte(c)) {
            ++n;
        }
    }
    return n;
}

}  // namespace

std::string renderDiagnostic(const Diagnostic& d, std::string_view source,
                             std::string_view filename, std::string_view severity) {
    std::string out;
    out += severity;
    out += ": ";
    out += d.message;
    out += "\n --> ";
    out += filename;
    out += ':';
    out += std::to_string(d.span.line);
    out += ':';
    out += std::to_string(d.span.column);
    out += '\n';

    const std::size_t offset = d.span.offset;
    const bool haveSnippet = !source.empty() && offset <= source.size();
    const std::string lineNo = std::to_string(d.span.line);
    const std::string pad(lineNo.size(), ' ');

    if (haveSnippet) {
        std::size_t lineStart = 0;
        if (offset > 0) {
            const std::size_t nl = source.rfind('\n', offset - 1);
            lineStart = (nl == std::string_view::npos) ? 0 : nl + 1;
        }
        std::size_t lineEnd = source.find('\n', offset);
        if (lineEnd == std::string_view::npos) {
            lineEnd = source.size();
        }
        std::string_view line = source.substr(lineStart, lineEnd - lineStart);
        if (!line.empty() && line.back() == '\r') {
            line.remove_suffix(1);
        }

        // Whitespace under the text before the span; tabs are kept so columns align.
        std::string prefix;
        for (std::size_t i = lineStart; i < offset && i < lineStart + line.size(); ++i) {
            const char c = source[i];
            if (c == '\t') {
                prefix += '\t';
            } else if (!isContinuationByte(c)) {
                prefix += ' ';
            }
        }

        const std::size_t spanEnd =
            std::min<std::size_t>(offset + d.span.length, lineStart + line.size());
        std::size_t carets = 1;
        if (spanEnd > offset) {
            carets = std::max<std::size_t>(1, countCodePoints(source.substr(offset, spanEnd - offset)));
        }

        out += pad + " |\n";
        out += lineNo + " | " + std::string(line) + "\n";
        out += pad + " | " + prefix + std::string(carets, '^') + "\n";
    }
    if (!d.hint.empty()) {
        out += pad + " = help: " + d.hint + "\n";
    }
    return out;
}

}  // namespace ms
