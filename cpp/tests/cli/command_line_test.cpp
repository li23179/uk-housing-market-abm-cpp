// Tests for the command-line handling in src/cli/command_line.cpp.
//
// Goal: the C++ executable must accept exactly the same arguments as the Java model
// (housing.Model), so the dashboard and Python scripts can launch either one unchanged.
//
// Where the expected values come from: every expected string below was produced by the Java model
// itself (running `housing.Model` with these arguments), not written from memory. The one exception
// is the default output folder's time stamp, which is formatted the C++ way (see its test). If a test here fails, the C++ behaves differently from Java.

#include "cli/command_line.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using housing::cli::defaultOutputFolder;
using housing::cli::helpText;
using housing::cli::parse;

using namespace std::chrono_literals; // 2026y, 10h, 10min, 123ms, 123456us, 7us, ...
using std::chrono::December;
using std::chrono::February;
using std::chrono::January;

namespace {

    /// A point in time given as a UTC calendar date plus a time of day, e.g.
    /// utc(2026y / December / 16, 10h + 10min + 123ms) is 2026-12-16T10:10:00.123Z.
    /// Java's Instant counts from the same origin (1970-01-01T00:00:00Z), so both languages are given
    /// the same instant.
    std::chrono::system_clock::time_point utc(std::chrono::year_month_day date, std::chrono::nanoseconds timeOfDay) {
        return std::chrono::time_point_cast<std::chrono::system_clock::duration>(std::chrono::sys_days{ date } + timeOfDay);
    }

    // Dates used by the tests. Any dates would do; these were chosen for what they exercise.
    constexpr auto kUnixEpoch = 1970y / January / 1;   // where Java's Instant and the system clock start
    constexpr auto kTestDay = 2026y / December / 16;   // an ordinary recent date
    constexpr auto kLeapDay = 2024y / February / 29;   // checks the calendar conversion handles 29 February

    /// A fixed "current time" for the tests. The default output folder name contains the current time,
    /// so using the real clock would make the expected value change on every run.
    const auto kNow = utc(kTestDay, 10h + 10min + 123456us); // 2026-12-16T10:10:00.123456Z

    /// Shorthand: parse the given arguments (everything after the program name) at time kNow.
    housing::cli::ParseResult parseArgs(std::vector<std::string> args) { return parse(args, kNow); }

} // namespace

// The fixture file java_help.txt is the exact output of `java housing.Model -help`, captured from
// the Java model. Comparing byte by byte catches any difference in wording, spacing or line breaks.
// The C++ help is Java's followed by the lines for -threads, the one option Java lacks (phase 9):
// commons-cli lists options alphabetically, and -threads comes after Java's last, -outputFolder.
TEST_CASE("help text is the Java model's -help output byte for byte, then the -threads lines", "[phase1][cli]") {
    std::ifstream file(std::string(HOUSING_TEST_FIXTURE_DIR) + "/java_help.txt", std::ios::binary);
    REQUIRE(file.good()); // stop here if the fixture is missing, rather than comparing with ""
    std::stringstream javaHelp;
    javaHelp << file.rdbuf();
    CHECK(std::string(helpText()) == javaHelp.str() + std::string(housing::cli::kThreadsHelp));
    // The added lines are laid out as commons-cli lays out Java's: descriptions from column 24,
    // no line longer than Java's longest
    std::istringstream lines{std::string(housing::cli::kThreadsHelp)};
    std::size_t longest = 0;
    for (std::string line; std::getline(lines, line);) {
        longest = std::max(longest, line.size());
        CHECK(line.find_first_not_of(' ', line.starts_with(" -threads") ? 15 : 0) == 23);
    }
    CHECK(longest <= 73);
}

TEST_CASE("threads option takes a whole number of at least 1, by default 1", "[phase9][cli]") {
    CHECK(parseArgs({}).arguments.threads == 1);
    CHECK(parseArgs({ "-threads", "8" }).arguments.threads == 8);
    CHECK(parseArgs({ "-threads", "3", "-threads", "5" }).arguments.threads == 3); // first value, as other options
    for (const std::string bad : { "0", "-2", "two", "2.5", "4x", "" }) {
        INFO("value '" << bad << "'");
        const auto result = parseArgs({ "-threads", bad });
        CHECK_FALSE(result.ok);
        CHECK(result.error == "Invalid value for option threads: " + bad + " (a whole number of at least 1)");
    }
    const auto missing = parseArgs({ "-threads", "-dev" });
    CHECK_FALSE(missing.ok);
    CHECK(missing.error == "Missing argument for option: threads");
    // -threads is a known option, so it is not taken as -configFile's value
    CHECK(parseArgs({ "-configFile", "-threads", "2" }).error == "Missing argument for option: configFile");
}

// With no arguments, Java uses src/main/resources/config.properties and writes to
// Results/<current time>/ (see Model.handleInputArguments).
TEST_CASE("defaults match the Java model", "[phase1][cli]") {
    const auto result = parseArgs({});
    REQUIRE(result.ok);
    CHECK(result.arguments.configFile == "src/main/resources/config.properties");
    CHECK(result.arguments.outputFolder == "Results/2026-12-16T10-10-00.123456Z/"); // kNow, ':' -> '-'
    CHECK_FALSE(result.arguments.dev);
    CHECK_FALSE(result.arguments.help);
}

