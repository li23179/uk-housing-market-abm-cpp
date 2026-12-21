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

/// collectors.HousingMarketStats: the sale market's statistics.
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

    /// Reference price (or rent) of each quality band, from the input data.
    [[nodiscard]] const std::vector<double>& getReferencePricePerQuality() const noexcept { return referencePricePerQuality_; }
    /// Reference price (or rent) of one quality band.
    [[nodiscard]] double getReferencePriceForQuality(std::int32_t quality) const override;

    //----- Computed before clearing -----//

    /// Number of bids this month.
    [[nodiscard]] std::int32_t getnBuyers() const noexcept { return nBuyers_; }
    /// Bids this month from property investors who already have a home.
    [[nodiscard]] std::int32_t getnBTLBuyers() const noexcept { return nBTLBuyers_; }
    /// Number of offers on the market this month.
    [[nodiscard]] std::int32_t getnSellers() const noexcept { return nSellers_; }
    /// Offers first listed this month.
    [[nodiscard]] std::int32_t getnNewSellers() const noexcept { return nNewSellers_; }
    /// Offers whose owner is a property investor.
    [[nodiscard]] std::int32_t getnBTLSellers() const noexcept { return nBTLSellers_; }
    /// New-build offers (owned by the construction sector) still unsold after clearing.
    [[nodiscard]] std::int32_t getnUnsoldNewBuild() const noexcept { return nUnsoldNewBuild_; }

    //----- Computed after clearing -----//

    /// Sales (or lettings) this month.
    [[nodiscard]] std::int32_t getnSales() const;
    /// Sales in each of the last ROLLING_WINDOW_SIZE_FOR_CORE_INDICATORS months, indexed by month
    /// modulo the window (for the core indicators).
    [[nodiscard]] const std::vector<std::int32_t>& getnSalesArray() const noexcept { return nSalesArray_; }
    /// Sales this month financed by a first-time buyer mortgage.
    [[nodiscard]] std::int32_t getnFTBSales() const noexcept { return nFTBSales_; }
    /// Sales this month financed by a buy-to-let mortgage.
    [[nodiscard]] std::int32_t getnBTLSales() const noexcept { return nBTLSales_; }
    /// Exponential average of months on the market before sale, per quality band.
    [[nodiscard]] const std::vector<double>& getExpAvMonthsOnMarketPerQuality() const noexcept {
        return expAvMonthsOnMarketPerQuality_;
    }
    /// Exponential average of months on the market before sale, for one quality band.
    [[nodiscard]] double getExpAvMonthsOnMarketForQuality(std::int32_t quality) const;
    /// Sales this month per quality band.
    [[nodiscard]] const std::vector<std::int32_t>& getnSalesPerQuality() const noexcept { return nSalesPerQuality_; }
    /// Sales this month in one quality band.
    [[nodiscard]] std::int32_t getnSalesForQuality(std::int32_t quality) const;
    /// Exponential average of months on the market before sale, over all sales.
    [[nodiscard]] double getExpAvMonthsOnMarket() const noexcept { return expAvMonthsOnMarket_; }
    /// Exponential average sale price per quality band, relaxed towards HPI x reference price.
    [[nodiscard]] const std::vector<double>& getExpAvSalePricePerQuality() const noexcept { return expAvSalePricePerQuality_; }
    /// Exponential average sale price of one quality band (what agents use as a house's value).
    [[nodiscard]] double getExpAvSalePriceForQuality(std::int32_t quality) const override;
    /// Exponential average sale price over all sales.
    [[nodiscard]] double getExpAvSalePrice() const noexcept { return expAvSalePrice_; }
    /// House price index: this month's sale prices over their quality bands' reference prices
    /// (kept from last month if nothing sold).
    [[nodiscard]] double getHPI() const override { return housePriceIndex_; }
    /// The last HPI_RECORD_LENGTH values of the HPI, oldest first.
    [[nodiscard]] const std::deque<double>& getHPIRecord() const noexcept { return hpiRecord_; }
    /// Annual house price appreciation, from the last quarter against the same quarter a year earlier.
    [[nodiscard]] double getAnnualHPA() const noexcept { return annualHousePriceAppreciation_; }
    /// Annualised house price appreciation over HPA_YEARS_TO_CHECK years (agents' price expectations).
    [[nodiscard]] double getLongTermHPA() const override { return longTermHousePriceAppreciation_; }

    //----- Derived -----//

    /// Mean bid price this month (0 without bids).
    [[nodiscard]] double getAvBidPrice() const;
    /// Mean offer price this month (0 without offers).
    [[nodiscard]] double getAvOfferPrice() const;
    /// Mean sale price this month (0 without sales).
    [[nodiscard]] double getAvSalePrice() const;
    /// Mean months on the market of this month's sales (0 without sales).
    [[nodiscard]] double getAvMonthsOnMarket() const;
    /// Mean sale price this month per quality band (0 for a band without sales).
    [[nodiscard]] std::vector<double> getAvSalePricePerQuality() const;
    /// Mean sale price this month in one quality band (0 without sales).
    [[nodiscard]] double getAvSalePriceForQuality(std::int32_t quality) const;
    /// Highest quality band whose exponential average price is at most `price`, or -1 if none is.
    [[nodiscard]] std::int32_t getMaxQualityForPrice(double price) const override;

