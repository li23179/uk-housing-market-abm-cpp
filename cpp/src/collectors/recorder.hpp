#pragma once

/// @file
/// collectors.Recorder: writes the main output of each run (Output-run<n>.csv), the average sale
/// price per quality band (QualityBandPrice-run<n>.csv), and one file per core indicator with a
/// line per run (coreIndicator-<name>.csv), all in Java's format.
///
/// Java reads the collectors from static fields of Model; here each call is given the run's
/// collectors. Which files are written is read from the config (Java passes the same flags).
///
/// Java prints a stack trace and carries on when a file cannot be opened; here that throws.

#include <array>
#include <cstdint>
#include <fstream>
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

class Recorder {
public:
    static constexpr std::size_t kCoreIndicators = 15;

    /// outputFolder is the prefix of every file name, as in Java (so it ends with a separator).
    Recorder(const config::Config& config, std::string outputFolder);

    /// Open the core indicator files, which hold every run.
    void openMultiRunFiles();
    /// Open this run's files and write their headers.
    void openSingleRunFiles(std::int32_t nRun);
    /// Write one month's results.
    void writeTimeStampResults(std::int32_t time, const RunCollectors& collectors);
    /// End a run: close its files, and end its line in the core indicator files (unless it is the
    /// last run, so the files end without a line break, as Java's do).
    void finishRun(bool lastRun);
    /// After the last run: close the core indicator files.
    void finish();

private:
    const config::Config* config_;
    std::string outputFolder_;
    std::ofstream outfile_;
    std::ofstream qualityBandPriceFile_;
    std::array<std::ofstream, kCoreIndicators> coreIndicatorFiles_;
};

}  // namespace housing::collectors
