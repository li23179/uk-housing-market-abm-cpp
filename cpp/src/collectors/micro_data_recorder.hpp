#pragma once

/// @file
/// collectors.MicroDataRecorder: one file per household variable and run (HouseholdID-run<n>.csv,
/// BankBalance-run<n>.csv, ...), one row per sampled month with a value per household. Java
/// samples every 12 months from month 996 on (fixed in its code, not the config).
///
/// Which variables are written is read from the config (Java passes the same flags as
/// arguments).

#include <array>
#include <cstdint>
#include <fstream>
#include <string>

#include "config/config.hpp"

namespace housing::collectors {

class MicroDataRecorder {
public:
    /// The household variables, in Java's order.
    enum class Variable : std::size_t {
        householdID,
        employmentIncome,
        rentalIncome,
        bankBalance,
        housingWealth,
        totalDebt,
        nHousesOwned,
        housingStatus,
        age,
        consumption,
        savingRate,
    };
    static constexpr std::size_t kVariables = 11;

    static constexpr std::int32_t kTimeToStartMicroPrinting = 996;
    static constexpr std::int32_t kFreqOfMicroPrinting = 12;

    MicroDataRecorder(const config::Config& config, std::string outputFolder);

    /// Whether this variable is written (its config flag).
    [[nodiscard]] bool records(Variable variable) const noexcept { return enabled_[static_cast<std::size_t>(variable)]; }

    /// Whether this month is sampled.
    [[nodiscard]] static bool isSampled(std::int32_t time) noexcept {
        return time % kFreqOfMicroPrinting == 0 && time >= kTimeToStartMicroPrinting;
    }

    void openSingleRunSingleVariableFiles(std::int32_t nRun);
    /// Start a sampled month's row in every file (a new line, except for the first, and the time).
    void timeStampSingleRunSingleVariableFiles(std::int32_t time);

    void recordHouseholdID(std::int32_t time, std::int32_t householdID);
    void recordEmploymentIncome(std::int32_t time, double monthlyGrossEmploymentIncome);
    void recordRentalIncome(std::int32_t time, double monthlyGrossRentalIncome);
    void recordBankBalance(std::int32_t time, double bankBalance);
    void recordHousingWealth(std::int32_t time, double housingWealth);
    void recordTotalDebt(std::int32_t time, double totalDebt);
    void recordNHousesOwned(std::int32_t time, std::int32_t nHousesOwned);
    void recordHousingStatus(std::int32_t time, std::int32_t housingStatus);
    void recordAge(std::int32_t time, double age);
    void recordConsumption(std::int32_t time, double consumption);
    void recordSavingRate(std::int32_t time, double savingRate);

    void finishRun();

private:
    void writeInteger(Variable variable, std::int32_t time, std::int64_t value);
    void writeFixed(Variable variable, std::int32_t time, double value, int decimals);

    std::string outputFolder_;
    std::array<bool, kVariables> enabled_{};
    std::array<std::ofstream, kVariables> files_;
};

}  // namespace housing::collectors
