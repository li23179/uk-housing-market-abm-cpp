#pragma once

/// @file
/// collectors.HousingMarketStats and RentalMarketStats: statistics of the sale and rental markets,
/// taken before clearing (bids and offers), during clearing (each transaction) and after it
/// (exponential averages of prices and months on the market, the house price index and its
/// growth, and, for rentals, occupancy and yields).
///
/// Java keeps the market in a field; here the market is passed to preClearingRecord and
/// postClearingRecord, so a run can build its statistics before its markets (the markets report
/// transactions to the statistics, and price buy-to-let offers from them).
///
/// Java tells new-build houses from households' by comparing the owner with Model.construction;
/// here an owner that is not a Household is the construction sector, the only other owner.

#include <cstdint>
#include <deque>
#include <vector>

#include "config/config.hpp"
#include "data/house_sale_market.hpp"
#include "housing/housing_market.hpp"
#include "housing/housing_market_record.hpp"
#include "housing/market_interfaces.hpp"

namespace housing {
class MortgageAgreement;
}

namespace housing::collectors {

class TransactionRecorder;

class HousingMarketStats : public housing::HousingMarketStatsView, public housing::TransactionSink {
public:
    /// Sale market statistics, starting from the reference prices per quality band.
    HousingMarketStats(const config::Config& config, const data::HouseSaleMarket& referencePrices,
                       const std::int32_t& time);

    /// Where transactions are written, if they are (Java: Model.transactionRecorder). Not owned.
    void setTransactionRecorder(TransactionRecorder* recorder) noexcept { transactionRecorder_ = recorder; }

    /// Start of a simulation: no sales, prices at their reference values, an HPI record of ones
    /// (a new object starts there; call init() only to restart a simulation on the same object).
    virtual void init();

    /// Record bids and offers before clearing, and reset this month's counters.
    void preClearingRecord(const housing::HousingMarket& market, std::int32_t currentTime);

    /// TransactionSink: count a completed transaction (and write it, if transactions are recorded).
    void recordTransaction(const housing::HouseBidderRecord& purchase, const housing::HouseOfferRecord& sale) override;

    /// After clearing: this month's sales, the exponential averages, the HPI and its growth, the
    /// relaxation of prices towards the reference prices, and the unsold new-build houses.
    virtual void postClearingRecord(const housing::HousingMarket& market);

    /// Quarter on quarter HPI growth, in percent.
    [[nodiscard]] double getQoQHousePriceGrowth() const;

    //----- Computed at initialisation -----//

    [[nodiscard]] const std::vector<double>& getReferencePricePerQuality() const noexcept { return referencePricePerQuality_; }
    [[nodiscard]] double getReferencePriceForQuality(std::int32_t quality) const override;

    //----- Computed before clearing -----//

    [[nodiscard]] std::int32_t getnBuyers() const noexcept { return nBuyers_; }
    [[nodiscard]] std::int32_t getnBTLBuyers() const noexcept { return nBTLBuyers_; }
    [[nodiscard]] std::int32_t getnSellers() const noexcept { return nSellers_; }
    [[nodiscard]] std::int32_t getnNewSellers() const noexcept { return nNewSellers_; }
    [[nodiscard]] std::int32_t getnBTLSellers() const noexcept { return nBTLSellers_; }
    [[nodiscard]] std::int32_t getnUnsoldNewBuild() const noexcept { return nUnsoldNewBuild_; }
    [[nodiscard]] const std::vector<double>& getOfferPrices() const noexcept { return offerPrices_; }
    [[nodiscard]] const std::vector<double>& getBidPrices() const noexcept { return bidPrices_; }

    //----- Computed after clearing -----//

