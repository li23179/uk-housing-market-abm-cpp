#include <chrono>
#include <iostream>
#include <string>
#include <vector>

#include "cli/command_line.hpp"

namespace {

    // Exit codes. 0 and 1 match the Java model (success / argument error).
    constexpr int kExitOk = 0;
    constexpr int kExitBadArguments = 1;
    constexpr int kExitNotImplemented = 2;

} // namespace

int main(int argc, char* argv[]) {
    const std::vector<std::string> args(argv + 1, argv + argc);
    const auto parsed = housing::cli::parse(args, std::chrono::system_clock::now());

    if (!parsed.ok) {
        std::cerr << "Parsing failed. Reason: " << parsed.error << '\n';
        std::cout << housing::cli::helpText();
        return kExitBadArguments;
    }

    if (parsed.arguments.help) {
        std::cout << housing::cli::helpText();
        return kExitOk;
    }

    // Phase 1 skeleton: arguments are parsed, but the simulation is ported in later phases.
    std::cerr << "housing-model (C++ port): the simulation is not implemented yet.\n"
        << "  configFile   = " << parsed.arguments.configFile << '\n'
        << "  outputFolder = " << parsed.arguments.outputFolder << '\n'
        << "  dev          = " << (parsed.arguments.dev ? "true" : "false") << '\n';
    return kExitNotImplemented;
}
