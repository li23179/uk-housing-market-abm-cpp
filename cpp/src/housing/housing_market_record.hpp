#pragma once

/// @file
/// housing.HousingMarketRecord, HouseOfferRecord and HouseBidderRecord: the market's records of
/// offers (a house for sale or rent) and bids (a household wanting one), and the orderings the
/// markets' priority queues use.
///
/// Java numbers records from a static counter (id_pool++, so the first record is 0) reset at the
/// start of each simulation; the id breaks ties so that the queues' order is repeatable. Here the
/// id is passed in by whoever creates the records for a run.
///
/// All pointers are non-owning.

#include <compare>
#include <cstdint>
#include <vector>

namespace housing {

class House;
class Household;
class HouseBidderRecord;

/// Numbers the market records of one run (Java: HousingMarketRecord's static id_pool, reset for
/// each simulation). Offers and bids, on both markets, share one sequence starting at 0.
class RecordIdPool {
public:
    /// The next id: 0, 1, 2, ...
    [[nodiscard]] std::int32_t next() noexcept { return next_++; }

private:
    std::int32_t next_ = 0;
};

/// A record on a market, offer or bid: an id and a price.
class HousingMarketRecord {
public:
    /// A record with this id and price.
    HousingMarketRecord(std::int32_t id, double price) noexcept : price_(price), id_(id) {}
    virtual ~HousingMarketRecord() = default;

    /// Comparators for a price-quality PriorityQueue2D (X = price, Y = quality).
    struct PQComparator {
        /// Cheaper first; for equal prices, HIGHER quality first; then lower id first.
        [[nodiscard]] std::partial_ordering XYCompare(const HousingMarketRecord* arg0, const HousingMarketRecord* arg1) const;
        /// By price only.
        [[nodiscard]] std::partial_ordering XCompare(const HousingMarketRecord* arg0, const HousingMarketRecord* arg1) const;
        /// By quality only.
        [[nodiscard]] std::partial_ordering YCompare(const HousingMarketRecord* arg0, const HousingMarketRecord* arg1) const;
    };

    /// Comparators for a price-yield PriorityQueue2D (X = price, Y = yield).
    struct PYComparator {
        /// Cheaper first; for equal prices, HIGHER yield first; then lower id first.
        [[nodiscard]] std::partial_ordering XYCompare(const HousingMarketRecord* arg0, const HousingMarketRecord* arg1) const;
        /// By price only.
        [[nodiscard]] std::partial_ordering XCompare(const HousingMarketRecord* arg0, const HousingMarketRecord* arg1) const;
        /// By yield only.
        [[nodiscard]] std::partial_ordering YCompare(const HousingMarketRecord* arg0, const HousingMarketRecord* arg1) const;
    };

    /// Quality band of the house (offers) or 0 (bids).
    [[nodiscard]] virtual std::int32_t getQuality() const = 0;
    /// Only offers have a yield. As in Java, asking any other record prints a warning and gives 0.
    [[nodiscard]] virtual double getYield() const;
    /// Id, unique within a run; breaks ties in the queues.
    [[nodiscard]] std::int32_t getId() const noexcept { return id_; }
    /// Offer: the list price (or rent). Bid: the most the bidder will pay.
    [[nodiscard]] double getPrice() const noexcept { return price_; }
    /// Change the price (only while the record is out of the market's queues).
    virtual void setPrice(double newPrice) { price_ = newPrice; }

private:
    double price_;
    std::int32_t id_;
};

/// Where an offer's expected yield comes from: in Java, Model.rentalMarketStats (average flow
/// yield per quality) and Model.housingMarketStats (expected average sale price per quality).
class OfferYieldSource {
public:
    virtual ~OfferYieldSource() = default;
    /// The rental market's gross yield for a quality band.
    [[nodiscard]] virtual double getAvFlowYieldForQuality(std::int32_t quality) const = 0;
    /// The sale market's exponential average price for a quality band.
    [[nodiscard]] virtual double getExpAvSalePriceForQuality(std::int32_t quality) const = 0;
};

/// A house offered for sale or rent: the file an estate agent keeps on a property.
class HouseOfferRecord : public HousingMarketRecord {
public:
    /// time is the month of the initial listing (Java: Model.getTime()).
    HouseOfferRecord(std::int32_t id, House& house, double price, bool BTLOffer, std::int32_t time,
                     const OfferYieldSource& yieldSource);

