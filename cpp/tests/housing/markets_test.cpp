// The markets (src/housing/housing_market) with real agents: sales and lettings completed by the
// households themselves, the clearing rules on small hand-made cases, keeping houses and queues in
// step, and the statistical check of the clearing's random draws (Level 2 of VERIFICATION.md).
//
// The Java comparison of the market mechanism is in markets_reference_test.cpp; these tests check
// what it does not cover: completing transactions, which the Java dump only records.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <random>
#include <vector>

#include "housing/agents/household.hpp"
#include "housing/contracts/house.hpp"
#include "housing/markets/housing_market.hpp"
#include "housing/markets/housing_market_record.hpp"
#include "support/agent_world.hpp"
#include "support/statistics.hpp"

using namespace housing;
using namespace housing::test;

namespace {

std::unique_ptr<Household> makeHousehold(AgentWorld& w, std::int32_t id, const Profile& p) {
    auto h = std::make_unique<Household>(w.env, id, p.age);
    HouseholdTestAccess::apply(*h, w.env, p);
    return h;
}

/// A well-off household, so the bank lends whatever the tests ask.
Profile wealthy() {
    Profile p;
    p.income = 200000.0;
    p.balance = 500000.0;
    p.lti = 10.0;
    return p;
}

/// Fixed clearing choices, remembering what the market asked.
class FixedDraws : public ClearingDraws {
public:
    FixedDraws(std::int32_t bidUps, std::int32_t winner) : bidUps_(bidUps), winner_(winner) {}
    std::int32_t nBidUps(double pSuccessfulBid) override {
        probabilities.push_back(pSuccessfulBid);
        return bidUps_;
    }
    std::int32_t winningBid(std::int32_t n) override {
        choices.push_back(n);
        return winner_;
    }
    std::vector<double> probabilities;
    std::vector<std::int32_t> choices;

private:
    std::int32_t bidUps_;
    std::int32_t winner_;
};

}  // namespace

TEST_CASE("a sale through the market: the seller is paid, the buyer moves in and becomes the owner",
          "[phase5][markets]") {
    AgentWorld w("v4.26", 1, Markets::real);
    auto seller = makeHousehold(w, 1, wealthy());
    auto buyer = makeHousehold(w, 2, wealthy());
    House house(1, 20);
    seller->inheritHouse(house, 200000.0);  // lives in it
    HouseOfferRecord& offer = w.realSaleMarket.offer(house, 250000.0, false);
    CHECK(house.getSaleRecord() == &offer);
    const double sellerBalance = seller->getBankBalance();
    const double buyerBalance = buyer->getBankBalance();

    w.realSaleMarket.bid(*buyer, 260000.0, false, 50000.0);
    CHECK(w.realSaleMarket.getBids().size() == 1U);
    w.realSaleMarket.clearMarket();

    // One transaction at the list price (a single bid is never bid up)
    REQUIRE(w.sales.transactions.size() == 1U);
    CHECK(w.sales.transactions[0].house == &house);
    CHECK(w.sales.transactions[0].buyer == buyer.get());
    CHECK(w.sales.transactions[0].price == 250000.0);
    CHECK(w.realSaleMarket.getnBidUpFrequency()[0] == 1);
    // The house changed hands and left the market
    CHECK(house.owner == buyer.get());
    CHECK(house.resident == buyer.get());
    CHECK_FALSE(house.isOnMarket());
    CHECK(w.realSaleMarket.getnHousesOnMarket() == 0);
    CHECK(w.realSaleMarket.getBids().empty());
    // Both sides completed it
    CHECK(seller->getBankBalance() == sellerBalance + 250000.0);
    CHECK(seller->isInSocialHousing());
    CHECK(buyer->getHome() == &house);
    CHECK(buyer->getBankBalance() == buyerBalance - 50000.0);
    REQUIRE(buyer->mortgageFor(house) != nullptr);
    CHECK(buyer->mortgageFor(house)->principal == 200000.0);
}

