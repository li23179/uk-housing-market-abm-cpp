#pragma once

/// @file
/// housing.HousingMarket, HouseSaleMarket and HouseRentalMarket: the market mechanism shared by
/// the sale and rental markets, and what each adds.
///
/// Every month households and the construction sector put offers and bids on the markets, and
/// clearMarket matches them in rounds. In each round every bid is matched with the best offer it
/// can afford (the highest quality; for a buy-to-let bid on the sale market, the highest yield);
/// then every offer with matches is sold, after bidding its price up if several bids came in.
/// Failed bids try again in the next round, until no bids or no offers are left.
///
/// Records. The market owns its records, where Java leaves them to the garbage collector. An
/// offer lives from offer() until it is withdrawn (removeOffer) or sold during clearMarket; the
/// house points at it meanwhile (House::getSaleRecord or getRentalRecord). Bids live until the
/// end of the next clearMarket. Record ids come from a RecordIdPool shared by both markets of a
/// run, as Java's static id pool is.
///
/// Random draws. The two random choices of clearing, the number of bid-ups and which of several
/// winning bids gets the house, come from a ClearingDraws object, so a test can give the market
/// the same draws the Java market made and compare the results exactly.

#include <array>
#include <cstdint>
#include <deque>
#include <memory>
#include <random>
#include <unordered_map>
#include <vector>

#include "config/config.hpp"
#include "housing/housing_market_record.hpp"
#include "housing/market_interfaces.hpp"
#include "utilities/priority_queue_2d.hpp"

namespace housing {

/// The random choices made while clearing a market.
class ClearingDraws {
public:
    virtual ~ClearingDraws() = default;
    /// The number of bid-ups on an oversubscribed offer: the number of failures before the first
    /// success, with success probability pSuccessfulBid in (0, 1].
    [[nodiscard]] virtual std::int32_t nBidUps(double pSuccessfulBid) = 0;
    /// Which of n >= 2 equally good bids wins: an index in [0, n).
    [[nodiscard]] virtual std::int32_t winningBid(std::int32_t n) = 0;
};

/// The draws of a simulation run: std::geometric_distribution and std::uniform_int_distribution
/// on the run's generator (Java: commons-math's GeometricDistribution and prng.nextInt).
class RandomClearingDraws final : public ClearingDraws {
public:
    /// Draws from the run's generator (not owned).
    explicit RandomClearingDraws(std::mt19937_64& rng) noexcept : rng_(&rng) {}
    /// 0 without drawing when pSuccessfulBid is 1 (std::geometric_distribution needs p < 1).
    /// For the smallest p the market uses (Float.MIN_VALUE, when the probability underflows) the
    /// mean is about 7e44: the count saturates at INT32_MAX, as Java's (int) cast does.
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

    /// time is the current month, read when an offer is listed. yields gives new offers their
    /// expected yield; transactions receives every completed transaction.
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

    /// The monthly clearing: rounds of matching bids with offers and selling the matched offers,
    /// until no bids or no offers are left. Unmatched bids are then dropped; unsold offers stay.
    void clearMarket();

    /// This month's bids, until clearMarket (collectors read them before clearing).
    [[nodiscard]] const std::vector<HouseBidderRecord*>& getBids() const noexcept { return bids_; }
    /// The offers on the market, cheapest first.
    [[nodiscard]] const OfferQueue& getOffersPQ() const noexcept { return offersPQ_; }
    /// Number of offers on the market.
    [[nodiscard]] std::int32_t getnHousesOnMarket() const noexcept { return offersPQ_.size(); }
    /// How many transactions of the last clearMarket had 0, 1, ... 20 or more bid-ups (Java writes
    /// this to the transaction recorder when recordNBidUpFrequency is set; here collectors read it).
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
    /// Queues a market keeps besides the price-quality queue: add an offer, take it out, and sort
    /// their priorities before clearing.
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
    /// Clearing step 2: sell every offer with matches, in the price-quality queue's order. Several
    /// bids: bid the price up by a random number of BIDUP steps, then a random bid at or above it
    /// wins (or the highest bid, at its own price). Losing bids go back for the next round.
    ///
    /// Java walks the whole queue to find the offers with matches; here step 1 lists them, and
    /// they are sorted into the queue's order, so a round costs the matched offers rather than
    /// every offer on the market (most have none). The order, and so every draw, is the same:
    /// selling an offer never adds, removes or reprices another offer of the same market.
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

/// The sale market (housing.HouseSaleMarket). It also keeps the offers by price and yield, where
/// buy-to-let bids look for the highest yield they can afford.
class HouseSaleMarket : public HousingMarket {
public:
    /// Offers by price, then yield.
    using YieldQueue = utilities::PriorityQueue2D<HousingMarketRecord*, HousingMarketRecord::PYComparator>;

    using HousingMarket::HousingMarket;

    /// The offers by price and yield, cheapest first.
    [[nodiscard]] const YieldQueue& getOffersPY() const noexcept { return offersPY_; }

protected:
    /// The seller is paid and moves out, the buyer pays and moves in (or lets the house), the
    /// statistics record the sale, and the buyer becomes the owner.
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
    /// The tenant moves in on a new rental agreement, the landlord keeps it, and the statistics
    /// record the letting.
    void completeTransaction(HouseBidderRecord& purchase, HouseOfferRecord& sale) override;
    /// Set or clear the house's rental record.
    void linkHouse(House& house, HouseOfferRecord* record) override;
};

}  // namespace housing