    [[nodiscard]] std::int32_t getnSales() const;
    [[nodiscard]] const std::vector<std::int32_t>& getnSalesArray() const noexcept { return nSalesArray_; }
    [[nodiscard]] std::int32_t getnFTBSales() const noexcept { return nFTBSales_; }
    [[nodiscard]] std::int32_t getnBTLSales() const noexcept { return nBTLSales_; }
    [[nodiscard]] const std::vector<double>& getExpAvMonthsOnMarketPerQuality() const noexcept {
        return expAvMonthsOnMarketPerQuality_;
    }
    [[nodiscard]] double getExpAvMonthsOnMarketForQuality(std::int32_t quality) const;
    [[nodiscard]] const std::vector<std::int32_t>& getnSalesPerQuality() const noexcept { return nSalesPerQuality_; }
    [[nodiscard]] std::int32_t getnSalesForQuality(std::int32_t quality) const;
    [[nodiscard]] double getExpAvMonthsOnMarket() const noexcept { return expAvMonthsOnMarket_; }
    [[nodiscard]] const std::vector<double>& getExpAvSalePricePerQuality() const noexcept { return expAvSalePricePerQuality_; }
    [[nodiscard]] double getExpAvSalePriceForQuality(std::int32_t quality) const override;
    [[nodiscard]] double getExpAvSalePrice() const noexcept { return expAvSalePrice_; }
    [[nodiscard]] double getHPI() const override { return housePriceIndex_; }
    /// The last HPI_RECORD_LENGTH values of the HPI, oldest first.
    [[nodiscard]] const std::deque<double>& getHPIRecord() const noexcept { return hpiRecord_; }
    [[nodiscard]] double getAnnualHPA() const noexcept { return annualHousePriceAppreciation_; }
    [[nodiscard]] double getLongTermHPA() const override { return longTermHousePriceAppreciation_; }

    //----- Derived -----//

    [[nodiscard]] double getAvBidPrice() const;
    [[nodiscard]] double getAvOfferPrice() const;
    [[nodiscard]] double getAvSalePrice() const;
    [[nodiscard]] std::int32_t getnSalesToFTB() const noexcept { return nFTBSales_; }
    [[nodiscard]] std::int32_t getnSalesToBTL() const noexcept { return nBTLSales_; }
    [[nodiscard]] double getAvMonthsOnMarket() const;
    [[nodiscard]] std::vector<double> getAvSalePricePerQuality() const;
    [[nodiscard]] double getAvSalePriceForQuality(std::int32_t quality) const;
    [[nodiscard]] std::int32_t getMaxQualityForPrice(double price) const override;

protected:
    /// For RentalMarketStats: statistics of the rental market, from the reference rents.
    HousingMarketStats(const config::Config& config, const std::vector<double>& referencePrices,
                       const std::int32_t& time);

    /// Write a transaction to the recorder's sale or rental file.
    virtual void writeTransaction(TransactionRecorder& recorder, const housing::HouseBidderRecord& purchase,
                                  const housing::HouseOfferRecord& sale, const housing::MortgageAgreement* mortgage);

    [[nodiscard]] const config::Config& config() const noexcept { return *config_; }

private:
    [[nodiscard]] double housePriceAppreciation(std::int32_t nYears) const;
    [[nodiscard]] double getAvReferencePrice() const;
    [[nodiscard]] std::size_t quality(std::int32_t q) const;

    const config::Config* config_;
    const std::int32_t* time_;
    TransactionRecorder* transactionRecorder_ = nullptr;
    std::int32_t nQualities_;
    std::int32_t rollingWindow_;
    std::int32_t currentIndex_ = 0;

    std::vector<double> referencePricePerQuality_;

    // Before clearing
    std::int32_t nBuyers_ = 0;
    std::int32_t nBTLBuyers_ = 0;
    std::int32_t nSellers_ = 0;
    std::int32_t nNewSellers_ = 0;
    std::int32_t nBTLSellers_ = 0;
    double sumBidPrices_ = 0.0;
    double sumOfferPrices_ = 0.0;
    std::vector<double> offerPrices_;
    std::vector<double> bidPrices_;

    // Counters during clearing
    std::int32_t ftbSalesCount_ = 0;
    std::int32_t btlSalesCount_ = 0;
    double sumSoldReferencePriceCount_ = 0.0;
    double sumSoldPriceCount_ = 0.0;
    double sumMonthsOnMarketCount_ = 0.0;
    std::vector<double> sumMonthsOnMarketPerQualityCount_;
    std::vector<double> sumSalePricePerQualityCount_;
    std::vector<std::int32_t> nSalesPerQualityCount_;

