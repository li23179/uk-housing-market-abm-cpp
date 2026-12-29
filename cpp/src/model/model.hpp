#pragma once

/// @file
/// housing.Model: the main loop. Each run builds its own world (Simulation) and steps it month by
/// month. Unlike Java, which reuses one static world, runs share only read-only inputs and the
/// core indicator files, so they can run on separate threads. The generator is std::mt19937_64,
/// so results match Java statistically, not by seed.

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
#include "housing/agents/bank.hpp"
#include "housing/agents/central_bank.hpp"
#include "housing/agents/construction.hpp"
#include "housing/agents/demographics.hpp"
#include "housing/agents/environment.hpp"
#include "housing/agents/government.hpp"
#include "housing/markets/housing_market.hpp"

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

/// One run's world. Opens the run's output files; finishRun closes them. Agents hold references
/// into it, so it is neither copied nor moved.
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
    /// Clear one market between its statistics' records (and write its bid-up counts).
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

/// N_SIMS runs of months 0 to N_STEPS, output in outputFolder, progress lines every 100 months.
/// Up to `threads` runs at once; the files do not depend on the thread count (only the order of
/// progress lines does). If a run throws, the others stop and the first exception is rethrown.
void runModel(const config::Config& config, const std::string& outputFolder, std::ostream& progress,
              std::int32_t threads = 1);

}  // namespace housing::model
