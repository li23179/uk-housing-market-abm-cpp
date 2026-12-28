#include "cli/command_line.hpp"

#include <charconv>
#include <format>
#include <string>

namespace housing::cli {

namespace {

// The four options the Java model defines, and -threads. Java writes them as single-dash names
// ("-configFile"), so they are matched as whole tokens here.
constexpr std::string_view kConfigFileOption = "-configFile";
constexpr std::string_view kOutputFolderOption = "-outputFolder";
constexpr std::string_view kDevOption = "-dev";
constexpr std::string_view kHelpOption = "-help";
constexpr std::string_view kThreadsOption = "-threads";

/// True if the token is one of the options above. Used to decide whether the token after an
/// option that takes a value is its value or the next option (commons-cli makes the same decision).
bool isKnownOption(std::string_view token) {
    return token == kConfigFileOption || token == kOutputFolderOption || token == kDevOption ||
           token == kHelpOption || token == kThreadsOption;
}

/// The value of -threads: a whole number of at least 1, or 0 if it is not one.
std::int32_t parseThreads(std::string_view value) {
    std::int32_t threads = 0;
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), threads);
    if (error != std::errc() || end != value.data() + value.size() || threads < 1) return 0;
    return threads;
}

} // namespace

std::string defaultOutputFolder(std::chrono::system_clock::time_point now) {
    // ISO 8601 UTC time, to the microsecond (the finest every platform's clock offers), with '-'
    // instead of ':' because ':' is not allowed in Windows folder names.
    return std::format("Results/{:%Y-%m-%dT%H-%M-%S}Z/", std::chrono::floor<std::chrono::microseconds>(now));
}

ParseResult parse(const std::vector<std::string>& args, std::chrono::system_clock::time_point now) {
    ParseResult result;
    bool haveConfigFile = false;   // set once a value is taken, so later repeats are ignored
    bool haveOutputFolder = false;
    bool haveThreads = false;

    // Walk through the arguments left to right. Options that take a value consume the next token
    // too (hence ++i below). The first error stops parsing, as in commons-cli.

    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string& token = args[i];
        if (token == kConfigFileOption || token == kOutputFolderOption || token == kThreadsOption) {
            // commons-cli takes the next token as the value unless it is itself a known option
            if (i + 1 >= args.size() || isKnownOption(args[i + 1])) {
                result.error = "Missing argument for option: " + token.substr(1);
                return result;
            }
            const std::string& value = args[++i]; // consume the value token
            // commons-cli getOptionValue returns the first value when an option is repeated
            if (token == kConfigFileOption && !haveConfigFile) {
                result.arguments.configFile = value;
                haveConfigFile = true;
            } else if (token == kOutputFolderOption && !haveOutputFolder) {
                result.arguments.outputFolder = value;
                haveOutputFolder = true;
            } else if (token == kThreadsOption && !haveThreads) {
                result.arguments.threads = parseThreads(value);
                if (result.arguments.threads == 0) {
                    result.error = "Invalid value for option threads: " + value + " (a whole number of at least 1)";
                    return result;
                }
                haveThreads = true;
            }
        } else if (token == kDevOption) {
            result.arguments.dev = true;
        } else if (token == kHelpOption) {
            result.arguments.help = true;
        } else if (token.size() > 1 && token.front() == '-') {
            // Looks like an option but is not one of ours (this also covers "--help" and
            // "-configFile=x", which Java rejects too). A lone "-" is not an option.
            result.error = "Unrecognized option: " + token;
            return result;
        }
        // Any other token is a positional argument, which the Java model ignores.
    }

    // Fill in the defaults for options that were not given, as Model.handleInputArguments does.
    if (!haveConfigFile) {
        result.arguments.configFile = std::string(kDefaultConfigFile);
    }
    if (!haveOutputFolder) {
        result.arguments.outputFolder = defaultOutputFolder(now);
    } else if (result.arguments.outputFolder.empty() || result.arguments.outputFolder.back() != '/') {
        // Java appends '/' when it is missing, because output file names are added directly after it.
        result.arguments.outputFolder += '/';
    }
    result.ok = true;
    return result;
}

std::string_view helpText() {
    // Copied verbatim from the Java model's output (including its "contentinside" typo), then the
    // -threads lines; checked against tests/fixtures/java_help.txt, which was captured from
    // `housing.Model -help`.
    static const std::string text = std::string(
        "usage: spatial-housing-model\n"
        " -configFile <arg>     Configuration file to be used (address within\n"
        "                       project folder). By default,\n"
        "                       'src/main/resources/config.properties' is used.\n"
        " -dev                  Removes security question before erasing the\n"
        "                       contentinside output folder (if the folder already\n"
        "                       exists).\n"
        " -help                 Print input arguments usage information.\n"
        " -outputFolder <arg>   Folder in which to collect all results (address\n"
        "                       within project folder). By default,\n"
        "                       'Results/<current date and time>/' is used. The\n"
        "                       folder will be created if it does not exist.\n") + std::string(kThreadsHelp);
    return text;
}

} // namespace housing::cli
