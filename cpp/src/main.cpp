#include <cctype>
#include <chrono>
#include <exception>
#include <filesystem>
#include <iostream>
#include <string>
#include <system_error>
#include <vector>

#include "cli/command_line.hpp"
#include "config/config.hpp"
#include "model/model.hpp"

namespace {

// Exit codes as Java: 0 success (or the user declined to erase the folder), 1 error.
constexpr int kExitOk = 0;
constexpr int kExitFailure = 1;

namespace fs = std::filesystem;

/// Prepare the output folder and copy the config into it (Java's handleInputArguments). An existing
/// folder is erased only if the user answers yes; with -dev it is kept and overwritten. Returns
/// false if the user declines.
bool prepareOutputFolder(const housing::cli::Arguments& arguments) {
    const fs::path folder(arguments.outputFolder);
    std::error_code error;
    if (fs::exists(folder) && !arguments.dev) {
        std::cout << "\nATTENTION:\n\nThe folder chosen for output, '" << arguments.outputFolder
                  << "', already exists and might contain relevant files.\nDo you still want to proceed and erase all "
                     "content?\n";
        std::string reply;
        std::cin >> reply;
        for (char& c : reply) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (reply != "yes" && reply != "y") return false;
        for (const fs::directory_entry& entry : fs::directory_iterator(folder, error)) {
            fs::remove_all(entry.path(), error);
            if (error) break;
        }
        if (error) std::cerr << "Folder cleaning failed. Reason: " << error.message() << '\n';
    } else {
        fs::create_directories(folder, error);
    }
    const fs::path config(arguments.configFile);
    fs::copy_file(config, folder / config.filename(), fs::copy_options::overwrite_existing, error);
    if (error) std::cerr << "Copying config file to output folder failed. Reason: " << error.message() << '\n';
    return true;
}

}  // namespace

int main(int argc, char* argv[]) {
    const auto start = std::chrono::steady_clock::now();
    const std::vector<std::string> args(argv + 1, argv + argc);
    const auto parsed = housing::cli::parse(args, std::chrono::system_clock::now());

    if (!parsed.ok) {
        std::cerr << "Parsing failed. Reason: " << parsed.error << '\n';
        std::cout << housing::cli::helpText();
        return kExitFailure;
    }
    if (parsed.arguments.help) {
        std::cout << housing::cli::helpText();
        return kExitOk;
    }

    try {
        if (!prepareOutputFolder(parsed.arguments)) return kExitOk;
        const housing::config::Config config = housing::config::Config::load(parsed.arguments.configFile);
        housing::model::runModel(config, parsed.arguments.outputFolder, std::cout, parsed.arguments.threads);
    } catch (const std::exception& e) {
        std::cerr << "housing-model: " << e.what() << '\n';
        return kExitFailure;
    }

    const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - start;
    std::cout << "Computing time: " << elapsed.count() << '\n';
    return kExitOk;
}
