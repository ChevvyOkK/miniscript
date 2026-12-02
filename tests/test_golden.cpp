#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "engine.hpp"
#include "parser.hpp"

namespace fs = std::filesystem;

namespace {

std::string readFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream buffer;
    buffer << in.rdbuf();
    std::string text = buffer.str();
    text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());  // tolerate CRLF checkouts
    return text;
}

}  // namespace

// Every examples/NAME.ms is run and its output compared with examples/NAME.out.
TEST_CASE("example programs produce their golden output on both backends") {
    std::vector<fs::path> programs;
    for (const auto& entry : fs::directory_iterator(MS_EXAMPLES_DIR)) {
        if (entry.path().extension() == ".ms") {
            programs.push_back(entry.path());
        }
    }
    std::sort(programs.begin(), programs.end());
    REQUIRE(programs.size() >= 6);  // guards against silently testing nothing

    for (const fs::path& program : programs) {
        CAPTURE(program.filename().string());
        fs::path expectedPath = program;
        expectedPath.replace_extension(".out");
        REQUIRE(fs::exists(expectedPath));

        const std::string source = readFile(program);
        const ms::ParseResult parsed = ms::parse(source);
        REQUIRE(parsed.diagnostics.empty());

        const std::string expected = readFile(expectedPath);
        for (const ms::Backend backend : {ms::Backend::Tree, ms::Backend::Vm}) {
            CAPTURE(backend == ms::Backend::Tree ? "tree" : "vm");
            std::ostringstream out;
            const auto engine = ms::makeEngine(backend, out);
            engine->run(parsed.program);
            CHECK(out.str() == expected);
        }
    }
}
