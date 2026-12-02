#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>

#include "diagnostic.hpp"
#include "lexer.hpp"

namespace {

constexpr int kExitUsage = 64;
constexpr int kExitDataErr = 65;
constexpr int kExitNoInput = 66;

void printUsage() {
    std::cerr << "usage: miniscript [file.ms]\n"
                 "  with a file: run it\n"
                 "  without:     start the REPL (type :quit to leave)\n";
}

// Returns true when the source lexed without errors.
bool dumpTokens(const std::string& source, const std::string& name) {
    const ms::LexResult result = ms::lex(source);
    for (const ms::Diagnostic& d : result.diagnostics) {
        std::cerr << ms::renderDiagnostic(d, source, name) << '\n';
    }
    if (!result.diagnostics.empty()) {
        return false;
    }
    for (const ms::Token& t : result.tokens) {
        std::cout << t.span.line << ':' << t.span.column << '\t' << ms::tokenTypeName(t.type);
        if (t.type == ms::TokenType::Identifier || t.type == ms::TokenType::Number) {
            std::cout << '\t' << t.lexeme;
        } else if (t.type == ms::TokenType::String) {
            std::cout << '\t' << t.text;
        }
        std::cout << '\n';
    }
    return true;
}

int runFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        std::cerr << "miniscript: cannot open '" << path << "'\n";
        return kExitNoInput;
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return dumpTokens(buffer.str(), path) ? 0 : kExitDataErr;
}

int runRepl() {
    std::cout << "MiniScript REPL (lexer only for now). :quit to exit.\n";
    std::string line;
    for (;;) {
        std::cout << "> " << std::flush;
        if (!std::getline(std::cin, line) || line == ":quit") {
            break;
        }
        dumpTokens(line, "<repl>");
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc == 1) {
        return runRepl();
    }
    if (argc == 2) {
        return runFile(argv[1]);
    }
    printUsage();
    return kExitUsage;
}
