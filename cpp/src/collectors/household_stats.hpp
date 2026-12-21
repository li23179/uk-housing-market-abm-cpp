#pragma once

/// @file
/// collectors.HouseholdStats: households by type and housing situation, their incomes, cash
/// outflows and wealth, the stock rental yield, and the bids above the average price; it also
/// writes the households' micro data in sampled months.
///
/// Java reads the housing stock (Model.construction) and the number of households whenever asked;
/// here record() keeps both, as they stand when the month's statistics are taken (neither changes
/// between then and the month's output).

#include <cstdint>

#include "config/config.hpp"
#include "housing/environment.hpp"
#include "housing/market_interfaces.hpp"

namespace housing::collectors {

class HousingMarketStats;
class MicroDataRecorder;

/// collectors.HouseholdStats: monthly statistics over all households.
class HouseholdStats : public housing::HouseholdStatsSink {
public:
    /// Statistics over `households` (not owned), valuing houses at the sale market's prices.
    HouseholdStats(const config::Config& config, const housing::Population& households,
                   const HousingMarketStats& housingMarketStats, const std::int32_t& time);

    /// Where micro data are written (Java: Model.microDataRecorder). Not owned; null for none.
    void setMicroDataRecorder(MicroDataRecorder* recorder) noexcept { microDataRecorder_ = recorder; }

    /// Start of a simulation: no cash flows or wealth counted
    /// (a new object starts there; call init() only to restart a simulation on the same object).
    void init();

    /// End of a month (after both markets have cleared): go through every household, and pass this
    /// month's counters on to the values reported.
    void record(std::int32_t housingStock);

    //----- HouseholdStatsSink -----//

    /// Count a home buyer's bid whose price is at least the average price of the lowest quality.
    void countNonBTLBidsAboveExpAvSalePrice(double price) override;
    /// Count an investor's bid whose price is at least the average price of the lowest quality.
    void countBTLBidsAboveExpAvSalePrice(double price) override;
    /// Add to this month's non-housing consumption.
    void addNonHousingConsumption(double amount) override { nonHousingConsumptionCounter_ += amount; }
    /// Add to this month's rent paid.
    void addRentalCashOutflow(double amount) override { rentalCashOutflowCounter_ += amount; }
    /// Add to this month's down payments.
    void addDownpaymentCashOutflow(double amount) override { downpaymentCashOutflowCounter_ += amount; }
    /// Add to this month's mortgage principal repaid.
    void addMortgagePrincipalPayment(double amount) override { mortgagePrincipalPaymentCounter_ += amount; }
    /// Add to this month's mortgage interest paid.
    void addMortgageInterestPayment(double amount) override { mortgageInterestPaymentCounter_ += amount; }

    //----- Numbers of households (as of the last record) -----//

    /// Buy-to-let investors.
    [[nodiscard]] std::int32_t getnBTL() const noexcept { return nBTL_; }
    /// Investors who own more than one house.
    [[nodiscard]] std::int32_t getnActiveBTL() const noexcept { return nActiveBTL_; }
    /// Investors who own one house (counted as owner-occupiers).
    [[nodiscard]] std::int32_t getnBTLOwnerOccupier() const noexcept { return nBTLOwnerOccupier_; }
    /// Investors who own no house (counted as homeless, even if renting).
    [[nodiscard]] std::int32_t getnBTLHomeless() const noexcept { return nBTLHomeless_; }
    /// Investors who went bankrupt this month.
    [[nodiscard]] std::int32_t getnBTLBankruptcies() const noexcept { return nBTLBankruptcies_; }
    /// Non-investors living in a house they own.
    [[nodiscard]] std::int32_t getnNonBTLOwnerOccupier() const noexcept { return nNonBTLOwnerOccupier_; }
    /// Non-investors renting.
    [[nodiscard]] std::int32_t getnRenting() const noexcept { return nRenting_; }
    /// Non-investors without a home.
    [[nodiscard]] std::int32_t getnNonBTLHomeless() const noexcept { return nNonBTLHomeless_; }
    /// Non-investors who went bankrupt this month.
    [[nodiscard]] std::int32_t getnNonBTLBankruptcies() const noexcept { return nNonBTLBankruptcies_; }
    /// All owner-occupiers.
    [[nodiscard]] std::int32_t getnOwnerOccupier() const noexcept { return nBTLOwnerOccupier_ + nNonBTLOwnerOccupier_; }
    /// All households without a home.
    [[nodiscard]] std::int32_t getnHomeless() const noexcept { return nBTLHomeless_ + nNonBTLHomeless_; }
    /// Renters plus homeless.
    [[nodiscard]] std::int32_t getnNonOwner() const noexcept { return nRenting_ + getnHomeless(); }

    //----- Net total incomes: each group's monthly net total incomes, summed (Java's names) -----//

    /// Active investors.
    [[nodiscard]] double getActiveBTLAnnualisedNetTotalIncome() const noexcept { return activeBTLAnnualisedNetTotalIncome_; }
    /// Owner-occupiers, investors with one house included.
    [[nodiscard]] double getOwnerOccupierAnnualisedNetTotalIncome() const noexcept {
        return ownerOccupierAnnualisedNetTotalIncome_;
    }
    /// Non-investor renters.
    [[nodiscard]] double getRentingAnnualisedNetTotalIncome() const noexcept { return rentingAnnualisedNetTotalIncome_; }
    /// Homeless households, investors with no house included.
    [[nodiscard]] double getHomelessAnnualisedNetTotalIncome() const noexcept { return homelessAnnualisedNetTotalIncome_; }

