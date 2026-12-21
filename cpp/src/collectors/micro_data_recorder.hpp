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

/// Writes per-household micro data in sampled months.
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
    static constexpr std::size_t kVariables = 11;  ///< Number of Variable values

    static constexpr std::int32_t kTimeToStartMicroPrinting = 996;  ///< First sampled month
    static constexpr std::int32_t kFreqOfMicroPrinting = 12;        ///< Months between samples

    /// Enabled variables from the config's record* flags; files go in outputFolder (a prefix).
    MicroDataRecorder(const config::Config& config, std::string outputFolder);

    /// Whether this variable is written (its config flag).
    [[nodiscard]] bool records(Variable variable) const noexcept { return enabled_[static_cast<std::size_t>(variable)]; }

    /// Whether this month is sampled.
    [[nodiscard]] static bool isSampled(std::int32_t time) noexcept {
        return time % kFreqOfMicroPrinting == 0 && time >= kTimeToStartMicroPrinting;
    }

    /// Open the run's file for each enabled variable (<Variable>-run<nRun>.csv).
    void openSingleRunSingleVariableFiles(std::int32_t nRun);
    /// Start a sampled month's row in every file (a new line, except for the first, and the time).
    void timeStampSingleRunSingleVariableFiles(std::int32_t time);

    // Append one household's value to its variable's row, in sampled months only. Money and age
    // are written with 2 decimals, the saving rate with 4.

    /// Household id.
    void recordHouseholdID(std::int32_t time, std::int32_t householdID);
    /// Monthly gross employment income.
    void recordEmploymentIncome(std::int32_t time, double monthlyGrossEmploymentIncome);
    /// Monthly gross rental income.
    void recordRentalIncome(std::int32_t time, double monthlyGrossRentalIncome);
    /// Bank balance.
    void recordBankBalance(std::int32_t time, double bankBalance);
    /// Value of the houses owned.
    void recordHousingWealth(std::int32_t time, double housingWealth);
    /// Mortgage principal owed.
    void recordTotalDebt(std::int32_t time, double totalDebt);
    /// Number of houses owned.
    void recordNHousesOwned(std::int32_t time, std::int32_t nHousesOwned);
    /// Housing status: 0 social housing, 1 renting, 2 owner-occupier.
    void recordHousingStatus(std::int32_t time, std::int32_t housingStatus);
    /// Age of the household representative person.
    void recordAge(std::int32_t time, double age);
    /// Non-housing consumption.
    void recordConsumption(std::int32_t time, double consumption);
    /// Saving rate.
    void recordSavingRate(std::int32_t time, double savingRate);

    /// Close the run's files.
    void finishRun();

private:
    /// Append "; value" to the variable's file, if the month is sampled.
    void writeInteger(Variable variable, std::int32_t time, std::int64_t value);
    /// Append "; value" with this many decimals, if the month is sampled.
    void writeFixed(Variable variable, std::int32_t time, double value, int decimals);

    std::string outputFolder_;
    std::array<bool, kVariables> enabled_{};
    std::array<std::ofstream, kVariables> files_;
};

}  // namespace housing::collectors
