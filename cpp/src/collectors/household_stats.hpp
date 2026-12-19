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

class HouseholdStats : public housing::HouseholdStatsSink {
public:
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

    /// Count a bid whose price is at least the average price of the lowest quality.
    void countNonBTLBidsAboveExpAvSalePrice(double price) override;
    void countBTLBidsAboveExpAvSalePrice(double price) override;
    void addNonHousingConsumption(double amount) override { nonHousingConsumptionCounter_ += amount; }
    void addRentalCashOutflow(double amount) override { rentalCashOutflowCounter_ += amount; }
    void addDownpaymentCashOutflow(double amount) override { downpaymentCashOutflowCounter_ += amount; }
    void addMortgagePrincipalPayment(double amount) override { mortgagePrincipalPaymentCounter_ += amount; }
    void addMortgageInterestPayment(double amount) override { mortgageInterestPaymentCounter_ += amount; }

    //----- Numbers of households -----//

    [[nodiscard]] std::int32_t getnBTL() const noexcept { return nBTL_; }
    [[nodiscard]] std::int32_t getnActiveBTL() const noexcept { return nActiveBTL_; }
    [[nodiscard]] std::int32_t getnBTLOwnerOccupier() const noexcept { return nBTLOwnerOccupier_; }
    [[nodiscard]] std::int32_t getnBTLHomeless() const noexcept { return nBTLHomeless_; }
    [[nodiscard]] std::int32_t getnBTLBankruptcies() const noexcept { return nBTLBankruptcies_; }
    [[nodiscard]] std::int32_t getnNonBTLOwnerOccupier() const noexcept { return nNonBTLOwnerOccupier_; }
    [[nodiscard]] std::int32_t getnRenting() const noexcept { return nRenting_; }
    [[nodiscard]] std::int32_t getnNonBTLHomeless() const noexcept { return nNonBTLHomeless_; }
    [[nodiscard]] std::int32_t getnNonBTLBankruptcies() const noexcept { return nNonBTLBankruptcies_; }
    [[nodiscard]] std::int32_t getnOwnerOccupier() const noexcept { return nBTLOwnerOccupier_ + nNonBTLOwnerOccupier_; }
    [[nodiscard]] std::int32_t getnHomeless() const noexcept { return nBTLHomeless_ + nNonBTLHomeless_; }
    [[nodiscard]] std::int32_t getnNonOwner() const noexcept { return nRenting_ + getnHomeless(); }

    //----- Annualised net total incomes -----//

    [[nodiscard]] double getActiveBTLAnnualisedNetTotalIncome() const noexcept { return activeBTLAnnualisedNetTotalIncome_; }
    [[nodiscard]] double getOwnerOccupierAnnualisedNetTotalIncome() const noexcept {
        return ownerOccupierAnnualisedNetTotalIncome_;
    }
    [[nodiscard]] double getRentingAnnualisedNetTotalIncome() const noexcept { return rentingAnnualisedNetTotalIncome_; }
    [[nodiscard]] double getHomelessAnnualisedNetTotalIncome() const noexcept { return homelessAnnualisedNetTotalIncome_; }

    //----- Other values -----//

    /// Average gross yield of the houses rented (rent over the average price of their quality).
    [[nodiscard]] double getAvStockYield() const;
    [[nodiscard]] double getNonHousingConsumption() const noexcept { return nonHousingConsumption_; }
    [[nodiscard]] double getRentalCashOutflow() const noexcept { return rentalCashOutflow_; }
    [[nodiscard]] double getDownpaymentCashOutflow() const noexcept { return downpaymentCashOutflow_; }
    [[nodiscard]] double getMortgagePrincipalPayment() const noexcept { return mortgagePrincipalPayment_; }
    [[nodiscard]] double getMortgageInterestPayment() const noexcept { return mortgageInterestPayment_; }
    [[nodiscard]] double getTotalFinancialWealth() const noexcept { return totalFinancialWealth_; }
    [[nodiscard]] double getTotalHousingNetWealth() const noexcept { return totalHousingNetWealth_; }
    [[nodiscard]] double getTotalHousingGrossWealth() const noexcept { return totalHousingGrossWealth_; }
    /// Houses with nobody living in them: the stock less the houses of non-homeless households.
    [[nodiscard]] std::int32_t getnEmptyHouses() const noexcept;
    /// Share of the stock owned by investors: rented houses and empty houses not newly built.
    [[nodiscard]] double getBTLStockFraction() const;
    [[nodiscard]] std::int32_t getnNonBTLBidsAboveExpAvSalePrice() const noexcept { return nNonBTLBidsAboveExpAvSalePrice_; }
    [[nodiscard]] std::int32_t getnBTLBidsAboveExpAvSalePrice() const noexcept { return nBTLBidsAboveExpAvSalePrice_; }

    /// The housing stock and number of households when the statistics were last recorded.
    [[nodiscard]] std::int32_t getHousingStock() const noexcept { return housingStock_; }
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