TEST_CASE("a letting through the market: the tenant moves in and the landlord keeps the agreement",
          "[phase5][markets]") {
    AgentWorld w("v4.26", 1, Markets::real);
    auto landlord = makeHousehold(w, 1, wealthy());
    auto tenant = makeHousehold(w, 2, wealthy());
    House home(1, 10);
    House flat(2, 15);
    landlord->inheritHouse(home, 150000.0);  // moves in
    landlord->inheritHouse(flat, 150000.0);  // a homeowner: puts the second house up for sale and rent
    REQUIRE(flat.isOnRentalMarket());
    REQUIRE(flat.isOnMarket());
    w.realSaleMarket.removeOffer(*flat.getSaleRecord());
    CHECK_FALSE(flat.isOnMarket());
    const double rent = flat.getRentalRecord()->getPrice();

    w.realRentalMarket.bid(*tenant, rent * 1.2, false, 0.0);
    w.realRentalMarket.clearMarket();

    REQUIRE(w.lettings.transactions.size() == 1U);
    CHECK(w.lettings.transactions[0].house == &flat);
    CHECK(w.lettings.transactions[0].price == rent);
    CHECK_FALSE(flat.isOnRentalMarket());
    CHECK(w.realRentalMarket.getnHousesOnMarket() == 0);
    CHECK(flat.owner == landlord.get());  // letting does not change the owner
    CHECK(flat.resident == tenant.get());
    CHECK(tenant->isRenting());
    CHECK(landlord->getMonthlyGrossRentalIncome() == rent);
}

TEST_CASE("an investor's purchase of an empty house goes straight onto the rental market", "[phase5][markets]") {
    AgentWorld w("v4.26", 1, Markets::real);
    auto seller = makeHousehold(w, 1, wealthy());
    auto investor = makeHousehold(w, 2, wealthy());
    House sellersHome(1, 10);
    House investorsHome(2, 10);
    House flat(3, 25);
    seller->inheritHouse(sellersHome, 150000.0);
    investor->inheritHouse(investorsHome, 150000.0);
    seller->inheritHouse(flat, 150000.0);  // listed for sale and for rent
    REQUIRE(flat.isOnRentalMarket());
    w.realRentalMarket.removeOffer(*flat.getRentalRecord());  // empty, for sale only

    w.realSaleMarket.bid(*investor, flat.getSaleRecord()->getPrice(), true, 100000.0);
    w.realSaleMarket.clearMarket();

    REQUIRE(w.sales.transactions.size() == 1U);
    CHECK(flat.owner == investor.get());
    CHECK(flat.resident == nullptr);
    CHECK(investor->getHome() == &investorsHome);
    // The new landlord let it at once, on the same run's rental market
    CHECK(flat.isOnRentalMarket());
    CHECK(w.realRentalMarket.getnHousesOnMarket() == 1);
}

TEST_CASE("nobody buys their own house, and a bid below every price buys nothing", "[phase5][markets]") {
    AgentWorld w("v4.26", 1, Markets::real);
    auto owner = makeHousehold(w, 1, wealthy());
    auto poor = makeHousehold(w, 2, wealthy());
    House house(1, 20);
    owner->inheritHouse(house, 200000.0);
    w.realSaleMarket.offer(house, 250000.0, false);

    w.realSaleMarket.bid(*owner, 300000.0, false, 0.0);
    w.realSaleMarket.bid(*poor, 100000.0, false, 0.0);
    w.realSaleMarket.clearMarket();

    CHECK(w.sales.transactions.empty());
    CHECK(house.owner == owner.get());
    CHECK(house.isOnMarket());  // unsold offers stay
    CHECK(w.realSaleMarket.getnHousesOnMarket() == 1);
    CHECK(w.realSaleMarket.getBids().empty());  // failed bids do not
}

