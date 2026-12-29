// The agents (src/housing) in action: households buying, letting, selling and inheriting houses
// through recording markets, the construction sector and demographics building up a population,
// and the statistical checks of the samplers the agents add (Level 2 of VERIFICATION.md).
//
// The Java comparison of the same agents' calculations is in agents_reference_test.cpp; these
// tests check what happens between agents, which the Java dump does not cover.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <numeric>
#include <set>
#include <vector>

#include "housing/agents/construction.hpp"
#include "housing/agents/demographics.hpp"
#include "housing/agents/government.hpp"
#include "housing/agents/household.hpp"
#include "housing/contracts/house.hpp"
#include "housing/markets/housing_market_record.hpp"
#include "support/agent_world.hpp"
#include "support/statistics.hpp"
#include "utilities/uniform.hpp"

using namespace housing;
using namespace housing::test;

namespace {

/// What a market does when a sale completes (HouseSaleMarket.completeTransaction): clear the
/// listing, tell the seller, then the buyer, then hand over the house.
void completeSale(AgentWorld& w, HouseOfferRecord& sale, Household& buyer, double desiredDownPayment) {
    House& house = sale.getHouse();
    house.resetSaleRecord();
    house.owner->completeHouseSale(sale);
    buyer.completeHousePurchase(sale, desiredDownPayment);
    house.owner = &buyer;
    w.saleMarket.offers.remove_if([&sale](const HouseOfferRecord& r) { return &r == &sale; });
}

/// What a market does when a let completes (HouseRentalMarket.completeTransaction).
void completeLet(AgentWorld& w, HouseOfferRecord& offer, Household& tenant) {
    House& house = offer.getHouse();
    house.resetRentalRecord();
    house.owner->completeHouseLet(offer, tenant.completeHouseRental(offer));
    w.rentalMarket.offers.remove_if([&offer](const HouseOfferRecord& r) { return &r == &offer; });
}

std::unique_ptr<Household> makeHousehold(AgentWorld& w, std::int32_t id, const Profile& p) {
    auto h = std::make_unique<Household>(w.env, id, p.age);
    HouseholdTestAccess::apply(*h, w.env, p);
    return h;
}

}  // namespace

TEST_CASE("banded percentage charges each band's rate on the income inside it", "[phase4][agents]") {
    // f(x) = p1 x1 + p2 (x - x1) for x between x1 and x2
    const std::vector<double> bands{0.0, 100.0, 1000.0};
    const std::vector<double> rates{0.1, 0.3, 0.5};
    CHECK(Government::bandedPercentage(50.0, bands, rates, 0.0) == 5.0);
    CHECK(Government::bandedPercentage(150.0, bands, rates, 0.0) == 0.1 * 150.0 + 0.2 * 50.0);
    // An allowance shifts every band up
    CHECK(Government::bandedPercentage(150.0, bands, rates, 100.0) == 0.1 * 50.0);
    CHECK(Government::bandedPercentage(-10.0, bands, rates, 0.0) == 0.0);
}

TEST_CASE("the bank applies the tighter of its own and the central bank's limits", "[phase4][agents]") {
    // In the shipped configs the bank's home mover LTV equals the central bank's, so the Java
    // comparison cannot tell which one is used: tighten the central bank's
    AgentWorld w("v4.26");
    w.config.CENTRAL_BANK_LTV_HARD_MAX_HM = 0.5;
    w.config.CENTRAL_BANK_LTV_HARD_MAX_BTL = 0.4;
    w.centralBank.init();
    w.bank.init();
    Profile p;
    p.income = 500000.0;  // so affordability and LTI do not bind
    p.balance = 1.0e6;
    p.lti = 100.0;
    CHECK(w.bank.requestApproval(p.borrower(), 200000.0, 0.0, true).principal == 0.5 * 200000.0);
    CHECK(w.bank.requestApproval(p.borrower(), 200000.0, 0.0, false).principal <= 0.4 * 200000.0);
}

