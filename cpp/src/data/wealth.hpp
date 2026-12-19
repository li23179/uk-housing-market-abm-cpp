#pragma once

/// @file
/// data.Wealth: the distribution of (log) net wealth conditional on (log) gross income, read from
/// config.DATA_WEALTH_GIVEN_INCOME, and the bank balance a household aims to keep.

#include <filesystem>

#include "config/config.hpp"
#include "utilities/binned_data.hpp"
#include "utilities/pdf.hpp"

namespace housing::data {

class Wealth {
public:
    /// Reads config.DATA_WEALTH_GIVEN_INCOME.
    explicit Wealth(const config::Config& config);

    /// Read a wealth-given-income file: a header line, then "log income min, log income max, log
    /// wealth min, log wealth max, probability" records, grouped by income band, all bands of
    /// the same width. Throws like EmploymentIncome::loadGrossEmploymentIncomePdfGivenAge.
    [[nodiscard]] static utilities::BinnedData<utilities::Pdf> loadLnWealthPdfGivenLnIncome(
        const std::filesystem::path& file);

    /// The bank balance a household with this annual gross total income and propensity to save
    /// (0 <= p < 1) wants to keep at the end of the month. Incomes outside the data are clamped
    /// to its range. As in Java, a log income exactly equal to the upper bound throws
    /// std::out_of_range (BinnedData.getBinAt; see binned_data.hpp).
    [[nodiscard]] double getDesiredBankBalance(double annualGrossTotalIncome, double propensityToSave) const;

    [[nodiscard]] const utilities::BinnedData<utilities::Pdf>& lnWealthGivenLnIncome() const noexcept {
        return lnWealthGivenLnIncome_;
    }

private:
    utilities::BinnedData<utilities::Pdf> lnWealthGivenLnIncome_;
};

}  // namespace housing::data