TEST_CASE("an oversubscribed offer is bid up, one bid wins, and the others try the next offer",
          "[phase5][markets]") {
    AgentWorld w("v4.26");
    RecordIdPool ids;
    FixedDraws draws(1, 1);  // one bid-up; the second of the bids at or above the new price
    RecordingTransactions sales;
    HouseSaleMarket market(w.config, ids, w.housingStats, w.time, draws, sales);
    std::vector<std::unique_ptr<Household>> people;
    for (std::int32_t id = 1; id <= 5; ++id) people.push_back(makeHousehold(w, id, wealthy()));
    House best(1, 30);
    House second(2, 20);
    people[0]->inheritHouse(best, 150000.0);
    people[1]->inheritHouse(second, 150000.0);
    market.offer(best, 200000.0, false);
    market.offer(second, 190000.0, false);
    // All three bids prefer the better house; after one bid-up it costs 200000 * BIDUP
    const double bidUp = w.config.BIDUP;
    market.bid(*people[2], 200000.0, false, 50000.0);  // below 200000 * BIDUP
    market.bid(*people[3], 220000.0, false, 50000.0);
    market.bid(*people[4], 230000.0, false, 50000.0);
    market.clearMarket();

    // Round 1: the two bids at or above 200000 * BIDUP compete; choice 1 of 2 is the 230000 bid
    // (bids are sorted by price). Round 2: the other two move to the second house, bid up to
    // 190000 * BIDUP, which only the 220000 bid reaches.
    REQUIRE(sales.transactions.size() == 2U);
    CHECK(sales.transactions[0].house == &best);
    CHECK(sales.transactions[0].buyer == people[4].get());
    CHECK(sales.transactions[0].price == 200000.0 * bidUp);
    CHECK(sales.transactions[0].nMatchedBids == 3);
    CHECK(sales.transactions[1].house == &second);
    CHECK(sales.transactions[1].buyer == people[3].get());
    CHECK(sales.transactions[1].price == 190000.0 * bidUp);
    CHECK(sales.transactions[1].nMatchedBids == 2);
    CHECK(people[2]->isInSocialHousing());  // outbid twice, and no offers left
    // Fewer than 100 bids: the success probability is 1, as in Java
    CHECK(draws.probabilities == std::vector<double>{1.0, 1.0});
    CHECK(draws.choices == std::vector<std::int32_t>{2});
    CHECK(market.getnBidUpFrequency()[1] == 2);
}

TEST_CASE("when every bid is below the bid-up price, the highest bid wins at its own price", "[phase5][markets]") {
    AgentWorld w("v4.26");
    RecordIdPool ids;
    FixedDraws draws(3, 0);
    RecordingTransactions sales;
    HouseSaleMarket market(w.config, ids, w.housingStats, w.time, draws, sales);
    auto seller = makeHousehold(w, 1, wealthy());
    auto low = makeHousehold(w, 2, wealthy());
    auto high = makeHousehold(w, 3, wealthy());
    House house(1, 20);
    seller->inheritHouse(house, 150000.0);
    market.offer(house, 200000.0, false);
    market.bid(*low, 201000.0, false, 50000.0);
    market.bid(*high, 205000.0, false, 50000.0);  // both below 200000 * BIDUP^3
    market.clearMarket();

    REQUIRE(sales.transactions.size() == 1U);
    CHECK(sales.transactions[0].buyer == high.get());
    CHECK(sales.transactions[0].price == 205000.0);
    CHECK(draws.choices.empty());  // no choice to make
    CHECK(market.getnBidUpFrequency()[3] == 1);
}

TEST_CASE("buy-to-let bids get the best yield, other bids the best quality", "[phase5][markets]") {
    // Yield = flow yield * expected price for the quality / price: the cheap low-quality house has
    // the higher yield, the dear high-quality house the higher quality
    AgentWorld w("v4.26");
    RecordIdPool ids;
    FixedDraws draws(0, 0);
    RecordingTransactions sales;
    HouseSaleMarket market(w.config, ids, w.housingStats, w.time, draws, sales);
    // Rich enough for the best quality band's price
    Profile rich = wealthy();
    rich.income = 2.0e6;
    rich.balance = 2.0e7;
    std::vector<std::unique_ptr<Household>> people;
    for (std::int32_t id = 1; id <= 4; ++id) people.push_back(makeHousehold(w, id, rich));
    House cheap(1, 0);
    House dear(2, w.config.derivedParams.N_QUALITIES - 1);
    people[0]->inheritHouse(cheap, 100000.0);
    people[1]->inheritHouse(dear, 100000.0);
    HouseOfferRecord& cheapOffer = market.offer(cheap, 0.5 * w.housingStats.getExpAvSalePriceForQuality(0), false);
    HouseOfferRecord& dearOffer = market.offer(dear, w.housingStats.getExpAvSalePriceForQuality(dear.getQuality()), false);
    REQUIRE(cheapOffer.getYield() > dearOffer.getYield());
    REQUIRE(market.getOffersPY().size() == 2);

    House investorsHome(3, 10);
    people[3]->inheritHouse(investorsHome, 100000.0);
    const double enough = 2.0 * dearOffer.getPrice();
    market.bid(*people[2], enough, false, 100000.0);  // a home: the best quality
    market.bid(*people[3], enough, true, 100000.0);   // an investment: the best yield
    market.clearMarket();

    REQUIRE(sales.transactions.size() == 2U);
    CHECK(dear.owner == people[2].get());
    CHECK(cheap.owner == people[3].get());
    CHECK(market.getOffersPY().size() == 0);
}

