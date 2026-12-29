#include "collectors/core_indicators.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "collectors/credit_supply.hpp"
#include "collectors/household_stats.hpp"
#include "collectors/housing_market_stats.hpp"
#include "housing/agents/bank.hpp"

namespace housing::collectors {

CoreIndicators::CoreIndicators(const config::Config& config, const CreditSupply& creditSupply,
                               const HouseholdStats& householdStats, const HousingMarketStats& housingMarketStats,
                               const housing::Bank& bank)
    : config_(&config),
      creditSupply_(&creditSupply),
      householdStats_(&householdStats),
      housingMarketStats_(&housingMarketStats),
      bank_(&bank) {}

double CoreIndicators::getOwnerOccupierLTVMeanAboveMedian() const {
    return 100.0 * meanAboveMedian(creditSupply_->getOO_ltv());
}

double CoreIndicators::getOwnerOccupierLTIMeanAboveMedian() const {
    return meanAboveMedian(creditSupply_->getOO_lti());
}

double CoreIndicators::getBuyToLetLTVMean() const {
    return 100.0 * meanOfSums(creditSupply_->getBTL_ltv_sums(), creditSupply_->getnNewBTLMortgagesArray());
}

double CoreIndicators::getHouseholdCreditGrowth() const {
    return 100.0 * creditSupply_->getNetCreditGrowth();
}

double CoreIndicators::totalAnnualisedNetIncome() const {
    // In Java's order of the sum for the debt-to-income ratios
    return householdStats_->getOwnerOccupierAnnualisedNetTotalIncome()
           + householdStats_->getActiveBTLAnnualisedNetTotalIncome()
           + householdStats_->getRentingAnnualisedNetTotalIncome()
           + householdStats_->getHomelessAnnualisedNetTotalIncome();
}

double CoreIndicators::getMortgageDebtToIncome() const {
    return 100.0 * (creditSupply_->getTotalBTLCredit() + creditSupply_->getTotalOOCredit()) / totalAnnualisedNetIncome();
}

double CoreIndicators::getOOMortgageDebtToIncome() const {
    return 100.0 * creditSupply_->getTotalOOCredit() / totalAnnualisedNetIncome();
}

std::int32_t CoreIndicators::scaledToUK(const std::vector<std::int32_t>& monthly) const {
    return toInt32(integerMean(monthly) * config_->getUKHouseholds() / householdStats_->getTotalPopulation());
}

std::int32_t CoreIndicators::getMortgageApprovals() const {
    return scaledToUK(creditSupply_->getnNewMortgagesArray());
}

std::int32_t CoreIndicators::getHousingTransactions() const {
    return scaledToUK(housingMarketStats_->getnSalesArray());
}

std::int32_t CoreIndicators::getAdvancesToFTB() const {
    return scaledToUK(creditSupply_->getnNewFTBMortgagesArray());
}

std::int32_t CoreIndicators::getAdvancesToBTL() const {
    return scaledToUK(creditSupply_->getnNewBTLMortgagesArray());
}

std::int32_t CoreIndicators::getAdvancesToHM() const {
    return getMortgageApprovals() - getAdvancesToFTB() - getAdvancesToBTL();
}

double CoreIndicators::getHousePriceGrowth() const {
    return housingMarketStats_->getQoQHousePriceGrowth();
}

double CoreIndicators::getPriceToIncome() const {
    // In Java's order of the sum for this ratio
    return housingMarketStats_->getHPI() * config_->derivedParams.HOUSE_PRICES_MEAN * householdStats_->getTotalPopulation()
           / (householdStats_->getActiveBTLAnnualisedNetTotalIncome()
              + householdStats_->getOwnerOccupierAnnualisedNetTotalIncome()
              + householdStats_->getRentingAnnualisedNetTotalIncome()
              + householdStats_->getHomelessAnnualisedNetTotalIncome());
}

double CoreIndicators::getAvStockRentalYield() const {
    return 100.0 * householdStats_->getAvStockYield();
}

double CoreIndicators::getInterestRateSpread() const {
    return 100.0 * bank_->getInterestSpread();
}

//----- Utilities -----//

double meanAboveMedian(const std::vector<std::vector<double>>& months) {
    std::vector<double> combined;
    for (const auto& month : months) combined.insert(combined.end(), month.begin(), month.end());
    std::sort(combined.begin(), combined.end());
    const std::size_t midPoint = combined.size() / 2;
    double sum = 0.0;
    for (std::size_t i = midPoint; i < combined.size(); ++i) sum += combined[i];
    if (combined.size() - midPoint > 0) return sum / static_cast<double>(combined.size() - midPoint);
    return std::numeric_limits<double>::quiet_NaN();
}

double meanOfSums(const std::vector<double>& sums, const std::vector<std::int32_t>& counts) {
    std::int32_t nElements = 0;
    double sum = 0.0;
    for (std::size_t i = 0; i < sums.size(); ++i) {
        nElements += counts[i];
        sum += sums[i];
    }
    return nElements > 0 ? sum / nElements : std::numeric_limits<double>::quiet_NaN();
}

double integerMean(const std::vector<std::int32_t>& values) {
    if (values.empty()) return std::numeric_limits<double>::quiet_NaN();
    std::int32_t sum = 0;
    for (const std::int32_t v : values) sum += v;
    return static_cast<double>(sum / static_cast<std::int32_t>(values.size()));
}

std::int32_t toInt32(double x) noexcept {
    if (std::isnan(x)) return 0;
    if (x >= static_cast<double>(std::numeric_limits<std::int32_t>::max())) return std::numeric_limits<std::int32_t>::max();
    if (x <= static_cast<double>(std::numeric_limits<std::int32_t>::min())) return std::numeric_limits<std::int32_t>::min();
    return static_cast<std::int32_t>(x);
}

}  // namespace housing::collectors
