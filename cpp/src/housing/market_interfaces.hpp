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
    virtual void updateOffer(HouseOfferRecord& offer, double newPrice) = 0;
    /// Withdraw a listing; the record is invalid afterwards.
    virtual void removeOffer(HouseOfferRecord& offer) = 0;
    virtual void bid(Household& buyer, double price, bool BTLBid, double desiredDownPayment) = 0;
};

/// Where a market reports each completed transaction: collectors.HousingMarketStats (sales) or
/// RentalMarketStats (lettings).recordTransaction. Called after both sides have completed it and,
/// for a sale, before the house changes owner.
class TransactionSink {
public:
    virtual ~TransactionSink() = default;
    virtual void recordTransaction(const HouseBidderRecord& purchase, const HouseOfferRecord& sale) = 0;
};

/// What agents read from collectors.HousingMarketStats (the sale market's statistics).
class HousingMarketStatsView {
public:
    virtual ~HousingMarketStatsView() = default;
    [[nodiscard]] virtual double getReferencePriceForQuality(std::int32_t quality) const = 0;
    [[nodiscard]] virtual double getExpAvSalePriceForQuality(std::int32_t quality) const = 0;
    [[nodiscard]] virtual double getHPI() const = 0;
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
    [[nodiscard]] virtual double getExpAvFlowYield() const = 0;
    [[nodiscard]] virtual double getAvOccupancyForQuality(std::int32_t quality) const = 0;
};

/// What households report to collectors.HouseholdStats.
class HouseholdStatsSink {
public:
    virtual ~HouseholdStatsSink() = default;
    virtual void countNonBTLBidsAboveExpAvSalePrice(double price) = 0;
    virtual void countBTLBidsAboveExpAvSalePrice(double price) = 0;
    virtual void addNonHousingConsumption(double amount) = 0;
    virtual void addRentalCashOutflow(double amount) = 0;
    virtual void addDownpaymentCashOutflow(double amount) = 0;
    virtual void addMortgagePrincipalPayment(double amount) = 0;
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
