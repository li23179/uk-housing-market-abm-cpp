#include "collectors/household_stats.hpp"

#include "collectors/housing_market_stats.hpp"
#include "collectors/micro_data_recorder.hpp"
#include "housing/house.hpp"
#include "housing/household.hpp"
#include "housing/payment_agreement.hpp"

namespace housing::collectors {

using housing::Household;

HouseholdStats::HouseholdStats(const config::Config& config, const housing::Population& households,
                               const HousingMarketStats& housingMarketStats, const std::int32_t& time)
    : config_(&config), households_(&households), housingMarketStats_(&housingMarketStats), time_(&time) {
    init();
}

void HouseholdStats::init() {
    nNonBTLBidsAboveExpAvSalePriceCounter_ = 0;
    nBTLBidsAboveExpAvSalePriceCounter_ = 0;
    nonHousingConsumption_ = 0.0;
    rentalCashOutflow_ = 0.0;
    downpaymentCashOutflow_ = 0.0;
    mortgagePrincipalPayment_ = 0.0;
    mortgageInterestPayment_ = 0.0;
    nonHousingConsumptionCounter_ = 0.0;
    rentalCashOutflowCounter_ = 0.0;
    downpaymentCashOutflowCounter_ = 0.0;
    mortgagePrincipalPaymentCounter_ = 0.0;
    mortgageInterestPaymentCounter_ = 0.0;
    totalFinancialWealth_ = 0.0;
    totalHousingNetWealth_ = 0.0;
    totalHousingGrossWealth_ = 0.0;
}

void HouseholdStats::record(std::int32_t housingStock) {
    const std::int32_t time = *time_;
    const double monthsInYear = config_->constants.MONTHS_IN_YEAR;
    housingStock_ = housingStock;
    totalPopulation_ = static_cast<std::int32_t>(households_->size());
    nBTL_ = 0;
    nActiveBTL_ = 0;
    nBTLOwnerOccupier_ = 0;
    nBTLHomeless_ = 0;
    nBTLBankruptcies_ = 0;
    nNonBTLOwnerOccupier_ = 0;
    nRenting_ = 0;
    nNonBTLHomeless_ = 0;
    nNonBTLBankruptcies_ = 0;
    activeBTLAnnualisedNetTotalIncome_ = 0.0;
    ownerOccupierAnnualisedNetTotalIncome_ = 0.0;
    rentingAnnualisedNetTotalIncome_ = 0.0;
    homelessAnnualisedNetTotalIncome_ = 0.0;
    sumStockYield_ = 0.0;
    totalFinancialWealth_ = 0.0;
    totalHousingNetWealth_ = 0.0;
    totalHousingGrossWealth_ = 0.0;
    MicroDataRecorder* micro = microDataRecorder_;
    using Variable = MicroDataRecorder::Variable;
    if (micro != nullptr) micro->timeStampSingleRunSingleVariableFiles(time);

    for (const auto& household : *households_) {
        const Household& h = *household;
        if (h.behaviour().isPropertyInvestor()) {
            ++nBTL_;
            if (h.isBankrupt()) nBTLBankruptcies_ += 1;
            if (h.getNProperties() > 1) {
                // Active investors
                ++nActiveBTL_;
                activeBTLAnnualisedNetTotalIncome_ += h.getMonthlyNetTotalIncome();
            } else if (h.getNProperties() == 1) {
                // Inactive investors who own their home
                ++nBTLOwnerOccupier_;
                ownerOccupierAnnualisedNetTotalIncome_ += h.getMonthlyNetTotalIncome();
            } else {
                // Inactive investors in social housing
                ++nBTLHomeless_;
                homelessAnnualisedNetTotalIncome_ += h.getMonthlyNetTotalIncome();
            }
        } else {
            if (h.isBankrupt()) nNonBTLBankruptcies_ += 1;
            if (h.isHomeowner()) {
                ++nNonBTLOwnerOccupier_;
                ownerOccupierAnnualisedNetTotalIncome_ += h.getMonthlyNetTotalIncome();
            } else if (h.isRenting()) {
                ++nRenting_;
                rentingAnnualisedNetTotalIncome_ += h.getMonthlyNetTotalIncome();
                const double price = housingMarketStats_->getExpAvSalePriceForQuality(h.getHome()->getQuality());
                if (price > 0) {
                    sumStockYield_ += h.getHousePayments().at(h.getHome())->monthlyPayment
                                      * config_->constants.MONTHS_IN_YEAR / price;
                }
            } else if (h.isInSocialHousing()) {
                ++nNonBTLHomeless_;
                homelessAnnualisedNetTotalIncome_ += h.getMonthlyNetTotalIncome();
            }
        }
        // Housing wealth and debt of the houses owned, at the average price of their quality
        double housingWealth = 0.0;
        double housingGrossWealth = 0.0;
        double totalDebt = 0.0;
        for (const auto& [house, payment] : h.getHousePayments()) {
            const auto* mortgage = dynamic_cast<const housing::MortgageAgreement*>(payment.get());
            if (mortgage != nullptr && house->owner == &h) {
                const double houseValue = housingMarketStats_->getExpAvSalePriceForQuality(house->getQuality());
                housingWealth += houseValue - mortgage->principal;
                housingGrossWealth += houseValue;
                totalDebt += mortgage->principal;
            }
        }
        totalFinancialWealth_ += h.getBankBalance();
        totalHousingNetWealth_ += housingWealth;
        totalHousingGrossWealth_ += housingGrossWealth;
        // Micro data
        if (micro == nullptr) continue;
        if (micro->records(Variable::householdID)) micro->recordHouseholdID(time, h.getId());
        if (micro->records(Variable::employmentIncome)) {
            micro->recordEmploymentIncome(time, h.getMonthlyGrossEmploymentIncome());
        }
        if (micro->records(Variable::rentalIncome)) micro->recordRentalIncome(time, h.getMonthlyGrossRentalIncome());
        if (micro->records(Variable::bankBalance)) micro->recordBankBalance(time, h.getBankBalance());
        if (micro->records(Variable::housingWealth)) micro->recordHousingWealth(time, housingWealth);
        if (micro->records(Variable::totalDebt)) micro->recordTotalDebt(time, totalDebt);
        if (micro->records(Variable::nHousesOwned)) micro->recordNHousesOwned(time, h.getNProperties());
        if (micro->records(Variable::housingStatus)) {
            if (h.isInSocialHousing()) {
                micro->recordHousingStatus(time, 0);
            } else if (h.isRenting()) {
                micro->recordHousingStatus(time, 1);
            } else if (h.isHomeowner()) {
                micro->recordHousingStatus(time, 2);
            }
        }
        if (micro->records(Variable::age)) micro->recordAge(time, h.getAge());
        if (micro->records(Variable::consumption)) micro->recordConsumption(time, h.getRecordedNonHousingConsumption());
        if (micro->records(Variable::savingRate)) micro->recordSavingRate(time, h.getSavingRate());
    }
    // Annualise the monthly incomes
    activeBTLAnnualisedNetTotalIncome_ *= monthsInYear;
    ownerOccupierAnnualisedNetTotalIncome_ *= monthsInYear;
    rentingAnnualisedNetTotalIncome_ *= monthsInYear;
    homelessAnnualisedNetTotalIncome_ *= monthsInYear;
    // This month's counters become the values reported, and start again from zero
    nNonBTLBidsAboveExpAvSalePrice_ = nNonBTLBidsAboveExpAvSalePriceCounter_;
    nBTLBidsAboveExpAvSalePrice_ = nBTLBidsAboveExpAvSalePriceCounter_;
    nNonBTLBidsAboveExpAvSalePriceCounter_ = 0;
    nBTLBidsAboveExpAvSalePriceCounter_ = 0;
    nonHousingConsumption_ = nonHousingConsumptionCounter_;
    rentalCashOutflow_ = rentalCashOutflowCounter_;
    downpaymentCashOutflow_ = downpaymentCashOutflowCounter_;
    mortgagePrincipalPayment_ = mortgagePrincipalPaymentCounter_;
    mortgageInterestPayment_ = mortgageInterestPaymentCounter_;
    nonHousingConsumptionCounter_ = 0.0;
    rentalCashOutflowCounter_ = 0.0;
    downpaymentCashOutflowCounter_ = 0.0;
    mortgagePrincipalPaymentCounter_ = 0.0;
    mortgageInterestPaymentCounter_ = 0.0;
}

void HouseholdStats::countNonBTLBidsAboveExpAvSalePrice(double price) {
    if (price >= housingMarketStats_->getExpAvSalePriceForQuality(0)) nNonBTLBidsAboveExpAvSalePriceCounter_++;
}

void HouseholdStats::countBTLBidsAboveExpAvSalePrice(double price) {
    if (price >= housingMarketStats_->getExpAvSalePriceForQuality(0)) nBTLBidsAboveExpAvSalePriceCounter_++;
}

double HouseholdStats::getAvStockYield() const {
    return nRenting_ > 0 ? sumStockYield_ / nRenting_ : 0.0;
}

std::int32_t HouseholdStats::getnEmptyHouses() const noexcept {
    return housingStock_ + nBTLHomeless_ + nNonBTLHomeless_ - totalPopulation_;
}

double HouseholdStats::getBTLStockFraction() const {
    return static_cast<double>(getnEmptyHouses() - housingMarketStats_->getnUnsoldNewBuild() + nRenting_)
           / housingStock_;
}

}  // namespace housing::collectors