TEST_CASE("repricing and withdrawing an offer keep the house and both queues in step", "[phase5][markets]") {
    AgentWorld w("v4.26", 1, Markets::real);
    House house(1, 12);
    HouseOfferRecord& offer = w.realSaleMarket.offer(house, 300000.0, true);
    CHECK(offer.isBTLOffer());
    const double yield = offer.getYield();
    w.realSaleMarket.updateOffer(offer, 150000.0);
    CHECK(offer.getPrice() == 150000.0);
    CHECK(offer.getYield() == yield * 2.0);
    CHECK(offer.getInitialListedPrice() == 300000.0);
    CHECK(w.realSaleMarket.getOffersPQ().size() == 1);
    CHECK(w.realSaleMarket.getOffersPY().size() == 1);
    CHECK(*w.realSaleMarket.getOffersPY().begin() == &offer);
    w.realSaleMarket.removeOffer(offer);
    CHECK_FALSE(house.isOnMarket());
    CHECK(w.realSaleMarket.getOffersPQ().size() == 0);
    CHECK(w.realSaleMarket.getOffersPY().size() == 0);

    // The rental market never lists buy-to-let offers, and uses the house's rental record
    HouseOfferRecord& let = w.realRentalMarket.offer(house, 900.0, true);
    CHECK_FALSE(let.isBTLOffer());
    CHECK(house.getRentalRecord() == &let);
    CHECK_FALSE(house.isOnMarket());
    w.realRentalMarket.removeOffer(let);
    CHECK_FALSE(house.isOnRentalMarket());
    // Offers and bids of both markets share one id sequence, as in Java
    HouseOfferRecord& again = w.realSaleMarket.offer(house, 100.0, false);
    CHECK(again.getId() == 2);  // after the sale offer (0) and the rental offer (1)
}

TEST_CASE("Level 2: the clearing draws geometric bid-ups and uniform winners", "[phase5][markets][statistics]") {
    std::mt19937_64 rng(20261219);
    RandomClearingDraws draws(rng);
    // p = 1 (fewer than 100 bids) never bids up, and draws nothing
    const std::mt19937_64 before = rng;
    for (int i = 0; i < 100; ++i) CHECK(draws.nBidUps(1.0) == 0);
    CHECK(rng == before);
    // The smallest p saturates, as Java's (int) cast of a huge count does
    CHECK(draws.nBidUps(std::numeric_limits<float>::denorm_min()) == std::numeric_limits<std::int32_t>::max());

    // Bid-ups for 100 to 999 bids (p = 1 - MONTHS_UNDER_OFFER = 0.9 in the shipped configs):
    // failures before the first success, P(k) = (1 - p)^k p
    constexpr double p = 0.9;
    constexpr int kDraws = 200000;
    constexpr int kCells = 4;  // 0, 1, 2, and 3 or more
    std::vector<double> observed(kCells, 0.0);
    for (int i = 0; i < kDraws; ++i) observed[static_cast<std::size_t>(std::min(draws.nBidUps(p), kCells - 1))] += 1.0;
    std::vector<double> expected(kCells, 0.0);
    double rest = 1.0;
    for (int k = 0; k < kCells - 1; ++k) {
        const double pk = std::pow(1.0 - p, k) * p;
        expected[static_cast<std::size_t>(k)] = pk * kDraws;
        rest -= pk;
    }
    expected[kCells - 1] = rest * kDraws;
    CHECK(chiSquare(observed, expected) < chiSquareCriticalValue(kCells - 1));

    // Winners: uniform over the n candidates, like Java's prng.nextInt(n)
    constexpr int n = 7;
    std::vector<double> counts(n, 0.0);
    int outOfRange = 0;
    for (int i = 0; i < kDraws; ++i) {
        const std::int32_t k = draws.winningBid(n);
        if (k < 0 || k >= n) {
            ++outOfRange;
        } else {
            counts[static_cast<std::size_t>(k)] += 1.0;
        }
    }
    CHECK(outOfRange == 0);
    CHECK(chiSquare(counts, std::vector<double>(n, static_cast<double>(kDraws) / n)) < chiSquareCriticalValue(n - 1));
}
