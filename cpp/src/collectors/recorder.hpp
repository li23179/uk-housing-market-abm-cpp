#pragma once

/// @file
/// collectors.Recorder: writes Output-run<n>.csv, QualityBandPrice-run<n>.csv and the core indicator
/// files (OUTPUTS.md). A run keeps its core indicator lines and CoreIndicatorFiles writes them in
/// run order, so the files do not depend on which run ends first. A file that cannot open throws.

#include <array>
#include <cstdint>
#include <fstream>
#include <map>
#include <mutex>
#include <string>

#include "config/config.hpp"

namespace housing::collectors {

class CoreIndicators;
class CreditSupply;
class HouseholdStats;
class HousingMarketStats;
class RentalMarketStats;

/// The collectors of one run, read when its results are written.
struct RunCollectors {
    const HouseholdStats& householdStats;
    const HousingMarketStats& housingMarketStats;
    const RentalMarketStats& rentalMarketStats;
    const CreditSupply& creditSupply;
    const CoreIndicators& coreIndicators;
};

inline constexpr std::size_t kCoreIndicators = 15;

/// The core indicator files, a line per run in run order. Shared by all runs; addRun is thread-safe.
class CoreIndicatorFiles {
public:
    /// One run's line in each file, in the order of the files.
    using RunLines = std::array<std::string, kCoreIndicators>;

    /// Open the files if core indicators are recorded (outputFolder ends with a separator).
    CoreIndicatorFiles(const config::Config& config, const std::string& outputFolder);

    /// Run nRun's lines (from 1), written once every earlier run's are.
    void addRun(std::int32_t nRun, RunLines lines);
    /// Close the files; throws if an earlier run's lines never came.
    void finish();

private:
    void write(const RunLines& lines);

    bool enabled_;
    std::array<std::ofstream, kCoreIndicators> files_;
    std::mutex mutex_;
    std::int32_t nextRun_ = 1;
    std::map<std::int32_t, RunLines> waiting_;
};

/// One run's files and core indicator lines.
class Recorder {
public:
    static constexpr std::size_t kCoreIndicators = collectors::kCoreIndicators;

    /// outputFolder ends with a separator; core indicator lines go to coreIndicatorFiles at the end.
    Recorder(const config::Config& config, std::string outputFolder, CoreIndicatorFiles& coreIndicatorFiles);

    /// Open this run's files and write their headers.
    void openSingleRunFiles(std::int32_t nRun);
    /// Write one month's results.
    void writeTimeStampResults(std::int32_t time, const RunCollectors& collectors);
    /// End the run: close its files and hand its core indicator lines to CoreIndicatorFiles.
    void finishRun();

private:
    const config::Config* config_;
    std::string outputFolder_;
    CoreIndicatorFiles* coreIndicatorFiles_;
    std::int32_t nRun_ = 0;
    std::ofstream outfile_;
    std::ofstream qualityBandPriceFile_;
    CoreIndicatorFiles::RunLines coreIndicatorLines_;
};

}  // namespace housing::collectors
