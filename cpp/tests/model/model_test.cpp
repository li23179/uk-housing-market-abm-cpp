// The main loop (src/model): Level 4 of VERIFICATION.md, the C++ model against itself, and the
// consistency of the world it steps. Phase 9 adds runs on several threads: the output must not
// depend on the number of threads. Agreement with Java is Level 3 (statistical, whole runs:
// scripts/python/cpp_port/run_seeds.py and stat_equivalence.py), not tested here.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "housing/contracts/house.hpp"
#include "housing/agents/household.hpp"
#include "collectors/recorder.hpp"
#include "model/model.hpp"
#include "support/agent_world.hpp"

using namespace housing;
using namespace housing::model;
namespace fs = std::filesystem;

namespace {

/// v4.26 with a small population, every output on and transactions written from the start.
config::Config smallConfig(std::int32_t steps, std::int32_t nSims = 1, std::int32_t seed = 7) {
    config::Config c = test::versionConfig("v4.26");
    c.TARGET_POPULATION = 2000;
    c.N_STEPS = steps;
    c.N_SIMS = nSims;
    c.SEED = seed;
    c.TIME_TO_START_RECORDING_TRANSACTIONS = 0;
    c.recordTransactions = true;
    c.recordNBidUpFrequency = true;
    c.recordCoreIndicators = true;
    c.recordQualityBandPrice = true;
    c.recordHouseholdID = true;
    c.recordEmploymentIncome = true;
    c.recordRentalIncome = true;
    c.recordBankBalance = true;
    c.recordHousingWealth = true;
    c.recordTotalDebt = true;
    c.recordNHousesOwned = true;
    c.recordHousingStatus = true;
    c.recordAge = true;
    c.recordConsumption = true;
    c.recordSavingRate = true;
    return c;
}

/// A fresh, empty folder under the system's temporary folder, removed by the destructor.
struct TempFolder {
    explicit TempFolder(const std::string& name) : path(fs::temp_directory_path() / ("housing-model-test-" + name)) {
        fs::remove_all(path);
        fs::create_directories(path);
    }
    ~TempFolder() { fs::remove_all(path); }
    TempFolder(const TempFolder&) = delete;
    TempFolder& operator=(const TempFolder&) = delete;
    [[nodiscard]] std::string prefix() const { return path.generic_string() + "/"; }
    fs::path path;
};

std::string readFile(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

std::set<std::string> fileNames(const fs::path& folder) {
    std::set<std::string> names;
    for (const auto& entry : fs::directory_iterator(folder)) names.insert(entry.path().filename().string());
    return names;
}

void runQuietly(const config::Config& config, const TempFolder& folder, std::int32_t threads = 1) {
    std::ostringstream progress;
    runModel(config, folder.prefix(), progress, threads);
}

/// The n-th line (from 0) of a core indicator file, which has one line per run and no header.
std::string line(const std::string& text, std::size_t n) {
    std::istringstream in(text);
    std::string l;
    for (std::size_t i = 0; i <= n; ++i) std::getline(in, l);
    return l;
}

}  // namespace

TEST_CASE("Level 4: the same config and seed give identical output files", "[phase7][model]") {
    // Past month 1008, so micro data (sampled from month 996, every 12 months) are written too
    const config::Config config = smallConfig(1010);
    TempFolder first("repeat-1");
    TempFolder second("repeat-2");
    runQuietly(config, first);
    runQuietly(config, second);

    const std::set<std::string> names = fileNames(first.path);
    CHECK(names == fileNames(second.path));
    // Output, QualityBandPrice, 2 transaction files, NBidUpFrequency, 11 micro data files and 15
    // core indicator files
    CHECK(names.size() == 1 + 1 + 2 + 1 + 11 + 15);
    for (const std::string& name : names) {
        INFO("file " << name);
        const std::string a = readFile(first.path / name);
        CHECK(!a.empty());
        CHECK(a == readFile(second.path / name));
    }
    // Every month was written: one row per month after the header (rows start with a line break,
    // as Java's), and two bid-up rows per month (the sale market's, then the rental market's)
    const auto rows = [&first](const std::string& name) {
        const std::string text = readFile(first.path / name);
        return std::count(text.begin(), text.end(), '\n');
    };
    CHECK(rows("Output-run1.csv") == config.N_STEPS + 1);
    CHECK(rows("NBidUpFrequency-run1.csv") == 2 * (config.N_STEPS + 1));
    // Something happened: sales were written, one row per transaction
    CHECK(rows("SaleTransactions-run1.csv") > 1000);
}

TEST_CASE("Level 4: runs in one process equal separate processes with the runs' seeds", "[phase7][model]") {
    // N_SIMS = 3 from seed 7 (Java's simulationSeed: runs 1, 2, 3 use seeds 7, 8, 9)
    constexpr std::int32_t kSteps = 300;
    TempFolder multi("isolation-multi");
    runQuietly(smallConfig(kSteps, 3, 7), multi);

    for (std::int32_t n = 1; n <= 3; ++n) {
        INFO("run " << n);
        TempFolder single("isolation-" + std::to_string(n));
        runQuietly(smallConfig(kSteps, 1, 7 + n - 1), single);
        for (const std::string& file : fileNames(single.path)) {
            INFO("file " << file);
            const std::string ours = readFile(single.path / file);
            if (file.starts_with("coreIndicator-")) {
                // One line per run in the multi-run file
                CHECK(line(readFile(multi.path / file), static_cast<std::size_t>(n - 1)) == ours);
            } else {
                // The single run's file is named run1; the multi-run one runN
                std::string multiName = file;
                multiName.replace(multiName.find("-run1."), 6, "-run" + std::to_string(n) + ".");
                REQUIRE(fs::exists(multi.path / multiName));
                CHECK(readFile(multi.path / multiName) == ours);
            }
        }
    }
    CHECK(simulationSeed(7, 1) == 7);
    CHECK(simulationSeed(7, 3) == 9);
}

TEST_CASE("every month leaves a consistent world: owners, residents, records and the population", "[phase7][model]") {
    const config::Config config = smallConfig(400);
    TempFolder folder("consistency");
    const ModelData data(config);
    Simulation run(config, data, folder.prefix(), 1, 11);

    std::size_t failures = 0;
    std::string first;
    const auto check = [&](bool ok, std::int32_t t, const std::string& what) {
        if (ok) return;
        if (failures++ == 0) first = "month " + std::to_string(t) + ": " + what;
    };
    for (std::int32_t t = 0; t <= config.N_STEPS; ++t) {
        run.step(t);
        const auto& houses = run.construction().houses();
        check(static_cast<std::int32_t>(houses.size()) == run.construction().getHousingStock(), t, "housing stock");
        std::int32_t onSale = 0;
        std::int32_t onRent = 0;
        for (const auto& house : houses) {
            const auto* owner = dynamic_cast<const Household*>(house->owner);
            check(house->owner != nullptr, t, "house " + std::to_string(house->id) + " without an owner");
            if (owner != nullptr) {
                check(owner->getHousePayments().contains(house.get()), t,
                      "house " + std::to_string(house->id) + " missing from its owner's houses");
            }
            if (house->resident != nullptr) {
                check(house->resident->getHome() == house.get(), t,
                      "resident of house " + std::to_string(house->id) + " lives elsewhere");
            }
            if (house->isOnMarket()) ++onSale;
            if (house->isOnRentalMarket()) {
                ++onRent;
                check(house->resident == nullptr, t, "occupied house " + std::to_string(house->id) + " for rent");
            }
        }
        check(onSale == run.saleMarket().getnHousesOnMarket(), t, "houses for sale against the sale market's offers");
        check(onRent == run.rentalMarket().getnHousesOnMarket(), t, "houses for rent against the rental market's offers");
        for (const auto& household : run.households()) {
            if (House* home = household->getHome()) {
                check(home->resident == household.get(), t, "a household's home has another resident");
                check(household->getHousePayments().contains(home), t, "a household's home without an agreement");
            }
            for (const auto& [house, payment] : household->getHousePayments()) {
                check(house->owner == household.get() || house == household->getHome(), t,
                      "a household pays for a house it neither owns nor lives in");
            }
        }
    }
    INFO(first);
    CHECK(failures == 0);
    // The population settles near its target, every house is owned, and the markets trade
    const auto population = static_cast<double>(run.households().size());
    CHECK(population > 0.95 * config.TARGET_POPULATION);
    CHECK(population < 1.05 * config.TARGET_POPULATION);
    CHECK(run.housingMarketStats().getnSales() > 0);
    CHECK(run.rentalMarketStats().getnSales() > 0);
    CHECK(run.creditSupply().getnStockMortgages() > 0);
}

// ---------------------------------------------------------------------------------------------
// Phase 9: runs on several threads (Level 4, thread-count invariance)
// ---------------------------------------------------------------------------------------------

TEST_CASE("Level 4: the output files do not depend on the number of threads", "[phase9][model]") {
    // 4 runs with every output on; 1 thread is the reference, 7 is more threads than runs
    config::Config config = smallConfig(200, 4, 21);
    config.TARGET_POPULATION = 1000;
    TempFolder reference("threads-1");
    runQuietly(config, reference, 1);
    const std::set<std::string> names = fileNames(reference.path);
    // Per run: Output, QualityBandPrice, 2 transaction files, NBidUpFrequency and 11 micro data
    // files (opened, but empty before month 996); and 15 core indicator files with a line per run
    REQUIRE(names.size() == 4 * 16 + 15);
    std::set<std::string> distinctRuns;
    for (std::int32_t n = 1; n <= 4; ++n) distinctRuns.insert(readFile(reference.path / ("Output-run" + std::to_string(n) + ".csv")));
    CHECK(distinctRuns.size() == 4);  // the runs differ, so a run written under another's name is caught

    for (const std::int32_t threads : {2, 4, 7}) {
        INFO(threads << " threads");
        TempFolder parallel("threads-" + std::to_string(threads));
        runQuietly(config, parallel, threads);
        CHECK(fileNames(parallel.path) == names);
        for (const std::string& name : names) {
            INFO("file " << name);
            CHECK(readFile(parallel.path / name) == readFile(reference.path / name));
        }
    }
}

TEST_CASE("Level 4: progress lines are the same at any number of threads, apart from their order", "[phase9][model]") {
    config::Config config = smallConfig(200, 3, 5);
    config.TARGET_POPULATION = 500;
    const auto progressLines = [&config](std::int32_t threads) {
        TempFolder folder("progress-" + std::to_string(threads));
        std::ostringstream progress;
        runModel(config, folder.prefix(), progress, threads);
        std::istringstream in(progress.str());
        std::vector<std::string> lines;
        for (std::string l; std::getline(in, l);) lines.push_back(l);
        return lines;
    };
    const std::vector<std::string> sequential = progressLines(1);
    CHECK(sequential.front() == "Simulation: 1, time: 0");
    CHECK(sequential.size() == 3 * 3);  // months 0, 100 and 200 of each run
    std::vector<std::string> parallel = progressLines(3);
    // Whole lines only: lines written by different threads are never mixed
    std::ranges::sort(parallel);
    std::vector<std::string> sorted = sequential;
    std::ranges::sort(sorted);
    CHECK(parallel == sorted);
}

TEST_CASE("core indicator lines are written in run order, whatever order the runs end in", "[phase9][collectors]") {
    config::Config config = test::versionConfig("v4.26");
    config.recordCoreIndicators = true;
    const auto lines = [](const std::string& tag) {
        collectors::CoreIndicatorFiles::RunLines l;
        for (std::size_t i = 0; i < l.size(); ++i) l[i] = tag + "-" + std::to_string(i);
        return l;
    };
    TempFolder inOrder("core-in-order");
    TempFolder reversed("core-reversed");
    {
        collectors::CoreIndicatorFiles files(config, inOrder.prefix());
        for (std::int32_t n = 1; n <= 3; ++n) files.addRun(n, lines("r" + std::to_string(n)));
        files.finish();
    }
    {
        collectors::CoreIndicatorFiles files(config, reversed.prefix());
        for (std::int32_t n = 3; n >= 1; --n) files.addRun(n, lines("r" + std::to_string(n)));
        files.finish();
    }
    // A line per run, runs in order, no line break after the last (as Java's)
    CHECK(readFile(inOrder.path / "coreIndicator-ooLTV.csv") == "r1-0\nr2-0\nr3-0");
    CHECK(readFile(inOrder.path / "coreIndicator-interestRateSpread.csv") == "r1-14\nr2-14\nr3-14");
    for (const std::string& name : fileNames(inOrder.path)) {
        INFO("file " << name);
        CHECK(readFile(reversed.path / name) == readFile(inOrder.path / name));
    }

    TempFolder broken("core-broken");
    collectors::CoreIndicatorFiles files(config, broken.prefix());
    files.addRun(2, lines("r2"));
    CHECK_THROWS_AS(files.addRun(2, lines("again")), std::logic_error);  // a run given twice
    CHECK_THROWS_AS(files.finish(), std::logic_error);                    // run 1 never came
}

TEST_CASE("a failing run's error reaches the caller, at any number of threads", "[phase9][model]") {
    config::Config config = smallConfig(50, 4);
    config.TARGET_POPULATION = 200;
    // An output folder that does not exist: opening each run's files fails, inside the run (no
    // core indicator files, which are opened before the runs start)
    config.recordCoreIndicators = false;
    const std::string missing = (fs::temp_directory_path() / "housing-model-test-no-such-folder" / "x").generic_string() + "/";
    fs::remove_all(fs::temp_directory_path() / "housing-model-test-no-such-folder");
    for (const std::int32_t threads : {1, 3}) {
        INFO(threads << " threads");
        std::ostringstream progress;
        CHECK_THROWS(runModel(config, missing, progress, threads));
    }
    std::ostringstream progress;
    TempFolder folder("bad-threads");
    CHECK_THROWS_AS(runModel(config, folder.prefix(), progress, 0), std::invalid_argument);
}
