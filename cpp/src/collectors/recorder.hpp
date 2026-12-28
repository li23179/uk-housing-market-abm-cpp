#pragma once

/// @file
/// collectors.Recorder: writes the main output of each run (Output-run<n>.csv), the average sale
/// price per quality band (QualityBandPrice-run<n>.csv), and one file per core indicator with a
/// line per run (coreIndicator-<name>.csv), all in Java's format.
///
/// Java reads the collectors from static fields of Model; here each call is given the run's
/// collectors. Which files are written is read from the config (Java passes the same flags).
///
/// Java writes each month's core indicators straight into the files that hold every run. Here a
/// run keeps its core indicator lines and hands them, when it ends, to CoreIndicatorFiles, which
/// writes them in run order. Runs can therefore run at the same time (phase 9) and the files are
/// the same as Java's, whatever order the runs end in.
///
/// Java prints a stack trace and carries on when a file cannot be opened; here that throws.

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

/// The core indicator files (coreIndicator-<name>.csv), which hold a line per run, runs in order,
/// separated by line breaks (none after the last, as Java's). Shared by every run of a model:
/// addRun may be called from several threads at once.
class CoreIndicatorFiles {
public:
    /// One run's line in each file, in the order of the files.
    using RunLines = std::array<std::string, kCoreIndicators>;

    /// Open the files, if the config records core indicators. outputFolder is the prefix of
    /// every file name, as in Java (so it ends with a separator).
    CoreIndicatorFiles(const config::Config& config, const std::string& outputFolder);

    /// Run nRun's lines (runs counted from 1). They are written once every earlier run's are;
    /// until then they wait in memory.
    void addRun(std::int32_t nRun, RunLines lines);
    /// After the last run: close the files. Throws if a run's lines are waiting for an earlier
    /// run's that never came.
    void finish();

private:
    void write(const RunLines& lines);

    bool enabled_;
    std::array<std::ofstream, kCoreIndicators> files_;
    std::mutex mutex_;
    std::int32_t nextRun_ = 1;
    std::map<std::int32_t, RunLines> waiting_;
};

/// The files of one run, and its lines in the core indicator files. One Recorder serves one run
/// at a time; runs at the same time each have their own.
class Recorder {
public:
    static constexpr std::size_t kCoreIndicators = collectors::kCoreIndicators;

    /// outputFolder is the prefix of every file name, as in Java (so it ends with a separator).
    /// Each run's core indicator lines go to coreIndicatorFiles when the run ends.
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