    /// Record a bid matched with this offer.
    void matchWith(HouseBidderRecord& bid) { matchedBids_.push_back(&bid); }

    /// Quality band of the house.
    [[nodiscard]] std::int32_t getQuality() const override;
    /// Expected gross rental yield of this house: the average flow yield of its quality times the
    /// expected average sale price of its quality, over its own price (updated with the price;
    /// unchanged by a price <= 0; 0 if the first price was <= 0).
    [[nodiscard]] double getYield() const override { return houseSpecificYield_; }
    /// Change the price and recompute the yield.
    void setPrice(double newPrice) override;

    /// The house on offer.
    [[nodiscard]] House& getHouse() const noexcept { return *house_; }
    /// The bids matched with this offer in the current clearing round.
    [[nodiscard]] std::vector<HouseBidderRecord*>& getMatchedBids() noexcept { return matchedBids_; }
    /// As above, read-only.
    [[nodiscard]] const std::vector<HouseBidderRecord*>& getMatchedBids() const noexcept { return matchedBids_; }
    /// The price when first listed.
    [[nodiscard]] double getInitialListedPrice() const noexcept { return initialListedPrice_; }
    /// The month when first listed.
    [[nodiscard]] std::int32_t gettInitialListing() const noexcept { return tInitialListing_; }
    /// True for a buy-to-let investor's investment property for sale (rental offers are false).
    [[nodiscard]] bool isBTLOffer() const noexcept { return BTLOffer_; }

private:
    /// Yield = flow yield x expected price of the quality / price (kept unchanged if price <= 0).
    void recalculateHouseSpecificYield(double price);

    House* house_;
    const OfferYieldSource* yieldSource_;
    std::vector<HouseBidderRecord*> matchedBids_;
    double initialListedPrice_;
    std::int32_t tInitialListing_;
    double houseSpecificYield_ = 0.0;
    bool BTLOffer_;
};

/// A household's bid for a house: the file an estate agent keeps on a buyer or tenant.
class HouseBidderRecord : public HousingMarketRecord {
public:
    /// A bid by `bidder` of up to `price`, with the down payment it would like to make.
    HouseBidderRecord(std::int32_t id, Household* bidder, double price, bool BTLBid, double desiredDownPayment) noexcept
        : HousingMarketRecord(id, price), bidder_(bidder), BTLBid_(BTLBid), desiredDownPayment_(desiredDownPayment) {}

    /// Orders bids by price, then id (HouseBidderRecord.PComparator).
    struct PComparator {
        /// Cheaper first; equal prices by id.
        [[nodiscard]] std::partial_ordering compare(const HouseBidderRecord* arg0, const HouseBidderRecord* arg1) const;
        /// For std::sort and friends.
        bool operator()(const HouseBidderRecord* arg0, const HouseBidderRecord* arg1) const {
            return compare(arg0, arg1) < 0;
        }
    };

    /// The household bidding.
    [[nodiscard]] Household* getBidder() const noexcept { return bidder_; }
    /// True for a bid for an investment property (rental bids are false).
    [[nodiscard]] bool isBTLBid() const noexcept { return BTLBid_; }
    /// Bids have no quality: always 0.
    [[nodiscard]] std::int32_t getQuality() const override { return 0; }
    /// The down payment the bidder wants to make (the bank may require more).
    [[nodiscard]] double getDesiredDownPayment() const noexcept { return desiredDownPayment_; }

private:
    Household* bidder_;
    bool BTLBid_;
    double desiredDownPayment_;
};

}  // namespace housing
