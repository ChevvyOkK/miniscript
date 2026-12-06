#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string_view>

#include "ast_printer.hpp"
#include "diagnostic.hpp"
#include "parser.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* bytes, std::size_t size) {
    const std::string_view source(reinterpret_cast<const char*>(bytes), size);
    const ms::ParseResult parsed = ms::parse(source);
    std::size_t lastOffset = 0;
    for (const ms::Diagnostic& diagnostic : parsed.diagnostics) {
        const auto& span = diagnostic.span;
        if (span.offset < lastOffset || span.offset > size || span.length > size - span.offset ||
            span.line == 0 || span.column == 0 || diagnostic.message.empty()) {
            std::abort();
        }
        lastOffset = span.offset;
        ms::renderDiagnostic(diagnostic, source, "<fuzz>");
    }
    if (parsed.diagnostics.empty()) {
        ms::dump(parsed.program);
    }
    return 0;
}