TEST_CASE("a household in social housing bids for a home or a tenancy", "[phase4][agents]") {
    AgentWorld w("v4.26");
    for (std::int32_t id = 1; id <= 50; ++id) {
        Household h(w.env, id, 25.0 + id);
        h.step();
        CHECK(h.getPersistentLTILimit() > 0.0);  // the bank offered an approval in principle
        // It starts at its target balance, so it consumes all its disposable income (half of
        // balance + disposable income - target, which is twice the disposable income)
        CHECK(h.getDesiredConsumption() >= 0.0);
        CHECK(h.isInSocialHousing());
    }
    CHECK(w.householdStats.nonHousingConsumption > 0.0);
    // Every household bid once, on one of the two markets
    CHECK(w.saleMarket.bids.size() + w.rentalMarket.bids.size() == 50U);
    CHECK(w.householdStats.nonBTLBids == 50);
    for (const auto& bid : w.rentalMarket.bids) CHECK(bid.price > 0.0);
}

TEST_CASE("buying with a mortgage, paying it, and selling the house", "[phase4][agents]") {
    AgentWorld w("v4.26");
    Profile p;
    p.ftb = true;
    p.age = 30.0;
    p.income = 60000.0;
    p.balance = 80000.0;
    auto seller = makeHousehold(w, 1, p);
    auto buyer = makeHousehold(w, 2, p);
    House house(1, 20);
    seller->inheritHouse(house, 200000.0);  // the seller lives in it...
    REQUIRE(seller->getHome() == &house);
    HouseOfferRecord& sale = w.saleMarket.offer(house, 250000.0, false);  // ...and sells it
    const double sellerBalance = seller->getBankBalance();

    completeSale(w, sale, *buyer, 30000.0);
    // The seller moved out with the money (no mortgage on an inherited house)
    CHECK(seller->getBankBalance() == sellerBalance + 250000.0);
    CHECK(seller->isInSocialHousing());
    CHECK(seller->getHousePayments().empty());
    // The buyer moved in with a mortgage from the bank
    CHECK(buyer->getHome() == &house);
    CHECK(house.resident == buyer.get());
    CHECK_FALSE(buyer->isFirstTimeBuyer());
    MortgageAgreement* mortgage = buyer->mortgageFor(house);
    REQUIRE(mortgage != nullptr);
    CHECK(mortgage->downPayment == 30000.0);
    CHECK(mortgage->principal == 220000.0);
    CHECK(buyer->getBankBalance() == 80000.0 - 30000.0);
    CHECK(w.bank.mortgages().size() == 1U);
    CHECK(w.creditSupply.nLoans == 1);
    CHECK(w.householdStats.downpaymentCashOutflow == 30000.0);

    // A month: one payment, recorded as interest and principal
    const double principalBefore = mortgage->principal;
    buyer->step();
    CHECK(mortgage->principal < principalBefore);
    CHECK(w.householdStats.mortgageInterestPayment > 0.0);
    CHECK(w.householdStats.mortgagePrincipalPayment > 0.0);

    // Selling repays the mortgage, which the bank forgets
    HouseOfferRecord& resale = w.saleMarket.offer(house, 300000.0, false);
    const double buyerBalance = buyer->getBankBalance();
    const double owed = mortgage->principal;
    completeSale(w, resale, *seller, 0.0);
    CHECK(std::fabs(buyer->getBankBalance() - (buyerBalance + 300000.0 - owed)) < 1e-6);
    CHECK(w.bank.mortgages().size() == 1U);  // the seller's new mortgage only
    CHECK(buyer->mortgageFor(house) == nullptr);
    CHECK(buyer->isInSocialHousing());
}

