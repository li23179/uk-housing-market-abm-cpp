#pragma once

/// @file
/// What the agents need from the markets, and what agents and markets need from the statistics
/// collectors (implemented in src/collectors). Java reaches them through static fields of Model
/// (Model.houseSaleMarket, Model.housingMarketStats, ...); here each run hands its agents and
/// markets references to these interfaces, and tests hand them fakes.

#include <cstdint>

namespace housing {

class House;
class HouseBidderRecord;
class HouseOfferRecord;
class Household;
class MortgageAgreement;
struct Borrower;

/// The calls agents make on a sale or rental market (housing.HousingMarket).
class HousingMarketPort {
public:
    virtual ~HousingMarketPort() = default;
    /// List a house; the market keeps the record and points the house at it.
    virtual HouseOfferRecord& offer(House& house, double price, bool BTLOffer) = 0;
    /// Change a listing's price.
    virtual void updateOffer(HouseOfferRecord& offer, double newPrice) = 0;
    /// Withdraw a listing; the record is invalid afterwards.
    virtual void removeOffer(HouseOfferRecord& offer) = 0;
    /// Bid for a house this month (BTLBid: an investor's bid for an investment property).
    virtual void bid(Household& buyer, double price, bool BTLBid, double desiredDownPayment) = 0;
};

/// Where a market reports each completed transaction: collectors.HousingMarketStats (sales) or
/// RentalMarketStats (lettings).recordTransaction. Called after both sides have completed it and,
/// for a sale, before the house changes owner.
class TransactionSink {
public:
    virtual ~TransactionSink() = default;
    /// One completed sale or letting: the winning bid and the offer, at the final price.
    virtual void recordTransaction(const HouseBidderRecord& purchase, const HouseOfferRecord& sale) = 0;
};

/// What agents read from collectors.HousingMarketStats (the sale market's statistics).
class HousingMarketStatsView {
public:
    virtual ~HousingMarketStatsView() = default;
    /// Reference price of a quality band, from the input data.
    [[nodiscard]] virtual double getReferencePriceForQuality(std::int32_t quality) const = 0;
    /// Exponential average sale price of a quality band (agents' estimate of a house's value).
    [[nodiscard]] virtual double getExpAvSalePriceForQuality(std::int32_t quality) const = 0;
    /// House price index.
    [[nodiscard]] virtual double getHPI() const = 0;
    /// Annualised long-term house price appreciation (agents' price expectations).
    [[nodiscard]] virtual double getLongTermHPA() const = 0;
    /// The best quality a buyer could expect for this price, or -1 if none is affordable.
    [[nodiscard]] virtual std::int32_t getMaxQualityForPrice(double price) const = 0;
};

/// What agents read from collectors.RentalMarketStats.
class RentalMarketStatsView {
public:
    virtual ~RentalMarketStatsView() = default;
    /// Expected average monthly rent for a quality band.
    [[nodiscard]] virtual double getExpAvSalePriceForQuality(std::int32_t quality) const = 0;
    /// Exponential average gross rental yield (investors' expected rental return).
    [[nodiscard]] virtual double getExpAvFlowYield() const = 0;
    /// Fraction of time a house of this quality band is let.
    [[nodiscard]] virtual double getAvOccupancyForQuality(std::int32_t quality) const = 0;
};

/// What households report to collectors.HouseholdStats.
class HouseholdStatsSink {
public:
    virtual ~HouseholdStatsSink() = default;
    /// A home buyer's bid price: counted if at least the average price of the lowest quality band.
    virtual void countNonBTLBidsAboveExpAvSalePrice(double price) = 0;
    /// An investor's bid price: counted in the same way.
    virtual void countBTLBidsAboveExpAvSalePrice(double price) = 0;
    /// Add to this month's non-housing consumption (essential plus non-essential).
    virtual void addNonHousingConsumption(double amount) = 0;
    /// Add to this month's rent paid.
    virtual void addRentalCashOutflow(double amount) = 0;
    /// Add to this month's down payments.
    virtual void addDownpaymentCashOutflow(double amount) = 0;
    /// Add to this month's mortgage principal repaid.
    virtual void addMortgagePrincipalPayment(double amount) = 0;
    /// Add to this month's mortgage interest paid.
    virtual void addMortgageInterestPayment(double amount) = 0;
};

/// What the bank reports to collectors.CreditSupply.
class CreditSupplySink {
public:
    virtual ~CreditSupplySink() = default;
    /// A new mortgage with a positive principal (Java passes the household; collectors.CreditSupply
    /// reads its annual gross employment income and whether it is a buy-to-let investor).
    virtual void recordLoan(const Borrower& borrower, const MortgageAgreement& mortgage) = 0;
};

}  // namespace housing
