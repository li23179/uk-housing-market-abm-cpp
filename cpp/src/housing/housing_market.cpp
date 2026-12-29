#include "housing/housing_market.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

#include "housing/house.hpp"
#include "housing/house_owner.hpp"
#include "housing/household.hpp"

namespace housing {

//----- RandomClearingDraws -----//

std::int32_t RandomClearingDraws::nBidUps(double pSuccessfulBid) {
    if (pSuccessfulBid >= 1.0) return 0;
    if (pSuccessfulBid <= std::numeric_limits<float>::denorm_min()) return std::numeric_limits<std::int32_t>::max();
    return std::geometric_distribution<std::int32_t>(pSuccessfulBid)(*rng_);
}

std::int32_t RandomClearingDraws::winningBid(std::int32_t n) {
    return std::uniform_int_distribution<std::int32_t>(0, n - 1)(*rng_);
}

//----- HousingMarket -----//

HousingMarket::HousingMarket(const config::Config& config, RecordIdPool& recordIds, const OfferYieldSource& yields,
                             const std::int32_t& time, ClearingDraws& draws, TransactionSink& transactions)
    : config_(&config),
      recordIds_(&recordIds),
      yields_(&yields),
      time_(&time),
      draws_(&draws),
      transactions_(&transactions) {
    bids_.reserve(static_cast<std::size_t>(std::max(config.TARGET_POPULATION / 10, 0)));
}

HousingMarket::~HousingMarket() = default;

HouseOfferRecord& HousingMarket::offer(House& house, double price, bool BTLOffer) {
    auto record = std::make_unique<HouseOfferRecord>(recordIds_->next(), house, price, BTLOffer, *time_, *yields_);
    HouseOfferRecord& offer = *record;
    offers_.emplace(&offer, std::move(record));
    offersPQ_.add(&offer);
    addToOtherQueues(offer);
    linkHouse(house, &offer);
    return offer;
}

void HousingMarket::updateOffer(HouseOfferRecord& offer, double newPrice) {
    // Out of every queue while the price (and with it the yield) changes, then back in
    removeFromOtherQueues(offer);
    offersPQ_.remove(&offer);
    offer.setPrice(newPrice);
    offersPQ_.add(&offer);
    addToOtherQueues(offer);
}

void HousingMarket::removeOffer(HouseOfferRecord& offer) {
    offersPQ_.remove(&offer);
    removeFromOtherQueues(offer);
    linkHouse(offer.getHouse(), nullptr);
    offers_.erase(&offer);
}

void HousingMarket::bid(Household& buyer, double price, bool BTLBid, double desiredDownPayment) {
    HouseBidderRecord& record = bidRecords_.emplace_back(recordIds_->next(), &buyer, price, BTLBid, desiredDownPayment);
    bids_.push_back(&record);
}

void HousingMarket::clearMarket() {
    nBidUpFrequency_.fill(0);
    // The queues' uncovered sets must be filled before any peek
    sortOtherQueues();
    offersPQ_.sortPriorities();
    while (!bids_.empty() && offersPQ_.size() > 0) {
        matchBidsWithOffers();  // step 1: every bid finds its best offer
        clearMatches();         // step 2: every matched offer is sold
    }
    bids_.clear();
    bidRecords_.clear();
}

void HousingMarket::matchBidsWithOffers() {
    for (HouseBidderRecord* bid : bids_) {
        HouseOfferRecord* offer = getBestOffer(*bid);
        // A bid that cannot afford anything, or whose best offer is the bidder's own house, falls
        // through; the household bids again next month
        if (offer != nullptr && offer->getHouse().owner != static_cast<IHouseOwner*>(bid->getBidder())) {
            if (offer->getMatchedBids().empty()) matchedOffers_.push_back(offer);
            offer->matchWith(*bid);
        }
    }
    // Matched bids now live in their offers; clearMatches puts the failed ones back
    bids_.clear();
}

void HousingMarket::clearMatches() {
    std::ranges::sort(matchedOffers_, [this](HouseOfferRecord* a, HouseOfferRecord* b) {
        return offersPQ_.xyBefore(a, b);
    });
    for (HouseOfferRecord* matchedOffer : matchedOffers_) {
        HouseOfferRecord& offer = *matchedOffer;
        std::vector<HouseBidderRecord*>& matched = offer.getMatchedBids();
        auto nBids = static_cast<std::int32_t>(matched.size());
        if (nBids > 1) {
            // Several bids: first bid the price up
            double salePrice = offer.getPrice();
            if (config_->BIDUP > 1.0) {
                // Bidders "trickle up" to dearer offers, giving unrealistically many bids per
                // offer, so the bid-ups use the order of magnitude of the number of bids
                const std::int32_t rescaledNBids = std::max(static_cast<std::int32_t>(std::log10(nBids)), 1);
                // The probability that two consecutive bids are at least a week apart
                double pSuccessfulBid =
                    std::pow(1.0 - config_->derivedParams.MONTHS_UNDER_OFFER, rescaledNBids - 1);
                if (pSuccessfulBid == 0.0) pSuccessfulBid = std::numeric_limits<float>::denorm_min();
                // Bids less than a week apart before the first pair more than a week apart
                const std::int32_t nBidUps = draws_->nBidUps(pSuccessfulBid);
                addNBidUps(nBidUps);
                salePrice = offer.getPrice() * std::pow(config_->BIDUP, nBidUps);
            }
            // ...then choose a bid at or above the new price: a random one if there are several,
            // or the highest bid, at its own price, if all are below
            std::sort(matched.begin(), matched.end(), HouseBidderRecord::PComparator{});  // highest last
            const auto nMatched = nBids;
            while (nBids > 0 && matched[static_cast<std::size_t>(nBids - 1)]->getPrice() >= salePrice) --nBids;
            const std::int32_t nAbove = nMatched - nBids;
            std::int32_t winningBid = 0;
            if (nAbove > 1) {
                winningBid = nBids + draws_->winningBid(nAbove);
            } else if (nAbove == 1) {
                winningBid = nBids;
            } else {
                winningBid = nBids - 1;
                salePrice = matched[static_cast<std::size_t>(winningBid)]->getPrice();
            }
            // Out of the queues before the price changes (the yield queue finds it by its yield)
            removeOfferFromQueues(offer);
            offer.setPrice(salePrice);
            completeTransaction(*matched[static_cast<std::size_t>(winningBid)], offer);
            // The failed bids try again in the next round
            for (std::int32_t i = 0; i < nMatched; ++i) {
                if (i != winningBid) bids_.push_back(matched[static_cast<std::size_t>(i)]);
            }
        } else if (nBids == 1) {
            addNBidUps(0);
            completeTransaction(*matched.front(), offer);
            removeOfferFromQueues(offer);
        } else {
            throw std::logic_error("HousingMarket: an offer listed as matched has no bids");
        }
        offers_.erase(&offer);  // sold
    }
    matchedOffers_.clear();
}

void HousingMarket::removeOfferFromQueues(HouseOfferRecord& offer) {
    offersPQ_.remove(&offer);
    removeFromOtherQueues(offer);
}

void HousingMarket::addNBidUps(std::int32_t nBidUps) {
    const std::size_t bin = std::min(static_cast<std::size_t>(nBidUps), kBidUpBins - 1);
    ++nBidUpFrequency_[bin];
}

HouseOfferRecord* HousingMarket::getBestOffer(HouseBidderRecord& bid) {
    const auto best = offersPQ_.peek(&bid);
    return best ? static_cast<HouseOfferRecord*>(*best) : nullptr;
}

//----- HouseSaleMarket -----//

void HouseSaleMarket::completeTransaction(HouseBidderRecord& purchase, HouseOfferRecord& sale) {
    House& house = sale.getHouse();
    Household& buyer = *purchase.getBidder();
    house.resetSaleRecord();
    // The seller: paid, mortgage repaid, house off the rental market, moves out or evicts its tenant
    house.owner->completeHouseSale(sale);
    // The buyer: leaves any tenancy, takes the mortgage, pays the down payment, moves in or lets it
    buyer.completeHousePurchase(sale, purchase.getDesiredDownPayment());
    transactions().recordTransaction(purchase, sale);
    house.owner = &buyer;
}

HouseOfferRecord* HouseSaleMarket::getBestOffer(HouseBidderRecord& bid) {
    // Buy-to-let bids are yield-driven, the others quality-driven
    if (bid.isBTLBid()) {
        const auto best = offersPY_.peek(&bid);
        return best ? static_cast<HouseOfferRecord*>(*best) : nullptr;
    }
    return HousingMarket::getBestOffer(bid);
}

void HouseSaleMarket::linkHouse(House& house, HouseOfferRecord* record) {
    if (record != nullptr) {
        house.putForSale(record);
    } else {
        house.resetSaleRecord();
    }
}

void HouseSaleMarket::addToOtherQueues(HouseOfferRecord& offer) { offersPY_.add(&offer); }

void HouseSaleMarket::removeFromOtherQueues(HouseOfferRecord& offer) { offersPY_.remove(&offer); }

void HouseSaleMarket::sortOtherQueues() { offersPY_.sortPriorities(); }

//----- HouseRentalMarket -----//

HouseOfferRecord& HouseRentalMarket::offer(House& house, double price, bool /*BTLOffer*/) {
    return HousingMarket::offer(house, price, false);
}

void HouseRentalMarket::completeTransaction(HouseBidderRecord& purchase, HouseOfferRecord& sale) {
    House& house = sale.getHouse();
    house.resetRentalRecord();
    // The tenant moves in on a new agreement, which the landlord keeps
    house.owner->completeHouseLet(sale, purchase.getBidder()->completeHouseRental(sale));
    transactions().recordTransaction(purchase, sale);
}

void HouseRentalMarket::linkHouse(House& house, HouseOfferRecord* record) {
    if (record != nullptr) {
        house.putForRent(record);
    } else {
        house.resetRentalRecord();
    }
}

}  // namespace housing
