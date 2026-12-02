#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include "ast_printer.hpp"
#include "diagnostic.hpp"
#include "lexer.hpp"
#include "parser.hpp"

namespace {

constexpr int kExitUsage = 64;
constexpr int kExitDataErr = 65;
constexpr int kExitNoInput = 66;

enum class Mode { Ast, Tokens };

void printUsage() {
    std::cerr << "usage: miniscript [--tokens | --ast] [file.ms]\n"
                 "  with a file: process it\n"
                 "  without:     start the REPL (type :quit to leave)\n";
}

void reportDiagnostics(const std::vector<ms::Diagnostic>& diagnostics, const std::string& source,
                       const std::string& name) {
    for (const ms::Diagnostic& d : diagnostics) {
        std::cerr << ms::renderDiagnostic(d, source, name) << '\n';
    }
    std::cerr << diagnostics.size() << (diagnostics.size() == 1 ? " error" : " errors") << " found\n";
}

// Returns true on success.
bool process(const std::string& source, const std::string& name, Mode mode) {
    if (mode == Mode::Tokens) {
        const ms::LexResult result = ms::lex(source);
        if (!result.diagnostics.empty()) {
            reportDiagnostics(result.diagnostics, source, name);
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
    const ms::ParseResult result = ms::parse(source);
    if (!result.diagnostics.empty()) {
        reportDiagnostics(result.diagnostics, source, name);
        return false;
    }
    std::cout << ms::dump(result.program) << '\n';
    return true;
}

int runFile(const std::string& path, Mode mode) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        std::cerr << "miniscript: cannot open '" << path << "'\n";
        return kExitNoInput;
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return process(buffer.str(), path, mode) ? 0 : kExitDataErr;
}

int runRepl(Mode mode) {
    std::cout << "MiniScript REPL (parser only for now). :quit to exit.\n";
    std::string line;
    for (;;) {
        std::cout << "> " << std::flush;
        if (!std::getline(std::cin, line) || line == ":quit") {
            break;
        }
        process(line, "<repl>", mode);
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    Mode mode = Mode::Ast;
    const char* file = nullptr;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--tokens") == 0) {
            mode = Mode::Tokens;
        } else if (std::strcmp(argv[i], "--ast") == 0) {
            mode = Mode::Ast;
        } else if (argv[i][0] == '-' && argv[i][1] != '\0') {
            printUsage();
            return kExitUsage;
        } else if (file == nullptr) {
            file = argv[i];
        } else {
            printUsage();
            return kExitUsage;
        }
    }
    return file == nullptr ? runRepl(mode) : runFile(file, mode);
}
