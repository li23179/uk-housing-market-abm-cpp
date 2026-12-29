#pragma once

/// @file
/// collectors.CoreIndicators: the Bank of England's core indicators for housing tools (FPC, 2015,
/// Table A), from the other collectors. Flows are averaged over the rolling window; stocks are
/// this month's. See OUTPUTS.md for each formula.

#include <cstdint>
#include <vector>

#include "config/config.hpp"

namespace housing {
class Bank;
}

namespace housing::collectors {

class CreditSupply;
class HouseholdStats;
class HousingMarketStats;

/// collectors.CoreIndicators: the core indicators, read from the other collectors when asked.
class CoreIndicators {
public:
    /// Reads from the given collectors and bank (not owned).
    CoreIndicators(const config::Config& config, const CreditSupply& creditSupply, const HouseholdStats& householdStats,
                   const HousingMarketStats& housingMarketStats, const housing::Bank& bank);

    /// 1.a Owner-occupier LTV on new mortgages, mean above the median (percent).
    [[nodiscard]] double getOwnerOccupierLTVMeanAboveMedian() const;
    /// 1.b Owner-occupier LTI on new mortgages, mean above the median.
    [[nodiscard]] double getOwnerOccupierLTIMeanAboveMedian() const;
    /// 1.c Buy-to-let LTV on new mortgages, mean (percent).
    [[nodiscard]] double getBuyToLetLTVMean() const;
    /// 2 Twelve-month growth of household credit (percent).
    [[nodiscard]] double getHouseholdCreditGrowth() const;
    /// 3.a Mortgage debt over the households' annualised net total income (percent).
    [[nodiscard]] double getMortgageDebtToIncome() const;
    /// 3.b Owner-occupier mortgage debt over the households' annualised net total income (percent).
    [[nodiscard]] double getOOMortgageDebtToIncome() const;
    /// 4 New mortgages per month, scaled to the UK.
    [[nodiscard]] std::int32_t getMortgageApprovals() const;
    /// 5.a Sales per month, scaled to the UK.
    [[nodiscard]] std::int32_t getHousingTransactions() const;
    /// 5.b New mortgages per month to first-time buyers, scaled to the UK.
    [[nodiscard]] std::int32_t getAdvancesToFTB() const;
    /// 5.c New buy-to-let mortgages per month, scaled to the UK.
    [[nodiscard]] std::int32_t getAdvancesToBTL() const;
    /// 5.d New mortgages per month to home movers (all less the two above), scaled to the UK.
    [[nodiscard]] std::int32_t getAdvancesToHM() const;
    /// 6 Quarter on quarter HPI growth (percent).
    [[nodiscard]] double getHousePriceGrowth() const;
    /// 7 House price (HPI times the initial average price) over the average annualised net income.
    [[nodiscard]] double getPriceToIncome() const;
    /// 8 Average gross yield of rented houses (percent).
    [[nodiscard]] double getAvStockRentalYield() const;
    /// 9 The bank's interest rate spread (percent).
    [[nodiscard]] double getInterestRateSpread() const;

private:
    /// Net total income of all households (the four groups of HouseholdStats, in Java's order).
    [[nodiscard]] double totalAnnualisedNetIncome() const;
    /// A monthly mean of new mortgages or sales scaled from the model's households to the UK's.
    [[nodiscard]] std::int32_t scaledToUK(const std::vector<std::int32_t>& monthly) const;

    const config::Config* config_;
    const CreditSupply* creditSupply_;
    const HouseholdStats* householdStats_;
    const HousingMarketStats* housingMarketStats_;
    const housing::Bank* bank_;
};

/// Mean of the pooled values from the median up (sorted, from size / 2); NaN if none.
[[nodiscard]] double meanAboveMedian(const std::vector<std::vector<double>>& months);

/// Sum of the sums over sum of the counts; NaN if the counts sum to zero.
[[nodiscard]] double meanOfSums(const std::vector<double>& sums, const std::vector<std::int32_t>& counts);

/// Integer sum / integer count, fraction dropped, as Java's getMean; NaN if none.
[[nodiscard]] double integerMean(const std::vector<std::int32_t>& values);

/// Java's (int) cast: towards zero, NaN to 0, saturating at the int range.
[[nodiscard]] std::int32_t toInt32(double x) noexcept;

}  // namespace housing::collectors
