#pragma once

/// @file
/// housing.HousingMarket, HouseSaleMarket, HouseRentalMarket: the shared market mechanism.
///
/// clearMarket works in rounds: each bid is matched with the best offer it can afford (highest
/// quality, or highest yield for buy-to-let bids), then each matched offer is sold, bid up if it
/// has several bids. Failed bids retry until no bids or offers are left. The market owns its
/// records; offers live until sold or withdrawn, bids until the end of clearing. The two random
/// choices come from a ClearingDraws object, so tests can replay Java's draws.

#include <array>
#include <cstdint>
#include <deque>
#include <memory>
#include <random>
#include <unordered_map>
#include <vector>

#include "config/config.hpp"
#include "housing/markets/housing_market_record.hpp"
#include "housing/markets/market_interfaces.hpp"
#include "utilities/priority_queue_2d.hpp"

namespace housing {

/// The random choices made while clearing a market.
class ClearingDraws {
public:
    virtual ~ClearingDraws() = default;
    /// Bid-ups on an oversubscribed offer: failures before the first success, p in (0, 1].
    [[nodiscard]] virtual std::int32_t nBidUps(double pSuccessfulBid) = 0;
    /// Which of n >= 2 equally good bids wins: an index in [0, n).
    [[nodiscard]] virtual std::int32_t winningBid(std::int32_t n) = 0;
};

/// The draws of a run: std::geometric_distribution and std::uniform_int_distribution.
class RandomClearingDraws final : public ClearingDraws {
public:
    /// Draws from the run's generator (not owned).
    explicit RandomClearingDraws(std::mt19937_64& rng) noexcept : rng_(&rng) {}
    /// 0 without drawing when p is 1 (std needs p < 1); saturates at INT32_MAX for tiny p, as Java.
    [[nodiscard]] std::int32_t nBidUps(double pSuccessfulBid) override;
    /// A uniform index in [0, n).
    [[nodiscard]] std::int32_t winningBid(std::int32_t n) override;

private:
    std::mt19937_64* rng_;
};

/// The mechanism shared by both markets (housing.HousingMarket).
class HousingMarket : public HousingMarketPort {
public:
    /// Offers by price, then quality (PriorityQueue2D, X = price, Y = quality).
    using OfferQueue = utilities::PriorityQueue2D<HousingMarketRecord*, HousingMarketRecord::PQComparator>;
    /// Bid-up counts are kept in this many bins; the last also counts every larger number.
    static constexpr std::size_t kBidUpBins = 21;

    /// time: the current month; yields: new offers' expected yield; transactions: each completed sale.
    HousingMarket(const config::Config& config, RecordIdPool& recordIds, const OfferYieldSource& yields,
                  const std::int32_t& time, ClearingDraws& draws, TransactionSink& transactions);
    /// Deletes the offers still on the market (their houses must not be used afterwards).
    ~HousingMarket() override;

    /// Not copyable: houses point at the market's records.
    HousingMarket(const HousingMarket&) = delete;
    HousingMarket& operator=(const HousingMarket&) = delete;

    /// Put a house on the market at this list price; the house points at the new record.
    HouseOfferRecord& offer(House& house, double price, bool BTLOffer) override;
    /// Change the list price of an offer on the market.
    void updateOffer(HouseOfferRecord& offer, double newPrice) override;
    /// Take an offer off the market; the house forgets it and the record is deleted.
    void removeOffer(HouseOfferRecord& offer) override;
    /// A bid for a (yet to be decided) house, valid until the end of the next clearMarket.
    void bid(Household& buyer, double price, bool BTLBid, double desiredDownPayment) override;

    /// The monthly clearing (see the file comment); unmatched bids are dropped, unsold offers stay.
    void clearMarket();

