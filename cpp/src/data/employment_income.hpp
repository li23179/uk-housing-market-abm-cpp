#pragma once

/// @file
/// data.EmploymentIncome: log gross employment income given age (DATA_INCOME_GIVEN_AGE), and the
/// income at a given age and percentile.

#include <cstdint>
#include <filesystem>
#include <vector>

#include "config/config.hpp"
#include "utilities/binned_data_double.hpp"
#include "utilities/pdf.hpp"

namespace housing::data {

/// One Pdf of log income per age band (EmploymentIncome.IncomeGivenAgeData).
class IncomeGivenAgeData {
public:
    /// Append an age band [ageLowerEdge, ageUpperEdge) and its Pdf of log income.
    void addAgePdf(double ageLowerEdge, double ageUpperEdge, const utilities::BinnedDataDouble& pdfData);

    /// Lower edge of the first age band. Throws std::logic_error if there is no data.
    [[nodiscard]] double getSupportLowerBound() const;
    /// Upper edge of the last age band. Throws std::logic_error if there is no data.
    [[nodiscard]] double getSupportUpperBound() const;
    /// Number of age bands.
    [[nodiscard]] std::int32_t size() const noexcept { return static_cast<std::int32_t>(pdfs_.size()); }
    /// The Pdf of the band containing age: the first band below the data, the last above it.
    [[nodiscard]] const utilities::Pdf& getPdfAt(double age) const;

private:
    std::vector<double> ageLowerEdges_;
    std::vector<double> ageUpperEdges_;
    std::vector<utilities::Pdf> pdfs_;
};

/// Gross employment income given age and income percentile.
class EmploymentIncome {
public:
    /// Reads DATA_INCOME_GIVEN_AGE; the floor is 12 x GOVERNMENT_MONTHLY_INCOME_SUPPORT.
    explicit EmploymentIncome(const config::Config& config);

    /// Read a header, then "age min, age max, log income min, log income max, probability" records
    /// grouped by age band. Throws on an unreadable, empty or malformed file.
    [[nodiscard]] static IncomeGivenAgeData loadGrossEmploymentIncomePdfGivenAge(const std::filesystem::path& file);

    /// Annual gross income at this age (clamped to the data) and percentile, at least the income support.
    [[nodiscard]] double getAnnualGrossEmploymentIncome(double boundAge, double incomePercentile) const;

private:
    IncomeGivenAgeData lnIncomeGivenAge_;
    double minimumAnnualIncome_;  ///< Java: GOVERNMENT_MONTHLY_INCOME_SUPPORT * MONTHS_IN_YEAR
};

}  // namespace housing::data