    // After clearing (kept during the next clearing)
    std::vector<std::int32_t> nSalesArray_;
    std::int32_t nFTBSales_ = 0;
    std::int32_t nBTLSales_ = 0;
    std::int32_t nUnsoldNewBuild_ = 0;
    double sumSoldReferencePrice_ = 0.0;
    double sumSoldPrice_ = 0.0;
    double sumMonthsOnMarket_ = 0.0;
    std::vector<double> sumSalePricePerQuality_;
    std::vector<std::int32_t> nSalesPerQuality_;

    double expAvMonthsOnMarket_ = 0.0;
    std::vector<double> sumMonthsOnMarketPerQuality_;
    std::vector<double> expAvMonthsOnMarketPerQuality_;
    double expAvSalePrice_ = 0.0;
    std::vector<double> expAvSalePricePerQuality_;
    double housePriceIndex_ = 1.0;
    std::deque<double> hpiRecord_;
    double annualHousePriceAppreciation_ = 0.0;
    double longTermHousePriceAppreciation_ = 0.0;
};

/// collectors.RentalMarketStats: the rental market's statistics, plus occupancy and gross rental
/// yields per quality band, from the rents here and the sale prices of the sale market's statistics.
class RentalMarketStats : public HousingMarketStats, public housing::RentalMarketStatsView {
public:
    RentalMarketStats(const config::Config& config, const data::HouseSaleMarket& referencePrices,
                      const HousingMarketStats& housingMarketStats, const std::int32_t& time);

    /// As HousingMarketStats::init, plus full occupancy and yields at RENT_GROSS_YIELD.
    void init() override;
    void postClearingRecord(const housing::HousingMarket& market) override;

    [[nodiscard]] double getExpAvSalePriceForQuality(std::int32_t quality) const override {
        return HousingMarketStats::getExpAvSalePriceForQuality(quality);
    }
    [[nodiscard]] const std::vector<double>& getAvOccupancyPerQuality() const noexcept { return avOccupancyPerQuality_; }
    [[nodiscard]] double getAvOccupancyForQuality(std::int32_t quality) const override;
    [[nodiscard]] const std::vector<double>& getAvFlowYieldPerQuality() const noexcept { return avFlowYieldPerQuality_; }
    [[nodiscard]] double getAvFlowYieldForQuality(std::int32_t quality) const;
    [[nodiscard]] double getAvFlowYield() const noexcept { return avFlowYield_; }
    [[nodiscard]] double getExpAvFlowYield() const override { return expAvFlowYield_; }

protected:
    void writeTransaction(TransactionRecorder& recorder, const housing::HouseBidderRecord& purchase,
                          const housing::HouseOfferRecord& sale, const housing::MortgageAgreement* mortgage) override;

private:
    void initYields();
    const HousingMarketStats* housingMarketStats_;
    std::vector<double> avOccupancyPerQuality_;
    std::vector<double> avFlowYieldPerQuality_;
    double avFlowYield_ = 0.0;
    double expAvFlowYield_ = 0.0;
};

/// What a run's offer records read to price buy-to-let investments (Java: Model.rentalMarketStats
/// and Model.housingMarketStats, read by HouseOfferRecord).
class MarketStatsYields : public housing::OfferYieldSource {
public:
    MarketStatsYields(const HousingMarketStats& housingMarketStats, const RentalMarketStats& rentalMarketStats) noexcept
        : housingMarketStats_(&housingMarketStats), rentalMarketStats_(&rentalMarketStats) {}
    [[nodiscard]] double getAvFlowYieldForQuality(std::int32_t quality) const override {
        return rentalMarketStats_->getAvFlowYieldForQuality(quality);
    }
    [[nodiscard]] double getExpAvSalePriceForQuality(std::int32_t quality) const override {
        return housingMarketStats_->getExpAvSalePriceForQuality(quality);
    }

private:
    const HousingMarketStats* housingMarketStats_;
    const RentalMarketStats* rentalMarketStats_;
};

}  // namespace housing::collectors