TEST_CASE("a tenancy: let, pay rent every month, and end", "[phase4][agents]") {
    AgentWorld w("v4.26");
    Profile p;
    p.income = 50000.0;
    p.balance = 50000.0;
    auto landlord = makeHousehold(w, 1, p);
    auto tenant = makeHousehold(w, 2, p);
    House home(1, 10);
    House flat(2, 15);
    landlord->inheritHouse(home, 150000.0);  // moves in
    landlord->inheritHouse(flat, 150000.0);  // a homeowner: sells and lets the second house
    REQUIRE(flat.isOnRentalMarket());
    REQUIRE(flat.isOnMarket());
    w.saleMarket.removeOffer(*flat.getSaleRecord());  // keep it for letting only

    HouseOfferRecord& offer = *flat.getRentalRecord();
    const double rent = offer.getPrice();
    completeLet(w, offer, *tenant);
    CHECK(tenant->isRenting());
    CHECK(flat.resident == tenant.get());
    CHECK(landlord->getMonthlyGrossRentalIncome() == rent);
    const auto& agreement = *tenant->getHousePayments().at(&flat);
    const std::int32_t months = agreement.nPayments;
    CHECK(months >= w.config.TENANCY_LENGTH_MIN);
    CHECK(months <= w.config.TENANCY_LENGTH_MAX);

    // Pay rent every month; after the last payment the tenant leaves and looks again
    for (std::int32_t m = 0; m < months; ++m) {
        CHECK(tenant->isRenting());
        tenant->step();
    }
    CHECK_FALSE(tenant->isRenting());
    CHECK(flat.resident == nullptr);
    CHECK(landlord->getMonthlyGrossRentalIncome() == 0.0);
    CHECK(flat.isOnRentalMarket());  // the landlord re-listed it
    CHECK(std::fabs(w.householdStats.rentalCashOutflow - rent * months) < 1e-6 * rent * months);
    CHECK(w.saleMarket.bids.size() + w.rentalMarket.bids.size() == 1U);
}

TEST_CASE("inheritance moves the houses, evicts tenants and passes on the balance", "[phase4][agents]") {
    AgentWorld w("v4.26");
    Profile p;
    p.balance = 70000.0;
    auto deceased = makeHousehold(w, 1, p);
    auto tenant = makeHousehold(w, 2, p);
    auto heir = makeHousehold(w, 3, p);
    House home(1, 10);
    House flat(2, 15);
    deceased->inheritHouse(home, 150000.0);
    deceased->inheritHouse(flat, 180000.0);
    w.saleMarket.removeOffer(*flat.getSaleRecord());
    completeLet(w, *flat.getRentalRecord(), *tenant);
    const double heirBalance = heir->getBankBalance();

    deceased->transferAllWealthTo(*heir);
    CHECK(home.owner == heir.get());
    CHECK(flat.owner == heir.get());
    CHECK(heir->getHome() == &home);  // moved into the first house (lowest id)
    CHECK(home.resident == heir.get());
    CHECK(tenant->isInSocialHousing());  // evicted
    CHECK(flat.resident == nullptr);
    CHECK(flat.isOnMarket());  // the heir, now a homeowner, sells the second house...
    CHECK(flat.isOnRentalMarket());  // ...and lets it meanwhile
    CHECK(heir->getBankBalance() == heirBalance + 70000.0);
    CHECK(deceased->getHousePayments().empty());
    CHECK(heir->getNProperties() == 2);
}

TEST_CASE("construction builds the target stock and gives every house to a household", "[phase4][agents]") {
    AgentWorld w("v4.26");
    Population households;
    for (std::int32_t id = 1; id <= 200; ++id) households.push_back(std::make_unique<Household>(w.env, id, 20.0 + id % 60));
    Construction construction(w.env, households);
    construction.step();
    const auto target = static_cast<std::int32_t>(200 * w.config.derivedParams.UK_HOUSES_PER_HOUSEHOLD);
    CHECK(construction.getHousingStock() == target);
    CHECK(construction.getnNewBuild() == target);
    std::set<const IHouseOwner*> owners;
    for (const auto& household : households) owners.insert(household.get());
    for (std::size_t i = 0; i < construction.houses().size(); ++i) {
        const House& house = *construction.houses()[i];
        CHECK(house.id == static_cast<std::int32_t>(i) + 1);  // ids from 1, as Java's ++id_pool
        CHECK(house.getQuality() >= 0);
        CHECK(house.getQuality() < w.config.derivedParams.N_QUALITIES);
        CHECK(owners.count(house.owner) == 1);
    }
    construction.step();  // nothing more to build
    CHECK(construction.getnNewBuild() == 0);
}