// The normal way the dashboard and scripts call the model.
TEST_CASE("all options are parsed", "[phase1][cli]") {
    const auto result = parseArgs({ "-configFile", "cfg/a.properties", "-outputFolder", "out/run", "-dev" });
    REQUIRE(result.ok);
    CHECK(result.arguments.configFile == "cfg/a.properties");
    CHECK(result.arguments.outputFolder == "out/run/"); // trailing '/' added, as in Java
    CHECK(result.arguments.dev);
}

// Java only appends '/' when it is missing, so it must not become "out/run//".
TEST_CASE("an output folder that already ends with '/' is kept as is", "[phase1][cli]") {
    const auto result = parseArgs({ "-outputFolder", "out/run/" });
    REQUIRE(result.ok);
    CHECK(result.arguments.outputFolder == "out/run/");
}

// Note: a Catch2 test name must not start with '-' (CTest passes the name to the test runner,
// which would read it as an option), hence "help option" rather than "-help".
TEST_CASE("help option is recognised alongside other options", "[phase1][cli]") {
    const auto result = parseArgs({ "-dev", "-help" });
    REQUIRE(result.ok);
    CHECK(result.arguments.help);
}

// The error messages are those of Apache commons-cli 1.4, which the Java model uses. They were
// checked by running the Java model with the same bad arguments.
TEST_CASE("errors use the same messages as commons-cli", "[phase1][cli]") {
    SECTION("unknown option") {
        const auto result = parseArgs({ "-bogus" });
        CHECK_FALSE(result.ok);
        CHECK(result.error == "Unrecognized option: -bogus");
    }
    SECTION("double-dash form is not accepted, as in Java") {
        // Java defines the options as single-dash names, so "--help" is unknown there too.
        const auto result = parseArgs({ "--help" });
        CHECK_FALSE(result.ok);
        CHECK(result.error == "Unrecognized option: --help");
    }
    SECTION("-option=value form is not accepted, as in Java") {
        // Only "-configFile value" (two separate arguments) works in Java.
        const auto result = parseArgs({ "-configFile=a.properties" });
        CHECK_FALSE(result.ok);
        CHECK(result.error == "Unrecognized option: -configFile=a.properties");
    }
    SECTION("missing value at the end") {
        const auto result = parseArgs({ "-configFile" });
        CHECK_FALSE(result.ok);
        CHECK(result.error == "Missing argument for option: configFile"); // name without the '-'
    }
    SECTION("missing value followed by another option") {
        // A known option is never taken as the value of the previous option.
        const auto result = parseArgs({ "-outputFolder", "-dev" });
        CHECK_FALSE(result.ok);
        CHECK(result.error == "Missing argument for option: outputFolder");
    }
}

// Unusual inputs, handled the way commons-cli handles them so both programs agree.
TEST_CASE("argument edge cases follow commons-cli", "[phase1][cli]") {
    SECTION("a value starting with '-' that is not an option is taken as the value") {
        const auto result = parseArgs({ "-configFile", "-weird.properties" });
        REQUIRE(result.ok);
        CHECK(result.arguments.configFile == "-weird.properties");
    }
    SECTION("the first value wins when an option is repeated") {
        // commons-cli's getOptionValue() returns the first value given.
        const auto result = parseArgs({ "-configFile", "first", "-configFile", "second" });
        REQUIRE(result.ok);
        CHECK(result.arguments.configFile == "first");
    }
    SECTION("positional arguments are ignored") {
        // Arguments that are not options are collected by commons-cli but never used by the model.
        const auto result = parseArgs({ "stray", "-dev" });
        REQUIRE(result.ok);
        CHECK(result.arguments.dev);
    }
}

// Java names the default output folder with Instant.now().toString(). The C++ prints the same UTC
// time with std::format, always to the microsecond (Java prints 0, 3, 6 or 9 digits).
TEST_CASE("default output folder is the UTC time to the microsecond", "[phase1][cli]") {
    const auto tenTen = 10h + 10min; // time of day 10:10:00 on kTestDay

    CHECK(defaultOutputFolder(utc(kUnixEpoch, 0s)) == "Results/1970-01-01T00-00-00.000000Z/");
    CHECK(defaultOutputFolder(utc(kTestDay, tenTen + 123ms)) == "Results/2026-12-16T10-10-00.123000Z/");
    CHECK(defaultOutputFolder(utc(kTestDay, tenTen + 123456us)) == "Results/2026-12-16T10-10-00.123456Z/");
    // last millisecond of a leap day
    CHECK(defaultOutputFolder(utc(kLeapDay, 23h + 59min + 59s + 999ms)) == "Results/2024-02-29T23-59-59.999000Z/");
    // leading zeros of the fraction are kept
    CHECK(defaultOutputFolder(utc(kTestDay, tenTen + 7us)) == "Results/2026-12-16T10-10-00.000007Z/");
}
