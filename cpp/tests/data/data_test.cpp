// The data loaders (src/data) against the Java dumps data/<version>.csv, made by
// DataReferenceDump from the same config and input files. Plus unit tests of the strict handling
// of malformed input files.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>

#include "config/config.hpp"
#include "data/demographics.hpp"
#include "data/employment_income.hpp"
#include "data/government.hpp"
#include "data/house_sale_market.hpp"
#include "data/wealth.hpp"
#include "support/reference_data.hpp"
#include "utilities/csv.hpp"

using housing::config::Config;
using namespace housing::data;
using namespace housing::test;

namespace {

/// The config of an input-data version with its "src/main/resources/..." paths pointed at the
/// version's own folder, as DataReferenceDump and run-java.sh do.
Config versionConfig(const std::string& version) {
    const std::filesystem::path dir = repoRoot() / "input-data-versions" / version;
    std::string text = housing::utilities::readTextFile(dir / "config.properties", "config");
    const std::string from = "\"src/main/resources/";
    const std::string to = "\"" + dir.generic_string() + "/";
    for (std::size_t pos = text.find(from); pos != std::string::npos; pos = text.find(from, pos + to.size())) {
        text.replace(pos, from.size(), to);
    }
    return Config::parse(text, version);
}

/// Largest relative difference seen per function, reported with the test so the tolerances can
/// be judged against what is actually observed.
class Differences {
public:
    void add(const std::string& fn, double expected, double actual) {
        if (expected == actual) return;
        const double d = std::fabs(expected - actual) / std::fabs(expected);
        double& worst = worst_[fn];
        worst = std::max(worst, d);
    }
    [[nodiscard]] std::string summary() const {
        std::ostringstream text;
        text << "largest relative differences from Java:";
        if (worst_.empty()) text << " none (all identical)";
        for (const auto& [fn, d] : worst_) text << " " << fn << "=" << d;
        return text.str();
    }

private:
    std::map<std::string, double> worst_;
};

/// Tolerances. Values read from files must be identical.
///  * kComputed (relative): densities are a few multiplications and a sum, so only the last bits
///    may differ (the compiler may fuse a*b + c into one rounding where Java rounds twice).
///    Largest seen: 6.5e-14.
///  * kIntegrated (relative): incomes and wealth go through Pdf's inverse CDF, a 262,144-step
///    integration that accumulates those last-bit differences, then exp(). Largest seen: 3.8e-13.
///  * kSolverAbsolute: Java's reference prices come from commons-math's inverse-CDF solver, which
///    stops at an absolute accuracy of 1e-9 (LogNormalDistribution's default); Boost.Math is
///    accurate to the last bit. Largest seen: 1.3e-9 on a rent of about 600.
constexpr double kComputed = 1e-13;
constexpr double kIntegrated = 1e-11;
constexpr double kSolverAbsolute = 1e-8;

}  // namespace

