#pragma once

/// @file
/// housing.Government: collects income tax and class 1 national insurance contributions, using
/// the bands and rates of data::Government.

#include <vector>

#include "config/config.hpp"
#include "data/government.hpp"

namespace housing {

/// housing.Government: computes tax and national insurance from the bands in the data.
class Government {
public:
    /// Uses the personal allowance settings of the config and the bands of `data` (not owned).
    Government(const config::Config& config, const data::Government& data);

    /// Annual income tax due on a gross annual income. The personal allowance shrinks by £1 for
    /// every £2 of income above the income limit (no married couple's allowance).
    [[nodiscard]] double incomeTaxDue(double grossIncome) const;

    /// Annual class 1 national insurance contributions due on a gross annual income (PAYE). The
    /// allowance is already in the band thresholds.
    [[nodiscard]] double class1NICsDue(double grossIncome) const;

    /// A "banded percentage", as HMRC computes taxes: each band's rate applies to the part of the
    /// value inside that band. Bands are lower limits, shifted up by untaxedAllowance.
    [[nodiscard]] static double bandedPercentage(double taxableIncome, const std::vector<double>& bands,
                                                 const std::vector<double>& rates, double untaxedAllowance);

private:
    double generalPersonalAllowance_;
    double incomeLimitForPersonalAllowance_;
    const data::Government* data_;
};

}  // namespace housing
