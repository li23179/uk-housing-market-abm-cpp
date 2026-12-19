// Config loading against the Java dump config/config_values.csv: every field, derived parameter
// and constant of every config in input-data-versions/. Plus unit tests of the .properties reader,
// the number parsing and the strict handling of bad config files.

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <variant>

#include "config/config.hpp"
#include "config/properties.hpp"
#include "support/reference_data.hpp"
#include "utilities/parse_number.hpp"

using housing::config::Config;
using housing::config::Properties;
using housing::utilities::parseDouble;
using housing::utilities::parseInt32;
using namespace housing::test;

namespace {

std::string hexOfUtf8(const std::string& s) {
    static constexpr char kDigits[] = "0123456789abcdef";
    std::string out;
    for (const unsigned char c : s) {
        out.push_back(kDigits[c >> 4]);
        out.push_back(kDigits[c & 0xF]);
    }
    return out;
}

std::string readFile(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

/// The text of the v4.26 config with the line for `key` replaced by `line` (appended if absent).
std::string v426With(const std::string& key, const std::string& line) {
    std::string text = readFile(repoRoot() / "input-data-versions/v4.26/config.properties");
    const std::regex existing("(^|\n)" + key + "[ \t=:][^\n]*");
    if (std::regex_search(text, existing)) return std::regex_replace(text, existing, "$1" + line);
    return text + "\n" + line + "\n";
}

/// The error message from loading `text`, or "" if it loads.
std::string loadError(const std::string& text) {
    try {
        (void)Config::parse(text, "test");
    } catch (const std::runtime_error& e) {
        return e.what();
    }
    return "";
}

bool mentions(const std::string& message, const std::string& what) { return message.find(what) != std::string::npos; }

}  // namespace

TEST_CASE("Config values match Java for every config version", "[phase2][config][java-reference]") {
    std::map<std::string, Config> configs;
    std::map<std::string, std::set<std::string>> fieldsSeen;
    MismatchLog log;
    for (const ReferenceRow& row : readReference("config/config_values.csv")) {
        const auto parts = parseCase(row.caseName);
        const std::string path = field(parts, "config");
        const std::string name = field(parts, "field");
        auto it = configs.find(path);
        if (it == configs.end()) it = configs.emplace(path, Config::load(repoRoot() / path)).first;
        fieldsSeen[path].insert(name);

        const housing::config::FieldValue value = it->second.fieldValue(name);
        if (row.type == "int") {
            const auto* v = std::get_if<std::int32_t>(&value);
            log.check(row, v != nullptr && *v == intFromBits(row.bits), v ? std::to_string(*v) : "not an int");
        } else if (row.type == "double") {
            const auto* v = std::get_if<double>(&value);
            if (v == nullptr) {
                log.check(row, false, "not a double");
            } else if (name.rfind("derived.", 0) == 0) {
                log.checkClose(row, *v, 1e-13);  // computed with pow/exp: maths libraries may differ
            } else {
                log.checkDouble(row, *v);  // decimal to double is correctly rounded in both languages
            }
        } else if (row.type == "boolean") {
            const auto* v = std::get_if<bool>(&value);
            log.check(row, v != nullptr && *v == (row.bits == "1"), v ? (*v ? "true" : "false") : "not a boolean");
        } else if (row.type == "string") {
            const auto* v = std::get_if<std::string>(&value);
            log.check(row, v != nullptr && hexOfUtf8(*v) == row.bits, v ? hexOfUtf8(*v) : "not a string");
        } else {
            FAIL("unknown type " << row.type);
        }
    }
    INFO(log.summary());
    CHECK(configs.size() == 54);
    CHECK(log.checked() == 54U * 122U);  // every row of the dump
    REQUIRE(log.failures() == 0);

    // Every field Java has is one C++ has, and the other way round
    const auto names = Config::fieldNames();
    for (const auto& [path, seen] : fieldsSeen) {
        INFO(path);
        CHECK(seen.size() == names.size() + 9 + 2);  // fields + derived + constants
        for (const auto name : names) CHECK(seen.count(std::string(name)) == 1);
    }
}

TEST_CASE("Config refuses bad, missing and unknown parameters, naming all of them", "[phase2][config]") {
    CHECK(loadError(v426With("SEED", "SEED = 1")).empty());
    CHECK(loadError(v426With("SEED", "SEED = 7  ")).empty());  // values are trimmed

    CHECK(mentions(loadError(v426With("SEED", "SEED = 3.0")), "SEED"));
    CHECK(mentions(loadError(v426With("N_STEPS", "N_STEPS = 2147483648")), "N_STEPS"));
    CHECK(mentions(loadError(v426With("BUY_SCALE", "BUY_SCALE = 1,5")), "BUY_SCALE"));
    CHECK(mentions(loadError(v426With("recordAge", "recordAge = True")), "recordAge"));
    CHECK(mentions(loadError(v426With("BUY_MU", "")), "missing parameter BUY_MU"));
    CHECK(mentions(loadError(v426With("NOT_A_FIELD", "NOT_A_FIELD = 1")), "unknown parameter NOT_A_FIELD"));

    // Several problems are reported together
    const std::string both = loadError(v426With("SEED", "SEED = x") + "\nOTHER = 2\n");
    CHECK(mentions(both, "SEED"));
    CHECK(mentions(both, "OTHER"));

    // The three optional booleans may be left out
    std::string text = v426With("recordTotalDebt", "");
    text = std::regex_replace(text, std::regex("(^|\n)record(HousingStatus|Consumption)[^\n]*"), "$1");
    CHECK(loadError(text).empty());

    CHECK_THROWS_AS(Config::load("/no/such/config.properties"), std::runtime_error);
    const Config good = Config::load(repoRoot() / "input-data-versions/v4.26/config.properties");
    CHECK_THROWS_AS(good.fieldValue("NOT_A_FIELD"), std::out_of_range);
    CHECK_FALSE(mentions(good.DATA_TAX_RATES, "\""));  // quotes removed
}

TEST_CASE("Properties reads the .properties format", "[phase2][config][properties]") {
    const Properties p = Properties::parse(
            "# comment\n"
            "! also a comment\n"
            "   a=1\n"
            "b:2\n"
            "c 3\n"
            "d\t4\n"
            "e = 5  \n"
            "f = :6\n"
            "g = one \\\n"
            "      two\n"
            "h\\ i = 7\n"
            "j = \\u0041\\tx\\z\n"
            "k = first\n"
            "k = second\n"
            "empty\n"
            "crlf = x\r\n"
            "last = no newline");
    const auto value = [&](const std::string& key) {
        const std::string* v = p.get(key);
        return v ? *v : std::string("<missing>");
    };
    CHECK(value("a") == "1");
    CHECK(value("b") == "2");
    CHECK(value("c") == "3");
    CHECK(value("d") == "4");
    CHECK(value("e") == "5");   // trimmed
    CHECK(value("f") == ":6");  // only one separator is skipped
    CHECK(value("g") == "one two");
    CHECK(value("h i") == "7");
    CHECK(value("j") == "A\txz");
    CHECK(value("k") == "second");
    CHECK(value("empty").empty());
    CHECK(value("crlf") == "x");
    CHECK(value("last") == "no newline");
    CHECK(p.get("# comment") == nullptr);
    CHECK(p.entries().size() == 13);
    CHECK_THROWS_AS(Properties::parse("x = \\u12G4\n"), std::invalid_argument);
    CHECK_THROWS_AS(Properties::parse("x = \\u12"), std::invalid_argument);
}

TEST_CASE("parseInt32 accepts integers only", "[phase2][config][number-parsing]") {
    CHECK(parseInt32("0") == 0);
    CHECK(parseInt32("-0") == 0);
    CHECK(parseInt32("+0300") == 300);
    CHECK(parseInt32(" 42\t") == 42);
    CHECK(parseInt32("2147483647") == 2147483647);
    CHECK(parseInt32("-2147483648") == INT32_MIN);
    for (const char* bad : {"", "+", "-", "+-1", "2147483648", "-2147483649", "1.0", "0x10", "1e3", "1 2", "abc"}) {
        INFO("input '" << bad << "'");
        CHECK_THROWS_AS(parseInt32(bad), std::invalid_argument);
    }
}

TEST_CASE("parseDouble accepts numbers only", "[phase2][config][number-parsing]") {
    CHECK(parseDouble("1") == 1.0);
    CHECK(parseDouble("  +2.5e1\t") == 25.0);
    CHECK(parseDouble(".5") == 0.5);
    CHECK(parseDouble("5.") == 5.0);
    CHECK(std::signbit(parseDouble("-0.0")));
    CHECK(parseDouble("0x1.8p1") == 3.0);
    CHECK(parseDouble("1e-400") == 0.0);
    CHECK(std::isinf(parseDouble("1e400")));
    CHECK(std::isinf(parseDouble("-Infinity")));
    CHECK(std::isnan(parseDouble("NaN")));
    CHECK(parseDouble("4.9e-324") == 4.9e-324);
    CHECK(parseDouble("0.1000000000000000055511151231257827021181583404541015625") == 0.1);
    for (const char* bad : {"", "  ", "abc", "1,5", "1.2.3", ".", "e5", "1e", "1.5d", "--1", "1 2"}) {
        INFO("input '" << bad << "'");
        CHECK_THROWS_AS(parseDouble(bad), std::invalid_argument);
    }
}
