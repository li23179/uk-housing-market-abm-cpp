#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

/**************************************************************************************************
 * Command-line handling, mirroring housing.Model.handleInputArguments in the Java model so that the
 * dashboard and scripts can launch either implementation with the same arguments:
 *
 *   -configFile <arg>    Configuration file (default: src/main/resources/config.properties)
 *   -outputFolder <arg>  Output folder (default: Results/<current date and time>/)
 *   -dev                 Do not ask before erasing an existing output folder
 *   -help                Print usage information
 *   -threads <arg>       Number of simulations to run at the same time (C++ only; default 1)
 *
 * -threads is the only option Java does not have (phase 9). The help text is Java's with its lines
 * added where commons-cli would put them (options in alphabetical order).
 *
 * Accepted forms are exactly those Java's commons-cli 1.4 DefaultParser accepts for these options:
 * "-option value" only ("--option" and "-option=value" are rejected), unknown "-x" tokens are
 * errors, and other tokens are ignored.
 *
 * One deliberate difference: on a parse error Java prints the error and the help text and then
 * crashes with a NullPointerException (exit code 1). Here the same text is printed and the program
 * exits with code 1 without crashing.
 *************************************************************************************************/
namespace housing::cli {

inline constexpr std::string_view kDefaultConfigFile = "src/main/resources/config.properties";

struct Arguments {
    std::string configFile;   // as given, or kDefaultConfigFile
    std::string outputFolder; // always ends with '/'
    bool dev = false;
    bool help = false;
    std::int32_t threads = 1; // simulations run at the same time; at least 1
};

struct ParseResult {
    bool ok = false;
    Arguments arguments;  // valid only when ok
    std::string error;    // commons-cli style message when !ok, e.g. "Unrecognized option: -x"
};

/// Parses the arguments that follow the program name. `now` is used for the default output folder.
ParseResult parse(const std::vector<std::string>& args, std::chrono::system_clock::time_point now);

/// Default output folder for a given time: "Results/<UTC time to the microsecond>Z/", as in
/// Java's "Results/" + Instant.now().toString().replace(":", "-") + "/" but always with 6 digits
/// after the seconds.
std::string defaultOutputFolder(std::chrono::system_clock::time_point now);

/// The help text's lines for -threads, which Java's does not have.
inline constexpr std::string_view kThreadsHelp =
    " -threads <arg>        Number of simulations to run at the same time,\n"
    "                       each on its own thread (C++ model only). By\n"
    "                       default 1. Results do not depend on it.\n";

/// Usage text: the Java model's commons-cli HelpFormatter output, byte for byte, with
/// kThreadsHelp after the last of Java's options.
std::string_view helpText();

} // namespace housing::cli
