#include "model/model.hpp"

#include <algorithm>
#include <atomic>
#include <exception>
#include <mutex>
#include <ostream>
#include <stdexcept>
#include <thread>
#include <vector>

#include "housing/agents/household.hpp"

namespace housing::model {

ModelData::ModelData(const config::Config& config)
    : government(config), referencePrices(config), demographics(config), agents(config) {}

Simulation::Simulation(const config::Config& config, const ModelData& data, const std::string& outputFolder,
                       std::int32_t nRun, std::int64_t seed)
    : config_(config),
      rng_(static_cast<std::uint64_t>(seed)),
      government_(config, data.government),
      centralBank_(config),
      saleStats_(config, data.referencePrices, time_),
      rentalStats_(config, data.referencePrices, saleStats_, time_),
      yields_(saleStats_, rentalStats_),
      householdStats_(config, households_, saleStats_, time_),
      creditSupply_(config.TARGET_POPULATION, config.ROLLING_WINDOW_SIZE_FOR_CORE_INDICATORS),
      bank_(config, centralBank_, rentalStats_, creditSupply_),
      clearingDraws_(rng_),
      saleMarket_(config, recordIds_, yields_, time_, clearingDraws_, saleStats_),
      rentalMarket_(config, recordIds_, yields_, time_, clearingDraws_, rentalStats_),
      coreIndicators_(config, creditSupply_, householdStats_, saleStats_, bank_),
      env_{config,       data.agents,   rng_,       government_, centralBank_,    bank_,
           saleMarket_,  rentalMarket_, saleStats_, rentalStats_, householdStats_, time_},
      construction_(env_, households_),
      demographics_(env_, data.demographics, households_),
      transactionRecorder_(config, outputFolder, rentalStats_, time_),
      microDataRecorder_(config, outputFolder) {
    // Room for fluctuations of 20% over the target population, as Java
    households_.reserve(static_cast<std::size_t>(config.TARGET_POPULATION * 1.2));
    saleStats_.setTransactionRecorder(&transactionRecorder_);
    rentalStats_.setTransactionRecorder(&transactionRecorder_);
    householdStats_.setMicroDataRecorder(&microDataRecorder_);
    transactionRecorder_.openSingleRunFiles(nRun);
    microDataRecorder_.openSingleRunSingleVariableFiles(nRun);
}

void Simulation::step(std::int32_t t) {
    time_ = t;
    // Births and deaths, new houses, then every household's decisions (bids and offers)
    demographics_.step();
    construction_.step();
    for (const auto& household : households_) household->step();
    // Clear both markets, each between its statistics' records
    creditSupply_.preClearingResetCounters(t);
    clear(saleMarket_, saleStats_);
    clear(rentalMarket_, rentalStats_);
    // Statistics after both markets have cleared, then the bank's and the central bank's month
    householdStats_.record(construction_.getHousingStock());
    creditSupply_.postClearingRecord(bank_);
    bank_.step(static_cast<std::int32_t>(households_.size()));
    centralBank_.step(coreIndicators_);
}

void Simulation::clear(HousingMarket& market, collectors::HousingMarketStats& stats) {
    stats.preClearingRecord(market, time_);
    market.clearMarket();
    if (config_.recordNBidUpFrequency) transactionRecorder_.recordNBidUpFrequency(time_, market.getnBidUpFrequency());
    stats.postClearingRecord(market);
}

collectors::RunCollectors Simulation::collectors() const {
    return collectors::RunCollectors{householdStats_, saleStats_, rentalStats_, creditSupply_, coreIndicators_};
}

void Simulation::finishRun() {
    transactionRecorder_.finishRun();
    microDataRecorder_.finishRun();
}

void runModel(const config::Config& config, const std::string& outputFolder, std::ostream& progress,
              std::int32_t threads) {
    if (threads < 1) throw std::invalid_argument("the number of threads must be at least 1");
    const ModelData data(config);
    collectors::CoreIndicatorFiles coreIndicatorFiles(config, outputFolder);
    std::mutex progressMutex;
    std::atomic<std::int32_t> nextRun{1};
    std::atomic<bool> failed{false};
    std::mutex errorMutex;
    std::exception_ptr error;

    const auto run = [&](std::int32_t nRun) {
        collectors::Recorder recorder(config, outputFolder, coreIndicatorFiles);
        recorder.openSingleRunFiles(nRun);
        Simulation simulation(config, data, outputFolder, nRun, simulationSeed(config.SEED, nRun));
        for (std::int32_t t = 0; t <= config.N_STEPS; ++t) {
            if (failed.load()) return;  // another run failed: stop without finishing this one
            simulation.step(t);
            recorder.writeTimeStampResults(t, simulation.collectors());
            if (t % 100 == 0) {
                const std::scoped_lock lock(progressMutex);
                progress << "Simulation: " << nRun << ", time: " << t << '\n' << std::flush;
            }
        }
        recorder.finishRun();
        simulation.finishRun();
    };
    // Each worker takes the next run not yet taken, until none is left
    const auto worker = [&] {
        for (std::int32_t nRun = nextRun++; nRun <= config.N_SIMS && !failed.load(); nRun = nextRun++) {
            try {
                run(nRun);
            } catch (...) {
                const std::scoped_lock lock(errorMutex);
                if (!error) error = std::current_exception();
                failed = true;
            }
        }
    };

    const std::int32_t workers = std::min(threads, std::max(config.N_SIMS, 1));
    if (workers == 1) {
        worker();
    } else {
        std::vector<std::thread> pool;
        pool.reserve(static_cast<std::size_t>(workers));
        for (std::int32_t i = 0; i < workers; ++i) pool.emplace_back(worker);
        for (std::thread& thread : pool) thread.join();
    }
    if (error) std::rethrow_exception(error);
    coreIndicatorFiles.finish();
}

}  // namespace housing::model
