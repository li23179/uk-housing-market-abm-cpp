// The output number format (src/collectors/output_format) against java.util.Formatter, from the
// Java dump format/format.csv (reference.FormatReferenceDump), and by hand for the cases that
// show how Java differs from std::format.

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <limits>
#include <map>
#include <string>

#include "collectors/output_format.hpp"
#include "support/reference_data.hpp"

using namespace housing::collectors;
using namespace housing::test;

TEST_CASE("numbers are written as Java's Formatter writes them", "[phase6][collectors][java-reference]") {
    const auto rows = readReference("format/format.csv");
    MismatchLog log;
    std::map<std::string, std::size_t> perSpec;
    for (const ReferenceRow& row : rows) {
        const auto parts = parseCase(row.caseName);
        const std::string spec = field(parts, "spec");
        const double x = doubleFromBits(field(parts, "x"));
        std::string actual;
        if (spec == "%.2f") {
            actual = formatFixed(x, 2);
        } else if (spec == "%.4f") {
            actual = formatFixed(x, 4);
        } else if (spec == "%.6f") {
            actual = formatFixed(x, 6);
        } else if (spec == "%.4e") {
            actual = formatScientific(x, 4);
        } else {
            FAIL("unknown spec " << spec);
        }
        log.check(row, actual == row.bits, actual);
        ++perSpec[spec];
    }
    INFO(log.summary());
    CHECK(log.failures() == 0);
    // Every conversion, on every number
    CHECK(perSpec.size() == 4);
    for (const auto& [spec, n] : perSpec) {
        INFO(spec);
        CHECK(n > 10000);
    }
}

TEST_CASE("Java rounds the shortest decimal half up, and names non-finite numbers", "[phase6][collectors]") {
    // The double nearest 1.005 is 1.00499999999999989...: std::format gives 1.00, Java 1.01
    CHECK(formatFixed(1.005, 2) == "1.01");
    CHECK(formatFixed(2.675, 2) == "2.68");
    CHECK(formatFixed(0.125, 2) == "0.13");  // exactly half: up, not to even
    CHECK(formatFixed(9.995, 2) == "10.00");
    CHECK(formatFixed(0.006, 2) == "0.01");
    CHECK(formatFixed(0.004, 2) == "0.00");
    CHECK(formatFixed(-0.0, 2) == "-0.00");
    CHECK(formatFixed(-0.001, 2) == "-0.00");
    CHECK(formatFixed(123456.785, 2) == "123456.79");
    CHECK(formatFixed(1e17, 2) == "100000000000000000.00");
    CHECK(formatFixed(0.5, 0) == "1");
    CHECK(formatScientific(123456.785, 4) == "1.2346e+05");
    CHECK(formatScientific(9.99995e5, 4) == "1.0000e+06");
    CHECK(formatScientific(-0.019701, 4) == "-1.9701e-02");
    CHECK(formatScientific(0.0, 4) == "0.0000e+00");
    CHECK(formatScientific(1e300, 4) == "1.0000e+300");
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    CHECK(formatFixed(nan, 2) == "NaN");
    CHECK(formatFixed(inf, 4) == "Infinity");
    CHECK(formatFixed(-inf, 4) == "-Infinity");
    CHECK(formatScientific(nan, 4) == "NaN");
}

TEST_CASE("fields are separated as in Java's format strings", "[phase6][collectors]") {
    FieldWriter line;
    line.integer(984).fixed(0.5, 2).scientific(-0.02, 4).boolean(true).boolean(false).text("-1; -1");
    CHECK(line.str() == "984; 0.50; -2.0000e-02; true; false; -1; -1");
}