TEST_CASE("demographics creates the expected population and keeps it near the target", "[phase4][agents]") {
    AgentWorld w("v4.26");
    Population households;
    Demographics demographics(w.env, w.demographicsData, households);
    std::int32_t expected = 0;
    for (std::int32_t i = 0; i <= w.demographicsData.getMonthlyAgeDistributionSize(); ++i) {
        expected += w.demographicsData.getExpectedHouseholdsForAgeBand(i);
    }
    demographics.step();  // from nobody: every band is filled
    CHECK(static_cast<std::int32_t>(households.size()) == expected);
    const double minAge = w.demographicsData.getMonthlyAgeDistributionMinimum();
    const double maxAge = minAge + w.demographicsData.getMonthlyAgeDistributionSize() *
                                       w.demographicsData.getMonthlyAgeDistributionBinWidth();
    for (std::size_t i = 0; i < households.size(); ++i) {
        CHECK(households[i]->getId() == static_cast<std::int32_t>(i) + 1);
        CHECK(households[i]->getAge() >= minAge);
        CHECK(households[i]->getAge() < maxAge);
    }
    for (int month = 0; month < 24; ++month) demographics.step();
    // Births and deaths keep it close (deaths are slightly under-counted, so a little above)
    const auto size = static_cast<double>(households.size());
    CHECK(size > 0.98 * expected);
    CHECK(size < 1.05 * expected);
}

TEST_CASE("Level 2: the agents' samplers draw from the intended distributions", "[phase4][agents][statistics]") {
    // Fixed seeds, alpha = 0.001, as the other Level 2 tests
    SECTION("uniform01 is uniform on [0, 1) and never 1") {
        std::mt19937_64 rng(20261219);
        std::vector<double> u(200000);
        for (double& x : u) {
            x = utilities::uniform01(rng);
            REQUIRE(x < 1.0);
        }
        CHECK(ksStatistic(u, [](double x) { return std::clamp(x, 0.0, 1.0); }) < ksCriticalValue(u.size()));
    }
    SECTION("tenancy lengths are uniform over [TENANCY_LENGTH_MIN, TENANCY_LENGTH_MAX]") {
        AgentWorld w("v4.26", 20261219);
        const std::int32_t lo = w.config.TENANCY_LENGTH_MIN;
        const std::int32_t hi = w.config.TENANCY_LENGTH_MAX;
        std::vector<double> observed(static_cast<std::size_t>(hi - lo + 1), 0.0);
        House flat(1, 10);
        const HouseOfferRecord offer(0, flat, 900.0, false, 0, w.housingStats);
        auto tenant = std::make_unique<Household>(w.env, 1, 30.0);
        constexpr int kDraws = 100000;
        for (int i = 0; i < kDraws; ++i) {
            const auto agreement = tenant->completeHouseRental(const_cast<HouseOfferRecord&>(offer));
            const std::int32_t n = agreement->nPayments;
            REQUIRE(n >= lo);
            REQUIRE(n <= hi);
            observed[static_cast<std::size_t>(n - lo)] += 1.0;
            HouseholdTestAccess::setHome(*tenant, nullptr);
            flat.resident = nullptr;
        }
        const std::vector<double> expected(observed.size(), static_cast<double>(kDraws) / observed.size());
        CHECK(chiSquare(observed, expected) < chiSquareCriticalValue(observed.size() - 1));
    }
}
