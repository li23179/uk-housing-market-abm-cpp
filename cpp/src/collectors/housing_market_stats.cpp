#include "collectors/housing_market_stats.hpp"

#include <algorithm>
#include <cmath>

#include "collectors/transaction_recorder.hpp"
#include "housing/agents/household.hpp"
#include "housing/contracts/house.hpp"

namespace housing::collectors {

using housing::HouseBidderRecord;
using housing::HouseOfferRecord;
using housing::Household;
using housing::HousingMarket;

HousingMarketStats::HousingMarketStats(const config::Config& config, const data::HouseSaleMarket& referencePrices,
                                       const std::int32_t& time)
    : HousingMarketStats(config, referencePrices.getReferencePricePerQuality(), time) {}

HousingMarketStats::HousingMarketStats(const config::Config& config, const std::vector<double>& referencePrices,
                                       const std::int32_t& time)
    : config_(&config),
      time_(&time),
      nQualities_(config.derivedParams.N_QUALITIES),
      rollingWindow_(config.ROLLING_WINDOW_SIZE_FOR_CORE_INDICATORS),
      referencePricePerQuality_(referencePrices.begin(), referencePrices.begin() + config.derivedParams.N_QUALITIES),
      nSalesArray_(static_cast<std::size_t>(config.ROLLING_WINDOW_SIZE_FOR_CORE_INDICATORS), 0) {
    HousingMarketStats::init();
}

//----- Initialisation -----//

void HousingMarketStats::init() {
    const auto n = static_cast<std::size_t>(nQualities_);
    nBuyers_ = 0;
    nSellers_ = 0;
    nUnsoldNewBuild_ = 0;
    sumBidPrices_ = 0.0;
    sumOfferPrices_ = 0.0;

    std::fill(nSalesArray_.begin(), nSalesArray_.end(), 0);
    nFTBSales_ = 0;
    nBTLSales_ = 0;
    sumSoldReferencePrice_ = 0.0;
    sumSoldPrice_ = 0.0;
    sumMonthsOnMarket_ = 0.0;
    sumSalePricePerQuality_.assign(n, 0.0);
    nSalesPerQuality_.assign(n, 0);

    expAvMonthsOnMarket_ = 0.0;
    sumMonthsOnMarketPerQuality_.assign(n, 0.0);
    expAvMonthsOnMarketPerQuality_.assign(n, 0.0);
    expAvSalePrice_ = getAvReferencePrice();
    expAvSalePricePerQuality_ = referencePricePerQuality_;
    housePriceIndex_ = 1.0;
    hpiRecord_.assign(static_cast<std::size_t>(config_->derivedParams.HPI_RECORD_LENGTH), 1.0);
    annualHousePriceAppreciation_ = housePriceAppreciation(1);
    longTermHousePriceAppreciation_ = housePriceAppreciation(config_->HPA_YEARS_TO_CHECK);
}

//----- Before clearing -----//

void HousingMarketStats::preClearingRecord(const HousingMarket& market, std::int32_t currentTime) {
    const auto n = static_cast<std::size_t>(nQualities_);
    currentIndex_ = currentTime % rollingWindow_;
    // Reset the counters used during clearing
    nSalesArray_[static_cast<std::size_t>(currentIndex_)] = 0;
    ftbSalesCount_ = 0;
    btlSalesCount_ = 0;
    sumSoldReferencePriceCount_ = 0.0;
    sumSoldPriceCount_ = 0.0;
    sumMonthsOnMarketCount_ = 0.0;
    sumMonthsOnMarketPerQualityCount_.assign(n, 0.0);
    sumSalePricePerQualityCount_.assign(n, 0.0);
    nSalesPerQualityCount_.assign(n, 0);

    // Buyers, and buy-to-let buyers (investors who already have a home)
    nBuyers_ = static_cast<std::int32_t>(market.getBids().size());
    nBTLBuyers_ = 0;
    for (const HouseBidderRecord* bid : market.getBids()) {
        if (bid->getBidder()->behaviour().isPropertyInvestor() && bid->getBidder()->getHome() != nullptr) ++nBTLBuyers_;
    }
    // Sellers, new sellers, and sellers who are investors
    nSellers_ = market.getOffersPQ().size();
    nNewSellers_ = 0;
    nBTLSellers_ = 0;
    for (const housing::HousingMarketRecord* element : market.getOffersPQ()) {
        const auto& offer = static_cast<const HouseOfferRecord&>(*element);
        if (offer.gettInitialListing() == *time_) ++nNewSellers_;
        if (const auto* h = dynamic_cast<const Household*>(offer.getHouse().owner); h != nullptr) {
            if (h->behaviour().isPropertyInvestor()) ++nBTLSellers_;
        }
    }

    // Sums of bid and offer prices
    sumBidPrices_ = 0.0;
    sumOfferPrices_ = 0.0;
    for (const HouseBidderRecord* bid : market.getBids()) sumBidPrices_ += bid->getPrice();
    for (const housing::HousingMarketRecord* sale : market.getOffersPQ()) sumOfferPrices_ += sale->getPrice();
}

//----- During clearing -----//

void HousingMarketStats::recordTransaction(const HouseBidderRecord& purchase, const HouseOfferRecord& sale) {
    const std::size_t q = quality(sale.getQuality());
    sumMonthsOnMarketCount_ += *time_ - sale.gettInitialListing();
    sumMonthsOnMarketPerQualityCount_[q] += *time_ - sale.gettInitialListing();
    sumSalePricePerQualityCount_[q] += sale.getPrice();
    nSalesPerQualityCount_[q]++;
    sumSoldReferencePriceCount_ += referencePricePerQuality_[q];
    sumSoldPriceCount_ += sale.getPrice();
    nSalesArray_[static_cast<std::size_t>(currentIndex_)] += 1;
    const housing::MortgageAgreement* mortgage = purchase.getBidder()->mortgageFor(sale.getHouse());
    if (mortgage != nullptr) {
        if (mortgage->isFirstTimeBuyer) {
            ftbSalesCount_ += 1;
        } else if (mortgage->isBuyToLet) {
            btlSalesCount_ += 1;
        }
    }
    if (transactionRecorder_ != nullptr) writeTransaction(*transactionRecorder_, purchase, sale, mortgage);
}

void HousingMarketStats::writeTransaction(TransactionRecorder& recorder, const HouseBidderRecord& purchase,
                                          const HouseOfferRecord& sale, const housing::MortgageAgreement* mortgage) {
    recorder.recordSaleTransaction(purchase, sale, mortgage);
}

//----- After clearing -----//

void HousingMarketStats::postClearingRecord(const HousingMarket& market) {
    const double smoothing = config_->derivedParams.SMOOTHING_FACTOR;
    const std::int32_t nSales = nSalesArray_[static_cast<std::size_t>(currentIndex_)];
    // This month's counts become the values kept during the next clearing
    nFTBSales_ = ftbSalesCount_;
    nBTLSales_ = btlSalesCount_;
    sumSoldReferencePrice_ = sumSoldReferencePriceCount_;
    sumSoldPrice_ = sumSoldPriceCount_;
    sumMonthsOnMarket_ = sumMonthsOnMarketCount_;
    sumMonthsOnMarketPerQuality_ = sumMonthsOnMarketPerQualityCount_;
    nSalesPerQuality_ = nSalesPerQualityCount_;
    sumSalePricePerQuality_ = sumSalePricePerQualityCount_;
    // Exponential averages of months on the market and prices (only if there were sales)
    if (nSales > 0) {
        expAvMonthsOnMarket_ = smoothing * sumMonthsOnMarket_ / nSales + (1.0 - smoothing) * expAvMonthsOnMarket_;
        expAvSalePrice_ = smoothing * sumSoldPrice_ / nSales + (1.0 - smoothing) * expAvSalePrice_;
    }
    for (std::size_t q = 0; q < static_cast<std::size_t>(nQualities_); ++q) {
        if (nSalesPerQuality_[q] > 0) {
            expAvSalePricePerQuality_[q] = smoothing * sumSalePricePerQuality_[q] / nSalesPerQuality_[q]
                                           + (1.0 - smoothing) * expAvSalePricePerQuality_[q];
            expAvMonthsOnMarketPerQuality_[q] = smoothing * sumMonthsOnMarketPerQuality_[q] / nSalesPerQuality_[q]
                                                + (1.0 - smoothing) * expAvMonthsOnMarketPerQuality_[q];
        }
    }
    // House price index (only if there were sales), its record, and its growth
    if (nSales > 0) housePriceIndex_ = sumSoldPrice_ / sumSoldReferencePrice_;
    hpiRecord_.push_back(housePriceIndex_);
    if (hpiRecord_.size() > static_cast<std::size_t>(config_->derivedParams.HPI_RECORD_LENGTH)) hpiRecord_.pop_front();
    annualHousePriceAppreciation_ = housePriceAppreciation(1);
    longTermHousePriceAppreciation_ = housePriceAppreciation(config_->HPA_YEARS_TO_CHECK);
    // Relax prices towards the reference prices scaled by the HPI (appendix A3)
    const double decay = config_->MARKET_AVERAGE_PRICE_DECAY;
    for (std::size_t q = 0; q < static_cast<std::size_t>(nQualities_); ++q) {
        expAvSalePricePerQuality_[q] = decay * expAvSalePricePerQuality_[q]
                                       + (1.0 - decay) * (housePriceIndex_ * referencePricePerQuality_[q]);
    }
    // New-build houses still unsold
    nUnsoldNewBuild_ = 0;
    for (const housing::HousingMarketRecord* sale : market.getOffersPQ()) {
        if (dynamic_cast<const Household*>(static_cast<const HouseOfferRecord&>(*sale).getHouse().owner) == nullptr) {
            ++nUnsoldNewBuild_;
        }
    }
}

double HousingMarketStats::quarterHPI(std::int32_t monthsBack) const {
    // The record always holds HPI_RECORD_LENGTH values, the latest last
    const auto last = static_cast<std::int32_t>(config_->derivedParams.HPI_RECORD_LENGTH) - 1 - monthsBack;
    const auto at = [this](std::int32_t i) { return hpiRecord_.at(static_cast<std::size_t>(i)); };
    return at(last) + at(last - 1) + at(last - 2);
}

double HousingMarketStats::housePriceAppreciation(std::int32_t nYears) const {
    // Geometric mean growth of the last quarter's HPI over the same quarter nYears earlier
    const double HPI = quarterHPI(0);
    const double oldHPI = quarterHPI(nYears * config_->constants.MONTHS_IN_YEAR);
    return std::pow(HPI / oldHPI, 1.0 / nYears) - 1.0;
}

double HousingMarketStats::getQoQHousePriceGrowth() const {
    const double HPI = quarterHPI(0);
    const double oldHPI = quarterHPI(3);
    return 100.0 * (HPI - oldHPI) / oldHPI;
}

//----- Getters -----//

double HousingMarketStats::getReferencePriceForQuality(std::int32_t q) const {
    return referencePricePerQuality_.at(quality(q));
}

std::int32_t HousingMarketStats::getnSales() const {
    return nSalesArray_[static_cast<std::size_t>(currentIndex_)];
}

double HousingMarketStats::getExpAvMonthsOnMarketForQuality(std::int32_t q) const {
    return expAvMonthsOnMarketPerQuality_.at(quality(q));
}

std::int32_t HousingMarketStats::getnSalesForQuality(std::int32_t q) const {
    return nSalesPerQuality_.at(quality(q));
}

double HousingMarketStats::getExpAvSalePriceForQuality(std::int32_t q) const {
    return expAvSalePricePerQuality_.at(quality(q));
}

double HousingMarketStats::getAvBidPrice() const {
    return nBuyers_ > 0 ? sumBidPrices_ / nBuyers_ : 0.0;
}

double HousingMarketStats::getAvOfferPrice() const {
    return nSellers_ > 0 ? sumOfferPrices_ / nSellers_ : 0.0;
}

double HousingMarketStats::getAvSalePrice() const {
    const std::int32_t nSales = getnSales();
    return nSales > 0 ? sumSoldPrice_ / nSales : 0.0;
}

double HousingMarketStats::getAvMonthsOnMarket() const {
    const std::int32_t nSales = getnSales();
    return nSales > 0 ? sumMonthsOnMarket_ / nSales : 0.0;
}

std::vector<double> HousingMarketStats::getAvSalePricePerQuality() const {
    std::vector<double> avSalePricePerQuality(static_cast<std::size_t>(nQualities_), 0.0);
    for (std::int32_t q = 0; q < nQualities_; ++q) avSalePricePerQuality[quality(q)] = getAvSalePriceForQuality(q);
    return avSalePricePerQuality;
}

double HousingMarketStats::getAvSalePriceForQuality(std::int32_t q) const {
    const std::size_t i = quality(q);
    return nSalesPerQuality_.at(i) > 0 ? sumSalePricePerQuality_[i] / nSalesPerQuality_[i] : 0.0;
}

std::int32_t HousingMarketStats::getMaxQualityForPrice(double price) const {
    std::int32_t q = nQualities_ - 1;
    while (q >= 0 && getExpAvSalePriceForQuality(q) > price) --q;
    return q;
}

double HousingMarketStats::getAvReferencePrice() const {
    double avReferencePrice = 0.0;
    for (const double price : referencePricePerQuality_) avReferencePrice += price;
    return avReferencePrice / static_cast<double>(referencePricePerQuality_.size());
}

//----- RentalMarketStats -----//

RentalMarketStats::RentalMarketStats(const config::Config& config, const data::HouseSaleMarket& referencePrices,
                                     const HousingMarketStats& housingMarketStats, const std::int32_t& time)
    : HousingMarketStats(config, referencePrices.getReferenceRentalPricePerQuality(), time),
      housingMarketStats_(&housingMarketStats) {
    // The base constructor has initialised the market statistics, with the rents
    initYields();
}

void RentalMarketStats::init() {
    HousingMarketStats::init();
    initYields();
}

void RentalMarketStats::initYields() {
    const auto n = static_cast<std::size_t>(config().derivedParams.N_QUALITIES);
    avOccupancyPerQuality_.assign(n, 1.0);
    avFlowYieldPerQuality_.assign(n, config().RENT_GROSS_YIELD);
    avFlowYield_ = config().RENT_GROSS_YIELD;
    expAvFlowYield_ = config().RENT_GROSS_YIELD;
}

void RentalMarketStats::postClearingRecord(const HousingMarket& market) {
    HousingMarketStats::postClearingRecord(market);
    const config::Config& c = config();
    double avFlowYieldCount = 0.0;
    for (std::int32_t q = 0; q < c.derivedParams.N_QUALITIES; ++q) {
        const auto i = static_cast<std::size_t>(q);
        // Fraction of time occupied, from the average tenancy and the months spent on the market
        avOccupancyPerQuality_[i] = c.derivedParams.TENANCY_LENGTH_AVERAGE
                                    / (c.derivedParams.TENANCY_LENGTH_AVERAGE + getExpAvMonthsOnMarketForQuality(q));
        // Gross rental yield (kept if there is no sale price)
        if (housingMarketStats_->getExpAvSalePriceForQuality(q) > 0) {
            avFlowYieldPerQuality_[i] = getExpAvSalePriceForQuality(q) * c.constants.MONTHS_IN_YEAR
                                        * avOccupancyPerQuality_[i] / housingMarketStats_->getExpAvSalePriceForQuality(q);
        }
        avFlowYieldCount += avFlowYieldPerQuality_[i] * getnSalesForQuality(q);
    }
    // Without new lettings the average yield keeps its value
    if (getnSales() > 0) avFlowYield_ = avFlowYieldCount / getnSales();
    expAvFlowYield_ = c.derivedParams.SMOOTHING_FACTOR * avFlowYield_
                      + (1.0 - c.derivedParams.SMOOTHING_FACTOR) * expAvFlowYield_;
}

double RentalMarketStats::getAvOccupancyForQuality(std::int32_t q) const {
    return avOccupancyPerQuality_.at(static_cast<std::size_t>(q));
}

double RentalMarketStats::getAvFlowYieldForQuality(std::int32_t q) const {
    return avFlowYieldPerQuality_.at(static_cast<std::size_t>(q));
}

void RentalMarketStats::writeTransaction(TransactionRecorder& recorder, const HouseBidderRecord& purchase,
                                         const HouseOfferRecord& sale, const housing::MortgageAgreement* /*mortgage*/) {
    recorder.recordRentalTransaction(purchase, sale);
}

}  // namespace housing::collectors
