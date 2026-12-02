#include <cstring>
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "ast_printer.hpp"
#include "compiler.hpp"
#include "diagnostic.hpp"
#include "engine.hpp"
#include "interpreter.hpp"
#include "lexer.hpp"
#include "parser.hpp"

namespace {

constexpr int kExitOk = 0;
constexpr int kExitUsage = 64;
constexpr int kExitDataErr = 65;
constexpr int kExitNoInput = 66;
constexpr int kExitSoftware = 70;

enum class Mode { Run, Ast, Tokens, Dis };

void printUsage() {
    std::cerr << "usage: miniscript [--tokens | --ast] [file.ms]\n"
                 "  with a file: run it (--tokens / --ast print tokens / syntax tree instead)\n"
                 "  without:     start the REPL (type :quit to leave)\n";
}

void reportDiagnostics(const std::vector<ms::Diagnostic>& diagnostics, const std::string& source,
                       const std::string& name) {
    for (const ms::Diagnostic& d : diagnostics) {
        std::cerr << ms::renderDiagnostic(d, source, name) << '\n';
    }
    std::cerr << diagnostics.size() << (diagnostics.size() == 1 ? " error" : " errors") << " found\n";
}

int dumpTokens(const std::string& source, const std::string& name) {
    const ms::LexResult result = ms::lex(source);
    if (!result.diagnostics.empty()) {
        reportDiagnostics(result.diagnostics, source, name);
        return kExitDataErr;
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
    return kExitOk;
}

// Processes one complete source text and returns the process exit code.
int process(const std::string& source, const std::string& name, Mode mode, ms::Engine& engine) {
    if (mode == Mode::Tokens) {
        return dumpTokens(source, name);
    }
    const ms::ParseResult parsed = ms::parse(source);
    if (!parsed.diagnostics.empty()) {
        reportDiagnostics(parsed.diagnostics, source, name);
        return kExitDataErr;
    }
    if (mode == Mode::Ast) {
        std::cout << ms::dump(parsed.program) << '\n';
        return kExitOk;
    }
    if (mode == Mode::Dis) {
        ms::Heap heap;
        try {
            std::cout << ms::disassemble(*ms::compileProgram(parsed.program, heap));
        } catch (const ms::RuntimeError& error) {
            std::cerr << ms::renderRuntimeError(error, source, name);
            return kExitSoftware;
        }
        return kExitOk;
    }
    try {
        engine.run(parsed.program);
    } catch (const ms::RuntimeError& error) {
        std::cerr << ms::renderRuntimeError(error, source, name);
        return kExitSoftware;
    }
    return kExitOk;
}

int runFile(const std::string& path, Mode mode, ms::Backend backend, ms::EngineOptions options) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        std::cerr << "miniscript: cannot open '" << path << "'\n";
        return kExitNoInput;
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    const std::unique_ptr<ms::Engine> engine = ms::makeEngine(backend, std::cout, options);
    return process(buffer.str(), path, mode, *engine);
}

// A REPL line may omit the final ';' ("1 + 2" works).
std::string completeLine(std::string line) {
    const std::size_t last = line.find_last_not_of(" \t\r");
    if (last != std::string::npos && line[last] != ';' && line[last] != '}') {
        line += ';';
    }
    return line;
}

int runRepl(Mode mode, ms::Backend backend, ms::EngineOptions options) {
    std::cout << "MiniScript REPL. One statement per line; :quit to exit.\n";
    const std::unique_ptr<ms::Engine> engine = ms::makeEngine(backend, std::cout, options);
    std::string line;
    for (;;) {
        std::cout << "> " << std::flush;
        if (!std::getline(std::cin, line) || line == ":quit") {
            break;
        }
        const std::string source = completeLine(line);
        if (mode != Mode::Run) {
            process(source, "<repl>", mode, *engine);
            continue;
        }
        const ms::ParseResult parsed = ms::parse(source);
        if (!parsed.diagnostics.empty()) {
            reportDiagnostics(parsed.diagnostics, source, "<repl>");
            continue;
        }
        try {
            const std::optional<std::string> shown = engine->run(parsed.program);
            if (shown) {
                std::cout << *shown << '\n';
            }
        } catch (const ms::RuntimeError& error) {
            // Functions may come from earlier lines, so a snippet is only reliable at top level.
            const std::string_view snippetSource = error.trace.size() == 1 ? std::string_view(source) : std::string_view();
            std::cerr << ms::renderRuntimeError(error, snippetSource, "<repl>");
        }
    }
    return kExitOk;
}

}  // namespace

int main(int argc, char** argv) {
    Mode mode = Mode::Run;
    ms::Backend backend = ms::Backend::Vm;
    ms::EngineOptions options;
    const char* file = nullptr;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--tokens") == 0) {
            mode = Mode::Tokens;
        } else if (std::strcmp(argv[i], "--ast") == 0) {
            mode = Mode::Ast;
        } else if (std::strcmp(argv[i], "--dis") == 0) {
            mode = Mode::Dis;
        } else if (std::strcmp(argv[i], "--gc-stress") == 0) {
            options.gcStress = true;
        } else if (std::strcmp(argv[i], "--backend=tree") == 0) {
            backend = ms::Backend::Tree;
        } else if (std::strcmp(argv[i], "--backend=vm") == 0) {
            backend = ms::Backend::Vm;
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
    return file == nullptr ? runRepl(mode, backend, options) : runFile(file, mode, backend, options);
}
