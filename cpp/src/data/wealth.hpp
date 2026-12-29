#pragma once

/// @file
/// data.Wealth: log net wealth given log gross income (DATA_WEALTH_GIVEN_INCOME), and the bank
/// balance a household aims to keep.

#include <filesystem>

#include "config/config.hpp"
#include "utilities/binned_data.hpp"
#include "utilities/pdf.hpp"

namespace housing::data {

/// Desired bank balance given income and propensity to save.
class Wealth {
public:
    /// Reads config.DATA_WEALTH_GIVEN_INCOME.
    explicit Wealth(const config::Config& config);

    /// Read a header, then "log income min, max, log wealth min, max, probability" records grouped
    /// by equal-width income band. Throws like EmploymentIncome's loader.
    [[nodiscard]] static utilities::BinnedData<utilities::Pdf> loadLnWealthPdfGivenLnIncome(
        const std::filesystem::path& file);

    /// The balance a household with this gross income and propensity to save aims to keep.
    /// Income is clamped to the data; exactly the upper bound throws, as Java (binned_data.hpp).
    [[nodiscard]] double getDesiredBankBalance(double annualGrossTotalIncome, double propensityToSave) const;

private:
    utilities::BinnedData<utilities::Pdf> lnWealthGivenLnIncome_;
};

}  // namespace housing::data
