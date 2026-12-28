#pragma once

/// @file
/// housing.Model: the main loop. A run builds its world (agents, markets, collectors and the
/// run's output files), then steps it month by month, writing each month's results.
///
/// Differences from Java, by design:
///   * Java keeps one world in static fields of Model, reuses it for every run and resets it with
///     Model.init(). Here each run builds its own world (Simulation), and nothing is shared
///     between runs except read-only input data (ModelData) and the files that hold every run
///     (Recorder). Runs are therefore independent of each other, and can run on separate threads
///     (phase 9).
///   * The generator is std::mt19937_64 seeded with the run's seed (Java: commons-math's
///     MersenneTwister), so the same seed gives other numbers than Java's; results are compared
///     with Java's statistically (VERIFICATION.md, Level 3).
///   * The markets do not know the transaction recorder: the run writes each clearing's bid-up
///     counts after clearMarket (Java's markets write them at the end of clearMarket).

#include <cstdint>
#include <iosfwd>
#include <random>
#include <string>

#include "collectors/core_indicators.hpp"
#include "collectors/credit_supply.hpp"
#include "collectors/household_stats.hpp"
#include "collectors/housing_market_stats.hpp"
#include "collectors/micro_data_recorder.hpp"
#include "collectors/recorder.hpp"
#include "collectors/transaction_recorder.hpp"
#include "config/config.hpp"
#include "data/demographics.hpp"
#include "data/government.hpp"
#include "data/house_sale_market.hpp"
#include "housing/bank.hpp"
#include "housing/central_bank.hpp"
#include "housing/construction.hpp"
#include "housing/demographics.hpp"
#include "housing/environment.hpp"
#include "housing/government.hpp"
#include "housing/housing_market.hpp"

namespace housing::model {

/// Input data read from the config's files, once for all runs. Read-only during runs.
struct ModelData {
    /// Read every input file the config names.
    explicit ModelData(const config::Config& config);

    data::Government government;          ///< tax and national insurance bands
    data::HouseSaleMarket referencePrices;  ///< reference prices and rents per quality band
    data::Demographics demographics;      ///< age distribution and expected households per age band
    AgentData agents;                     ///< distributions the households draw from
};

/// The seed of run nRun (counted from 1), as Java's Model.simulationSeed: SEED, SEED + 1, ...
[[nodiscard]] constexpr std::int64_t simulationSeed(std::int32_t baseSeed, std::int32_t nRun) noexcept {
    return static_cast<std::int64_t>(baseSeed) + nRun - 1;
}

/// One run's world: what Java's Model holds between two calls of Model.init(). Construction
/// opens the run's own output files (transactions, bid-up counts, micro data); finishRun closes
/// them. Agents hold references into it, so it is neither copied nor moved.
class Simulation {
public:
    /// Build run nRun's world with its generator seeded by `seed`, and open its own output files.
    Simulation(const config::Config& config, const ModelData& data, const std::string& outputFolder, std::int32_t nRun,
               std::int64_t seed);

    /// Not copyable: agents hold references into the world.
    Simulation(const Simulation&) = delete;
    Simulation& operator=(const Simulation&) = delete;

    /// One month (Java: Model.modelStep), at month t.
    void step(std::int32_t t);

    /// The collectors the Recorder writes each month.
    [[nodiscard]] collectors::RunCollectors collectors() const;

    /// Close the run's own output files.
    void finishRun();

    // Read-only views of the world, for tests and the recorder.

    /// The current month.
    [[nodiscard]] std::int32_t time() const noexcept { return time_; }
    /// The households alive.
    [[nodiscard]] const Population& households() const noexcept { return households_; }
    /// The construction sector (owns the housing stock).
    [[nodiscard]] const Construction& construction() const noexcept { return construction_; }
    /// Sale market statistics.
    [[nodiscard]] const collectors::HousingMarketStats& housingMarketStats() const noexcept { return saleStats_; }
    /// Rental market statistics.
    [[nodiscard]] const collectors::RentalMarketStats& rentalMarketStats() const noexcept { return rentalStats_; }
    /// Household statistics.
    [[nodiscard]] const collectors::HouseholdStats& householdStats() const noexcept { return householdStats_; }
    /// Credit statistics.
    [[nodiscard]] const collectors::CreditSupply& creditSupply() const noexcept { return creditSupply_; }
    /// The bank.
    [[nodiscard]] const Bank& bank() const noexcept { return bank_; }
    /// The sale market.
    [[nodiscard]] const HouseSaleMarket& saleMarket() const noexcept { return saleMarket_; }
    /// The rental market.
    [[nodiscard]] const HouseRentalMarket& rentalMarket() const noexcept { return rentalMarket_; }

private:
    /// Clear one market: record bids and offers, clear, write the bid-up counts (if recorded),
    /// then record the results.
    void clear(HousingMarket& market, collectors::HousingMarketStats& stats);

    // Declaration order is construction order: each member is built from those above it.
    const config::Config& config_;
    std::int32_t time_ = 0;
    std::mt19937_64 rng_;
    Government government_;
    CentralBank centralBank_;
    Population households_;
    collectors::HousingMarketStats saleStats_;
    collectors::RentalMarketStats rentalStats_;
    collectors::MarketStatsYields yields_;
    collectors::HouseholdStats householdStats_;
    collectors::CreditSupply creditSupply_;
    Bank bank_;
    RecordIdPool recordIds_;
    RandomClearingDraws clearingDraws_;
    HouseSaleMarket saleMarket_;
    HouseRentalMarket rentalMarket_;
    collectors::CoreIndicators coreIndicators_;
    Environment env_;
    Construction construction_;
    Demographics demographics_;
    collectors::TransactionRecorder transactionRecorder_;
    collectors::MicroDataRecorder microDataRecorder_;
};

/// Java's Model.main once the arguments are handled: config.N_SIMS runs of months 0 to
/// config.N_STEPS (inclusive, as Java), each with its output in outputFolder (a prefix of every
/// file name, ending with a separator). Progress lines ("Simulation: 1, time: 0", every 100
/// months) go to progress.
///
/// Up to `threads` runs (at least 1) run at the same time, each on its own thread; Java runs one
/// after the other. The output files do not depend on the number of threads: each run has its own
/// world and generator, and the core indicator files get their lines in run order. Only the order
/// of the progress lines does. If a run throws, the runs not yet started are not started, the
/// others stop at their next month, and the first exception is rethrown.
void runModel(const config::Config& config, const std::string& outputFolder, std::ostream& progress,
              std::int32_t threads = 1);

}  // namespace housing::model
