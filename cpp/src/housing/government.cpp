#include "housing/government.hpp"

#include <algorithm>

namespace housing {

Government::Government(const config::Config& config, const data::Government& data)
    : generalPersonalAllowance_(config.GOVERNMENT_GENERAL_PERSONAL_ALLOWANCE),
      incomeLimitForPersonalAllowance_(config.GOVERNMENT_INCOME_LIMIT_FOR_PERSONAL_ALLOWANCE),
      data_(&data) {}

double Government::incomeTaxDue(double grossIncome) const {
    double personalAllowance = generalPersonalAllowance_;
    // £1 less allowance for every £2 of income above the limit, down to 0
    if (grossIncome > incomeLimitForPersonalAllowance_) {
        personalAllowance = std::max(personalAllowance - (grossIncome - incomeLimitForPersonalAllowance_) / 2.0, 0.0);
    }
    return bandedPercentage(grossIncome, data_->tax.bands, data_->tax.rates, personalAllowance);
}

double Government::class1NICsDue(double grossIncome) const {
    return bandedPercentage(grossIncome, data_->nationalInsurance.bands, data_->nationalInsurance.rates, 0.0);
}

double Government::bandedPercentage(double taxableIncome, const std::vector<double>& bands,
                                    const std::vector<double>& rates, double untaxedAllowance) {
    // For each band, charge the extra rate (this band's rate minus the previous one) on the income
    // above the band's threshold
    double lastRate = 0.0;
    double tax = 0.0;
    for (std::size_t i = 0; i < bands.size() && taxableIncome > bands[i] + untaxedAllowance; ++i) {
        tax += (taxableIncome - (bands[i] + untaxedAllowance)) * (rates[i] - lastRate);
        lastRate = rates[i];
    }
    return tax;
}

}  // namespace housing
