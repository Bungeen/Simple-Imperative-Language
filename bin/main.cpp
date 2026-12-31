#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>

#include <nlohmann/json.hpp>

#include "ast_interpreter/interpreter.h"
#include "ast_json.h"
#include "cli/cli_input_provider.h"
#include "cli/cli_output_provider.h"
#include "compiler/compiler.h"
#include "vm/interpreter.h"

static void print_usage(const char* prog) {
    std::cerr << "Usage:\n"
              << "  " << prog << " ast <file.json>\n"
              << "  " << prog << " interp <file.json>\n"
              << "  " << prog << " vm <file.json>\n";
}

int main(int argc, char* argv[]) {
    if (argc != 3) {
        print_usage(argv[0]);
        return 1;
    }

    const std::string mode = argv[1];
    const char* filename = argv[2];

    try {
        std::ifstream input(filename, std::ios::binary);
        if (!input) {
            throw std::runtime_error(std::string("Cannot open input file: ") + filename);
        }

        if (mode == "ast") {
            StmtPtr program = ast_json::read_program(input);
            program->show(std::cout);
            return 0;
        }

        if (mode == "interp") {
            StmtPtr program = ast_json::read_program(input);
            sil::ast_interp::Interpreter interpreter(
                std::make_unique<CliInputProvider>(),
                std::make_unique<CliOutputProvider>()
            );

            program->execute(interpreter);
            return 0;
        }

        if (mode == "vm") {
            nlohmann::json program_json{};
            input >> program_json;
            auto program = compile(program_json);
            sil::vm::Interpreter interpreter(
                std::make_unique<CliInputProvider>(),
                std::make_unique<CliOutputProvider>()
            );

            interpreter.interpret(std::move(program));
            return 0;
        }

        print_usage(argv[0]);
        return 1;
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << '\n';
        return 1;
    }

    return 0;
}