    //----- Other values (as of the last record) -----//

    /// Average gross yield of the houses rented (rent over the average price of their quality).
    [[nodiscard]] double getAvStockYield() const;
    /// Last month's non-housing consumption, all households.
    [[nodiscard]] double getNonHousingConsumption() const noexcept { return nonHousingConsumption_; }
    /// Last month's rent paid, all households.
    [[nodiscard]] double getRentalCashOutflow() const noexcept { return rentalCashOutflow_; }
    /// Last month's down payments, all households.
    [[nodiscard]] double getDownpaymentCashOutflow() const noexcept { return downpaymentCashOutflow_; }
    /// Last month's mortgage principal repaid, all households.
    [[nodiscard]] double getMortgagePrincipalPayment() const noexcept { return mortgagePrincipalPayment_; }
    /// Last month's mortgage interest paid, all households.
    [[nodiscard]] double getMortgageInterestPayment() const noexcept { return mortgageInterestPayment_; }
    /// Sum of bank balances.
    [[nodiscard]] double getTotalFinancialWealth() const noexcept { return totalFinancialWealth_; }
    /// Value of all owned houses less their mortgages.
    [[nodiscard]] double getTotalHousingNetWealth() const noexcept { return totalHousingNetWealth_; }
    /// Value of all owned houses at the average price of their quality.
    [[nodiscard]] double getTotalHousingGrossWealth() const noexcept { return totalHousingGrossWealth_; }
    /// Houses with nobody living in them: the stock less the houses of non-homeless households.
    [[nodiscard]] std::int32_t getnEmptyHouses() const noexcept;
    /// Share of the stock owned by investors: rented houses and empty houses not newly built.
    [[nodiscard]] double getBTLStockFraction() const;
    /// Last month's home buyers' bids at or above the lowest quality's average price.
    [[nodiscard]] std::int32_t getnNonBTLBidsAboveExpAvSalePrice() const noexcept { return nNonBTLBidsAboveExpAvSalePrice_; }
    /// Last month's investors' bids at or above the lowest quality's average price.
    [[nodiscard]] std::int32_t getnBTLBidsAboveExpAvSalePrice() const noexcept { return nBTLBidsAboveExpAvSalePrice_; }

    /// The housing stock when the statistics were last recorded.
    [[nodiscard]] std::int32_t getHousingStock() const noexcept { return housingStock_; }
    /// The number of households when the statistics were last recorded.
    [[nodiscard]] std::int32_t getTotalPopulation() const noexcept { return totalPopulation_; }

private:
    const config::Config* config_;
    const housing::Population* households_;
    const HousingMarketStats* housingMarketStats_;
    const std::int32_t* time_;
    MicroDataRecorder* microDataRecorder_ = nullptr;
    std::int32_t housingStock_ = 0;
    std::int32_t totalPopulation_ = 0;

    std::int32_t nBTL_ = 0;
    std::int32_t nActiveBTL_ = 0;
    std::int32_t nBTLOwnerOccupier_ = 0;
    std::int32_t nBTLHomeless_ = 0;
    std::int32_t nBTLBankruptcies_ = 0;
    std::int32_t nNonBTLOwnerOccupier_ = 0;
    std::int32_t nRenting_ = 0;
    std::int32_t nNonBTLHomeless_ = 0;
    std::int32_t nNonBTLBankruptcies_ = 0;

    double activeBTLAnnualisedNetTotalIncome_ = 0.0;
    double ownerOccupierAnnualisedNetTotalIncome_ = 0.0;
    double rentingAnnualisedNetTotalIncome_ = 0.0;
    double homelessAnnualisedNetTotalIncome_ = 0.0;

    double nonHousingConsumption_ = 0.0;
    double rentalCashOutflow_ = 0.0;
    double downpaymentCashOutflow_ = 0.0;
    double mortgagePrincipalPayment_ = 0.0;
    double mortgageInterestPayment_ = 0.0;
    double nonHousingConsumptionCounter_ = 0.0;
    double rentalCashOutflowCounter_ = 0.0;
    double downpaymentCashOutflowCounter_ = 0.0;
    double mortgagePrincipalPaymentCounter_ = 0.0;
    double mortgageInterestPaymentCounter_ = 0.0;

    double totalFinancialWealth_ = 0.0;
    double totalHousingNetWealth_ = 0.0;
    double totalHousingGrossWealth_ = 0.0;

    double sumStockYield_ = 0.0;
    std::int32_t nNonBTLBidsAboveExpAvSalePrice_ = 0;
    std::int32_t nBTLBidsAboveExpAvSalePrice_ = 0;
    std::int32_t nNonBTLBidsAboveExpAvSalePriceCounter_ = 0;
    std::int32_t nBTLBidsAboveExpAvSalePriceCounter_ = 0;
};

}  // namespace housing::collectors