TEST_CASE("data loaders match Java for v0, v4.0 and v4.26", "[data][java-reference]") {
    Differences differences;
    std::size_t total = 0;
    for (const std::string version : {"v0", "v4.0", "v4.26"}) {
        INFO("version " << version);
        const Config config = versionConfig(version);
        const Demographics demographics(config);
        const EmploymentIncome income(config);
        const Wealth wealth(config);
        const Government government(config);
        const HouseSaleMarket prices(config);

        MismatchLog log;
        std::map<std::string, std::size_t> rows;
        for (const ReferenceRow& row : readReference("data/" + version + ".csv")) {
            const auto parts = parseCase(row.caseName);
            const std::string fn = field(parts, "fn");
            ++rows[fn];
            const auto index = static_cast<std::int32_t>(row.index);

            if (fn == "demographics.minimum") {
                log.checkDouble(row, demographics.getMonthlyAgeDistributionMinimum());
            } else if (fn == "demographics.binWidth") {
                log.checkDouble(row, demographics.getMonthlyAgeDistributionBinWidth());
            } else if (fn == "demographics.size") {
                log.checkInt(row, demographics.getMonthlyAgeDistributionSize());
            } else if (fn == "demographics.monthlyDensity") {
                const double v = demographics.monthlyAgeDistribution().get(index);
                differences.add(fn, doubleFromBits(row.bits), v);
                log.checkClose(row, v, kComputed);
            } else if (fn == "demographics.expectedHouseholds") {
                log.checkInt(row, demographics.getExpectedHouseholdsForAgeBand(index));
            } else if (fn == "income") {
                const double v = income.getAnnualGrossEmploymentIncome(doubleFromBits(field(parts, "age")),
                                                                       doubleFromBits(field(parts, "p")));
                differences.add(fn, doubleFromBits(row.bits), v);
                log.checkClose(row, v, kIntegrated);
            } else if (fn == "wealth") {
                const double in = doubleFromBits(field(parts, "income"));
                const double p = doubleFromBits(field(parts, "p"));
                if (row.type == "throws") {
                    bool threw = false;
                    try {
                        (void)wealth.getDesiredBankBalance(in, p);
                    } catch (const std::out_of_range&) {
                        threw = true;
                    }
                    log.check(row, threw, threw ? "throws" : "no exception");
                } else {
                    const double v = wealth.getDesiredBankBalance(in, p);
                    differences.add(fn, doubleFromBits(row.bits), v);
                    log.checkClose(row, v, kIntegrated);
                }
            } else if (fn == "tax.band.size") {
                log.checkInt(row, static_cast<std::int32_t>(government.tax.bands.size()));
            } else if (fn == "tax.band") {
                log.checkDouble(row, government.tax.bands.at(static_cast<std::size_t>(index)));
            } else if (fn == "tax.rate.size") {
                log.checkInt(row, static_cast<std::int32_t>(government.tax.rates.size()));
            } else if (fn == "tax.rate") {
                log.checkDouble(row, government.tax.rates.at(static_cast<std::size_t>(index)));
            } else if (fn == "ni.band.size") {
                log.checkInt(row, static_cast<std::int32_t>(government.nationalInsurance.bands.size()));
            } else if (fn == "ni.band") {
                log.checkDouble(row, government.nationalInsurance.bands.at(static_cast<std::size_t>(index)));
            } else if (fn == "ni.rate.size") {
                log.checkInt(row, static_cast<std::int32_t>(government.nationalInsurance.rates.size()));
            } else if (fn == "ni.rate") {
                log.checkDouble(row, government.nationalInsurance.rates.at(static_cast<std::size_t>(index)));
            } else if (fn == "referencePrice.size") {
                log.checkInt(row, static_cast<std::int32_t>(prices.getReferencePricePerQuality().size()));
            } else if (fn == "referencePrice.sale") {
                const double v = prices.getReferencePricePerQuality().at(static_cast<std::size_t>(index));
                differences.add(fn, doubleFromBits(row.bits), v);
                log.checkClose(row, v, 0.0, kSolverAbsolute);
            } else if (fn == "referencePrice.rent") {
                const double v = prices.getReferenceRentalPricePerQuality().at(static_cast<std::size_t>(index));
                differences.add(fn, doubleFromBits(row.bits), v);
                log.checkClose(row, v, 0.0, kSolverAbsolute);
            } else {
                FAIL("unknown case " << row.caseName);
            }
        }
        INFO(log.summary());
        CHECK(log.failures() == 0);
        // Every kind of row is present, so a dump that silently lost a section fails
        CHECK(rows.size() == 18);
        CHECK(rows["income"] == 401U * 20U);
        CHECK(rows["wealth"] == 801U * 20U);
        CHECK(rows["demographics.monthlyDensity"] + 1 == rows["demographics.expectedHouseholds"]);
        total += log.checked();
    }
    INFO(differences.summary());
    CHECK(total > 75000);
}

TEST_CASE("bands and rates files are read strictly", "[data]") {
    const auto dir = std::filesystem::temp_directory_path() / "housing-data-test";
    std::filesystem::create_directories(dir);
    const auto write = [&](const std::string& text) {
        const auto file = dir / "rates.csv";
        std::ofstream(file, std::ios::binary) << text;
        return file;
    };
    const BandsAndRates ok = Government::readBandsAndRates(write("# comment\n0, 0.20\r\n37700,0.4\n125140 ,0.45"));
    CHECK(ok.bands == std::vector<double>{0.0, 37700.0, 125140.0});
    CHECK(ok.rates == std::vector<double>{0.2, 0.4, 0.45});
    CHECK_THROWS_AS(Government::readBandsAndRates(write("0, 0.2\n\n1, 0.3\n")), std::runtime_error);  // empty line
    CHECK_THROWS_AS(Government::readBandsAndRates(write("0\n")), std::out_of_range);                     // no rate
    CHECK_THROWS_AS(Government::readBandsAndRates(write("0, x\n")), std::invalid_argument);              // not a number
    CHECK_THROWS_AS(Government::readBandsAndRates(dir / "missing.csv"), std::runtime_error);
    std::filesystem::remove_all(dir);
}

TEST_CASE("income and wealth files must have data after the header", "[data]") {
    const auto dir = std::filesystem::temp_directory_path() / "housing-data-test-2";
    std::filesystem::create_directories(dir);
    const auto file = dir / "joint.csv";
    std::ofstream(file, std::ios::binary) << "# a, b, c, d, p\n";
    CHECK_THROWS_AS(EmploymentIncome::loadGrossEmploymentIncomePdfGivenAge(file), std::runtime_error);
    CHECK_THROWS_AS(Wealth::loadLnWealthPdfGivenLnIncome(file), std::runtime_error);
    std::ofstream(file, std::ios::binary) << "# a, b, c, d, p\n15, 25, 8.0, 8.5\n";  // no probability
    CHECK_THROWS_AS(EmploymentIncome::loadGrossEmploymentIncomePdfGivenAge(file), std::out_of_range);
    std::filesystem::remove_all(dir);
}
