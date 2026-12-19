#include "collectors/recorder.hpp"

#include <utility>

#include "collectors/core_indicators.hpp"
#include "collectors/credit_supply.hpp"
#include "collectors/household_stats.hpp"
#include "collectors/housing_market_stats.hpp"
#include "collectors/output_format.hpp"
#include "collectors/transaction_recorder.hpp"

namespace housing::collectors {

namespace {

/// Core indicator file names, in the order Java writes them.
constexpr std::array<const char*, Recorder::kCoreIndicators> kCoreIndicatorNames = {
    "ooLTV",          "ooLTI",          "btlLTV",       "creditGrowth",     "debtToIncome",
    "ooDebtToIncome", "mortgageApprovals", "housingTransactions", "advancesToFTB", "advancesToBTL",
    "advancesToHM",   "housePriceGrowth", "priceToIncome", "rentalYield",   "interestRateSpread"};

}  // namespace

Recorder::Recorder(const config::Config& config, std::string outputFolder)
    : config_(&config), outputFolder_(std::move(outputFolder)) {}

void Recorder::openMultiRunFiles() {
    if (!config_->recordCoreIndicators) return;
    for (std::size_t i = 0; i < kCoreIndicators; ++i) {
        coreIndicatorFiles_[i] = openOutputFile(outputFolder_ + "coreIndicator-" + kCoreIndicatorNames[i] + ".csv");
    }
}

void Recorder::openSingleRunFiles(std::int32_t nRun) {
    const std::string run = std::to_string(nRun);
    outfile_ = openOutputFile(outputFolder_ + "Output-run" + run + ".csv");
    outfile_ << "Model time; "
                // Number of households of each type
                "nNonBTLHomeless; nBTLHomeless; nHomeless; nRenting; nNonOwner; "
                "nNonBTLOwnerOccupier; nBTLOwnerOccupier; nOwnerOccupier; nActiveBTL; nBTL; nNonBTLBankrupt; "
                "nBTLBankrupt; TotalPopulation; "
                // Numbers of houses of each type
                "HousingStock; nEmptyHouses; BTLStockFraction; "
                // House sale market data
                "Sale HPI; Sale AnnualHPA; Sale AvBidPrice; Sale AvOfferPrice; Sale AvSalePrice; "
                "Sale AvMonthsOnMarket; Sale nBuyers; "
                "Sale nBTLBuyers; Sale nSellers; Sale nNewSellers; Sale nBTLSellers; Sale nSales; "
                "Sale nNonBTLBidsAboveExpAvSalePrice; Sale nBTLBidsAboveExpAvSalePrice; Sale nSalesToBTL; "
                "Sale nSalesToFTB; "
                // Rental market data
                "Rental HPI; Rental AnnualHPA; Rental AvBidPrice; Rental AvOfferPrice; Rental AvSalePrice; "
                "Rental AvMonthsOnMarket; Rental nBuyers; Rental nSellers; "
                "Rental nSales; Rental ExpAvFlowYield; "
                // Credit data
                "nStockMortgages; nNewFTBMortgages; nNewFTBMortgagesToBTL; nNewHMMortgages; "
                "nNewBTLMortgages; newFTBCredit; newHMCredit; newBTLCredit; newTotalCredit; creditStock; "
                "interestRate; "
                // Household cash-flow and wealth accounting
                "nonHousingConsumption; rentalCashOutflow; downpaymentCashOutflow; "
                "mortgagePrincipalPayment; mortgageInterestPayment; totalFinancialWealth; "
                "totalHousingNetWealth; totalHousingGrossWealth";
    if (config_->recordQualityBandPrice) {
        qualityBandPriceFile_ = openOutputFile(outputFolder_ + "QualityBandPrice-run" + run + ".csv");
        FieldWriter header;
        header.text("Time");
        for (std::int32_t i = 0; i < config_->derivedParams.N_QUALITIES; ++i) header.text("Q" + std::to_string(i));
        qualityBandPriceFile_ << header.str();
    }
}

void Recorder::writeTimeStampResults(std::int32_t time, const RunCollectors& c) {
    const HouseholdStats& hh = c.householdStats;
    const HousingMarketStats& sale = c.housingMarketStats;
    const RentalMarketStats& rental = c.rentalMarketStats;
    const CreditSupply& credit = c.creditSupply;
    const CoreIndicators& core = c.coreIndicators;

    if (config_->recordCoreIndicators) {
        // Values separated by "; " on the run's line (nothing before the first month)
        const std::array<std::string, kCoreIndicators> values = {
            formatFixed(core.getOwnerOccupierLTVMeanAboveMedian(), 4),
            formatFixed(core.getOwnerOccupierLTIMeanAboveMedian(), 4),
            formatFixed(core.getBuyToLetLTVMean(), 4),
            formatFixed(core.getHouseholdCreditGrowth(), 4),
            formatFixed(core.getMortgageDebtToIncome(), 4),
            formatFixed(core.getOOMortgageDebtToIncome(), 4),
            std::to_string(core.getMortgageApprovals()),
            std::to_string(core.getHousingTransactions()),
            std::to_string(core.getAdvancesToFTB()),
            std::to_string(core.getAdvancesToBTL()),
            std::to_string(core.getAdvancesToHM()),
            formatFixed(core.getHousePriceGrowth(), 4),
            formatFixed(core.getPriceToIncome(), 4),
            formatFixed(core.getAvStockRentalYield(), 4),
            formatFixed(core.getInterestRateSpread(), 4)};
        for (std::size_t i = 0; i < kCoreIndicators; ++i) {
            if (time > 0) coreIndicatorFiles_[i] << "; ";
            coreIndicatorFiles_[i] << values[i];
        }
    }

    FieldWriter line;
    line.integer(time)
        // Number of households of each type
        .integer(hh.getnNonBTLHomeless())
        .integer(hh.getnBTLHomeless())
        .integer(hh.getnHomeless())
        .integer(hh.getnRenting())
        .integer(hh.getnNonOwner())
        .integer(hh.getnNonBTLOwnerOccupier())
        .integer(hh.getnBTLOwnerOccupier())
        .integer(hh.getnOwnerOccupier())
        .integer(hh.getnActiveBTL())
        .integer(hh.getnBTL())
        .integer(hh.getnNonBTLBankruptcies())
        .integer(hh.getnBTLBankruptcies())
        .integer(hh.getTotalPopulation())
        // Numbers of houses of each type
        .integer(hh.getHousingStock())
        .integer(hh.getnEmptyHouses())
        .fixed(hh.getBTLStockFraction(), 4)
        // House sale market
        .fixed(sale.getHPI(), 4)
        .scientific(sale.getAnnualHPA(), 4)
        .fixed(sale.getAvBidPrice(), 2)
        .fixed(sale.getAvOfferPrice(), 2)
        .fixed(sale.getAvSalePrice(), 2)
        .fixed(sale.getAvMonthsOnMarket(), 4)
        .integer(sale.getnBuyers())
        .integer(sale.getnBTLBuyers())
        .integer(sale.getnSellers())
        .integer(sale.getnNewSellers())
        .integer(sale.getnBTLSellers())
        .integer(sale.getnSales())
        .integer(hh.getnNonBTLBidsAboveExpAvSalePrice())
        .integer(hh.getnBTLBidsAboveExpAvSalePrice())
        .integer(sale.getnSalesToBTL())
        .integer(sale.getnSalesToFTB())
        // Rental market
        .fixed(rental.getHPI(), 4)
        .scientific(rental.getAnnualHPA(), 4)
        .fixed(rental.getAvBidPrice(), 2)
        .fixed(rental.getAvOfferPrice(), 2)
        .fixed(rental.getAvSalePrice(), 2)
        .fixed(rental.getAvMonthsOnMarket(), 4)
        .integer(rental.getnBuyers())
        .integer(rental.getnSellers())
        .integer(rental.getnSales())
        .fixed(rental.getExpAvFlowYield(), 4)
        // Credit
        .integer(credit.getnStockMortgages())
        .integer(credit.getnNewFTBMortgages())
        .integer(credit.getnNewFTBMortgagesToBTL())
        .integer(credit.getnNewHMMortgages())
        .integer(credit.getnNewBTLMortgages())
        .fixed(credit.getNewCreditToFTB(), 2)
        .fixed(credit.getNewCreditToHM(), 2)
        .fixed(credit.getNewCreditToBTL(), 2)
        .fixed(credit.getNewCreditTotal(), 2)
        .fixed(credit.getTotalBTLCredit() + credit.getTotalOOCredit(), 2)
        .fixed(credit.getInterestRate(), 6)
        // Household cash flows and wealth
        .fixed(hh.getNonHousingConsumption(), 2)
        .fixed(hh.getRentalCashOutflow(), 2)
        .fixed(hh.getDownpaymentCashOutflow(), 2)
        .fixed(hh.getMortgagePrincipalPayment(), 2)
        .fixed(hh.getMortgageInterestPayment(), 2)
        .fixed(hh.getTotalFinancialWealth(), 2)
        .fixed(hh.getTotalHousingNetWealth(), 2)
        .fixed(hh.getTotalHousingGrossWealth(), 2);
    outfile_ << '\n' << line.str();

    if (config_->recordQualityBandPrice) {
        FieldWriter prices;
        prices.integer(time);
        for (const double price : sale.getAvSalePricePerQuality()) prices.fixed(price, 2);
        qualityBandPriceFile_ << '\n' << prices.str();
    }
}

void Recorder::finishRun(bool lastRun) {
    if (config_->recordCoreIndicators && !lastRun) {
        for (auto& file : coreIndicatorFiles_) file << '\n';
    }
    outfile_.close();
    if (config_->recordQualityBandPrice) qualityBandPriceFile_.close();
}

void Recorder::finish() {
    if (!config_->recordCoreIndicators) return;
    for (auto& file : coreIndicatorFiles_) file.close();
}

}  // namespace housing::collectors