    /// This month's bids, until clearMarket (collectors read them before clearing).
    [[nodiscard]] const std::vector<HouseBidderRecord*>& getBids() const noexcept { return bids_; }
    /// The offers on the market, cheapest first.
    [[nodiscard]] const OfferQueue& getOffersPQ() const noexcept { return offersPQ_; }
    /// Number of offers on the market.
    [[nodiscard]] std::int32_t getnHousesOnMarket() const noexcept { return offersPQ_.size(); }
    /// Transactions of the last clearing with 0, 1, ... 20 or more bid-ups.
    [[nodiscard]] const std::array<std::int32_t, kBidUpBins>& getnBidUpFrequency() const noexcept {
        return nBidUpFrequency_;
    }

protected:
    /// Complete a transaction: both sides, statistics and, for a sale, the change of owner.
    virtual void completeTransaction(HouseBidderRecord& purchase, HouseOfferRecord& sale) = 0;
    /// The best offer a bid can afford (price <= bid price), or null: the highest quality.
    [[nodiscard]] virtual HouseOfferRecord* getBestOffer(HouseBidderRecord& bid);
    /// Point the house at its record, or at none (nullptr).
    virtual void linkHouse(House& house, HouseOfferRecord* record) = 0;
    /// Extra queues besides price-quality (the sale market's price-yield queue).
    virtual void addToOtherQueues(HouseOfferRecord& /*offer*/) {}
    /// See addToOtherQueues.
    virtual void removeFromOtherQueues(HouseOfferRecord& /*offer*/) {}
    /// See addToOtherQueues.
    virtual void sortOtherQueues() {}

    /// Where completed transactions are reported.
    [[nodiscard]] TransactionSink& transactions() const noexcept { return *transactions_; }

private:
    /// Clearing step 1: match every remaining bid with its best affordable offer (not its own house).
    void matchBidsWithOffers();
    /// Clearing step 2: sell every matched offer in queue order, bidding the price up when several
    /// bids came in; losers retry next round. Only offers matched in step 1 are visited (Java walks
    /// the whole queue); the order, and so every draw, is the same.
    void clearMatches();
    /// Take a sold offer out of every queue.
    void removeOfferFromQueues(HouseOfferRecord& offer);
    /// Count a transaction's bid-ups in nBidUpFrequency (the last bin takes 20 or more).
    void addNBidUps(std::int32_t nBidUps);

    const config::Config* config_;
    RecordIdPool* recordIds_;
    const OfferYieldSource* yields_;
    const std::int32_t* time_;
    ClearingDraws* draws_;
    TransactionSink* transactions_;

    OfferQueue offersPQ_;
    /// Owns the offers on the market.
    std::unordered_map<const HouseOfferRecord*, std::unique_ptr<HouseOfferRecord>> offers_;
    /// Owns this month's bids (a deque, so the records never move).
    std::deque<HouseBidderRecord> bidRecords_;
    /// The bids still looking for a house, in Java's order.
    std::vector<HouseBidderRecord*> bids_;
    /// The offers matched in this round's step 1, each once.
    std::vector<HouseOfferRecord*> matchedOffers_;
    std::array<std::int32_t, kBidUpBins> nBidUpFrequency_{};
};

/// The sale market; also keeps offers by price and yield for buy-to-let bids.
class HouseSaleMarket : public HousingMarket {
public:
    /// Offers by price, then yield.
    using YieldQueue = utilities::PriorityQueue2D<HousingMarketRecord*, HousingMarketRecord::PYComparator>;

    using HousingMarket::HousingMarket;

    /// The offers by price and yield, cheapest first.
    [[nodiscard]] const YieldQueue& getOffersPY() const noexcept { return offersPY_; }

protected:
    /// Seller paid, buyer moves in (or lets), sale recorded, buyer becomes owner.
    void completeTransaction(HouseBidderRecord& purchase, HouseOfferRecord& sale) override;
    /// Buy-to-let bids get the highest yield they can afford, other bids the highest quality.
    [[nodiscard]] HouseOfferRecord* getBestOffer(HouseBidderRecord& bid) override;
    /// Set or clear the house's sale record.
    void linkHouse(House& house, HouseOfferRecord* record) override;
    /// Also add the offer to the price-yield queue.
    void addToOtherQueues(HouseOfferRecord& offer) override;
    /// Also take the offer out of the price-yield queue.
    void removeFromOtherQueues(HouseOfferRecord& offer) override;
    /// Sort the price-yield queue before clearing.
    void sortOtherQueues() override;

private:
    YieldQueue offersPY_;
};

/// The rental market (housing.HouseRentalMarket). Rental offers are never buy-to-let offers.
class HouseRentalMarket : public HousingMarket {
public:
    using HousingMarket::HousingMarket;

    /// BTLOffer is ignored: rental offers are listed with BTLOffer false, as in Java.
    HouseOfferRecord& offer(House& house, double price, bool BTLOffer) override;

protected:
    /// Tenant moves in on a new tenancy shared with the landlord; letting recorded.
    void completeTransaction(HouseBidderRecord& purchase, HouseOfferRecord& sale) override;
    /// Set or clear the house's rental record.
    void linkHouse(House& house, HouseOfferRecord* record) override;
};

}  // namespace housing
