#include "cli/command_line.hpp"

#include <array>
#include <cstdio>

namespace housing::cli {

namespace {

// The four options the Java model defines. Java writes them as single-dash names ("-configFile"),
// so they are matched as whole tokens here.
constexpr std::string_view kConfigFileOption = "-configFile";
constexpr std::string_view kOutputFolderOption = "-outputFolder";
constexpr std::string_view kDevOption = "-dev";
constexpr std::string_view kHelpOption = "-help";

/// True if the token is one of the four options above. Used to decide whether the token after
/// -configFile/-outputFolder is its value or the next option (commons-cli makes the same decision).
bool isKnownOption(std::string_view token) {
    return token == kConfigFileOption || token == kOutputFolderOption || token == kDevOption ||
           token == kHelpOption;
}

/// Java's Instant.toString() prints the fraction of a second with 0, 3, 6 or 9 digits: as few as
/// possible without losing precision. For example 0 ns -> "", 123000000 ns -> ".123",
/// 123456000 ns -> ".123456", 123456789 ns -> ".123456789".
std::string formatFraction(std::chrono::nanoseconds fraction) {
    using namespace std::chrono;
    using namespace std::chrono_literals;
    if (fraction == 0ns) return "";
    std::array<char, 16> buffer{}; // room for "." + 9 digits + terminator
    if (fraction % 1ms == 0ns) {
        std::snprintf(buffer.data(), buffer.size(), ".%03lld",
                      static_cast<long long>(duration_cast<milliseconds>(fraction).count()));
    } else if (fraction % 1us == 0ns) {
        std::snprintf(buffer.data(), buffer.size(), ".%06lld",
                      static_cast<long long>(duration_cast<microseconds>(fraction).count()));
    } else {
        std::snprintf(buffer.data(), buffer.size(), ".%09lld", static_cast<long long>(fraction.count()));
    }
    return buffer.data();
}

} // namespace

std::string defaultOutputFolder(std::chrono::system_clock::time_point now) {
    using namespace std::chrono;
    // Split the time since 1970 (UTC, like Java's Instant) into a calendar date and a time of day.
    const auto nanosSinceEpoch = duration_cast<nanoseconds>(now.time_since_epoch());
    const auto day = floor<days>(nanosSinceEpoch);       // whole days since 1970-01-01
    const year_month_day date{sys_days{day}};            // -> year, month, day
    const hh_mm_ss<nanoseconds> time{nanosSinceEpoch - day}; // remainder -> hours, minutes, seconds, fraction

    // Format as Java's ISO-8601 "2026-12-16T10:10:00", but with '-' instead of ':' because the Java
    // code calls replace(":", "-") (':' is not allowed in Windows folder names).
    std::array<char, 32> stamp{}; // room for "yyyy-mm-ddThh-mm-ss" + terminator
    std::snprintf(stamp.data(), stamp.size(), "%04d-%02u-%02uT%02lld-%02lld-%02lld",
                  static_cast<int>(date.year()), static_cast<unsigned>(date.month()),
                  static_cast<unsigned>(date.day()), static_cast<long long>(time.hours().count()),
                  static_cast<long long>(time.minutes().count()),
                  static_cast<long long>(time.seconds().count()));
    return "Results/" + std::string(stamp.data()) + formatFraction(time.subseconds()) + "Z/";
}

ParseResult parse(const std::vector<std::string>& args, std::chrono::system_clock::time_point now) {
    ParseResult result;
    bool haveConfigFile = false;   // set once a value is taken, so later repeats are ignored
    bool haveOutputFolder = false;

    // Walk through the arguments left to right. Options that take a value consume the next token
    // too (hence ++i below). The first error stops parsing, as in commons-cli.

    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string& token = args[i];
        if (token == kConfigFileOption || token == kOutputFolderOption) {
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
    // Copied verbatim from the Java model's output (including its "contentinside" typo); checked
    // against tests/fixtures/java_help.txt, which was captured from `housing.Model -help`.
    static constexpr std::string_view text =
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
        "                       folder will be created if it does not exist.\n";
    return text;
}

} // namespace housing::cli