protected:
    /// For RentalMarketStats: statistics of the rental market, from the reference rents.
    HousingMarketStats(const config::Config& config, const std::vector<double>& referencePrices,
                       const std::int32_t& time);

    /// Write a transaction to the recorder's sale or rental file.
    virtual void writeTransaction(TransactionRecorder& recorder, const housing::HouseBidderRecord& purchase,
                                  const housing::HouseOfferRecord& sale, const housing::MortgageAgreement* mortgage);

    /// The run's configuration.
    [[nodiscard]] const config::Config& config() const noexcept { return *config_; }

private:
    /// Annualised growth of the last quarter's HPI over the same quarter nYears earlier.
    [[nodiscard]] double housePriceAppreciation(std::int32_t nYears) const;
    /// Sum of the HPI over the three months ending `monthsBack` months before the latest one.
    [[nodiscard]] double quarterHPI(std::int32_t monthsBack) const;
    /// Mean of the reference prices over the quality bands.
    [[nodiscard]] double getAvReferencePrice() const;
    /// A quality band as an index into the per-quality vectors.
    [[nodiscard]] static std::size_t quality(std::int32_t q) noexcept { return static_cast<std::size_t>(q); }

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
    /// Rental statistics from the reference rents; yields use the sale market's prices.
    RentalMarketStats(const config::Config& config, const data::HouseSaleMarket& referencePrices,
                      const HousingMarketStats& housingMarketStats, const std::int32_t& time);

    /// As HousingMarketStats::init, plus full occupancy and yields at RENT_GROSS_YIELD.
    void init() override;
    /// As HousingMarketStats::postClearingRecord, plus occupancy and gross yields per quality band.
    void postClearingRecord(const housing::HousingMarket& market) override;

    /// Exponential average rent of one quality band (RentalMarketStatsView needs it too).
    [[nodiscard]] double getExpAvSalePriceForQuality(std::int32_t quality) const override {
        return HousingMarketStats::getExpAvSalePriceForQuality(quality);
    }
    /// Fraction of time let, per quality band: average tenancy / (tenancy + months on the market).
    [[nodiscard]] const std::vector<double>& getAvOccupancyPerQuality() const noexcept { return avOccupancyPerQuality_; }
    /// Fraction of time let, for one quality band.
    [[nodiscard]] double getAvOccupancyForQuality(std::int32_t quality) const override;
    /// Gross rental yield per quality band: annual rent x occupancy / sale price.
    [[nodiscard]] const std::vector<double>& getAvFlowYieldPerQuality() const noexcept { return avFlowYieldPerQuality_; }
    /// Gross rental yield of one quality band.
    [[nodiscard]] double getAvFlowYieldForQuality(std::int32_t quality) const;
    /// Gross rental yield averaged over this month's lettings (kept if there were none).
    [[nodiscard]] double getAvFlowYield() const noexcept { return avFlowYield_; }
    /// Exponential average of the gross rental yield (investors' expected rental return).
    [[nodiscard]] double getExpAvFlowYield() const override { return expAvFlowYield_; }

protected:
    /// Write a letting to the recorder's rental file.
    void writeTransaction(TransactionRecorder& recorder, const housing::HouseBidderRecord& purchase,
                          const housing::HouseOfferRecord& sale, const housing::MortgageAgreement* mortgage) override;

private:
    /// Full occupancy and RENT_GROSS_YIELD everywhere, as at the start of a simulation.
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
    /// Read from the two statistics objects (not owned; they must outlive this).
    MarketStatsYields(const HousingMarketStats& housingMarketStats, const RentalMarketStats& rentalMarketStats) noexcept
        : housingMarketStats_(&housingMarketStats), rentalMarketStats_(&rentalMarketStats) {}
    /// The rental market's gross yield for a quality band.
    [[nodiscard]] double getAvFlowYieldForQuality(std::int32_t quality) const override {
        return rentalMarketStats_->getAvFlowYieldForQuality(quality);
    }
    /// The sale market's exponential average price for a quality band.
    [[nodiscard]] double getExpAvSalePriceForQuality(std::int32_t quality) const override {
        return housingMarketStats_->getExpAvSalePriceForQuality(quality);
    }

private:
    const HousingMarketStats* housingMarketStats_;
    const RentalMarketStats* rentalMarketStats_;
};

}  // namespace housing::collectors
