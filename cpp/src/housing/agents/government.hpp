#pragma once

/// @file
/// housing.Government: income tax and class 1 national insurance.

#include <vector>

#include "config/config.hpp"
#include "data/government.hpp"

namespace housing {

/// housing.Government: computes tax and national insurance from the bands in the data.
class Government {
public:
    /// Uses the personal allowance settings of the config and the bands of `data` (not owned).
    Government(const config::Config& config, const data::Government& data);

    /// Annual income tax; the personal allowance shrinks by £1 per £2 above the income limit.
    [[nodiscard]] double incomeTaxDue(double grossIncome) const;

    /// Annual class 1 national insurance (the allowance is in the band thresholds).
    [[nodiscard]] double class1NICsDue(double grossIncome) const;

    /// Each band's rate on the part of the value inside it; bands shifted up by untaxedAllowance.
    [[nodiscard]] static double bandedPercentage(double taxableIncome, const std::vector<double>& bands,
                                                 const std::vector<double>& rates, double untaxedAllowance);

private:
    double generalPersonalAllowance_;
    double incomeLimitForPersonalAllowance_;
    const data::Government* data_;
};

}  // namespace housing
