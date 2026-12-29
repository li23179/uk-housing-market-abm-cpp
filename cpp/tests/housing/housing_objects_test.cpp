// The simple model objects (src/housing): House, the payment agreements and the market records.
// Their logic is small and deterministic, so each behaviour of the Java class is checked directly;
// the expected values follow from the Java code, cited next to each check.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <compare>
#include <map>
#include <optional>
#include <vector>

#include "housing/contracts/house.hpp"
#include "housing/contracts/payment_agreement.hpp"
#include "housing/markets/housing_market_record.hpp"
#include "utilities/priority_queue_2d.hpp"

using namespace housing;

namespace {

bool close(double expected, double actual, double relative = 1e-13) {
    return std::fabs(expected - actual) <= relative * std::fabs(expected);
}

/// Counts the mortgages it is told have been paid off.
struct CountingLender : MortgageLender {
    void endMortgageContract(MortgageAgreement& mortgage) override { ended.push_back(&mortgage); }
    std::vector<MortgageAgreement*> ended;
};

/// Fixed per-quality statistics: flow yield 0.05 and expected sale price 100,000 * (quality + 1).
struct FixedYields : OfferYieldSource {
    double getAvFlowYieldForQuality(std::int32_t /*quality*/) const override { return 0.05; }
    double getExpAvSalePriceForQuality(std::int32_t q) const override { return 100000.0 * (q + 1); }
};

/// A bid used only for its price and id.
HouseBidderRecord bid(std::int32_t id, double price) { return HouseBidderRecord(id, nullptr, price, false, 0.0); }

}  // namespace

TEST_CASE("House tracks its market records and orders by id", "[phase3][housing]") {
    House a(1, 7);
    House b(2, 3);
    CHECK(a.getQuality() == 7);
    CHECK_FALSE(a.isOnMarket());
    CHECK_FALSE(a.isOnRentalMarket());

    const FixedYields stats;
    HouseOfferRecord sale(0, a, 250000.0, false, 0, stats);
    a.putForSale(&sale);
    CHECK(a.isOnMarket());
    CHECK(a.getSaleRecord() == &sale);
    CHECK_FALSE(a.isOnRentalMarket());
    a.resetSaleRecord();
    CHECK_FALSE(a.isOnMarket());
    a.putForRent(&sale);
    CHECK(a.isOnRentalMarket());
    a.resetRentalRecord();
    CHECK_FALSE(a.isOnRentalMarket());

    // Household's TreeMap<House, ...> iterates in id order
    std::map<House*, int, HouseIdLess> byId{{&b, 2}, {&a, 1}};
    CHECK(byId.begin()->first == &a);
}

TEST_CASE("PaymentAgreement counts down its payments", "[phase3][housing]") {
    PaymentAgreement rent;
    rent.monthlyPayment = 800.0;
    rent.nPayments = 2;
    CHECK(rent.nextPayment() == 800.0);
    CHECK(rent.makeMonthlyPayment() == 800.0);
    CHECK(rent.makeMonthlyPayment() == 800.0);
    CHECK(rent.nPayments == 0);
    CHECK(rent.nextPayment() == 0.0);
    CHECK(rent.makeMonthlyPayment() == 0.0);  // nothing left to pay
    CHECK(rent.nPayments == 0);

    RentalAgreement tenancy;
    CHECK(tenancy.landlord == nullptr);
}

TEST_CASE("a repayment mortgage amortises to zero and ends with the lender", "[phase3][housing]") {
    CountingLender bank;
    MortgageAgreement mortgage(bank, false, true);
    CHECK(mortgage.isFirstTimeBuyer);
    CHECK_FALSE(mortgage.isBuyToLet);

    const double principal = 200000.0;
    const double r = 0.04 / 12.0;
    const int n = 300;
    mortgage.principal = principal;
    mortgage.monthlyInterestRate = r;
    mortgage.nPayments = n;
    // Bank.getMonthlyPaymentFactor for a repayment mortgage
    mortgage.monthlyPayment = principal * r / (1.0 - std::pow(1.0 + r, -n));
    CHECK(close(0.04, mortgage.getAnnualInterestRate()));
    CHECK(mortgage.getMaturity() == n);

    double paid = 0.0;
    for (int month = 1; month <= n; month++) {
        // Closed form of the principal left after `month` payments
        const double expected = principal * std::pow(1.0 + r, month) -
                                mortgage.monthlyPayment * (std::pow(1.0 + r, month) - 1.0) / r;
        paid += mortgage.makeMonthlyPayment();
        if (month < n) {
            INFO("month " << month);
            CHECK(close(expected, mortgage.principal, 1e-9));
        }
    }
    // The last payment pays off the rounding residue, ending the contract once
    CHECK(mortgage.principal == 0.0);
    CHECK(mortgage.nPayments == 0);
    CHECK(mortgage.monthlyPayment == 0.0);
    CHECK(bank.ended == std::vector<MortgageAgreement*>{&mortgage});
    CHECK(close(n * principal * r / (1.0 - std::pow(1.0 + r, -n)), paid, 1e-12));
    CHECK(mortgage.makeMonthlyPayment() == 0.0);
    CHECK(bank.ended.size() == 1);
}

TEST_CASE("an interest-only mortgage repays the principal with the last payment", "[phase3][housing]") {
    CountingLender bank;
    MortgageAgreement btl(bank, true, true);
    CHECK(btl.isBuyToLet);
    CHECK_FALSE(btl.isFirstTimeBuyer);  // never a first-time buyer when buy-to-let
    btl.principal = 100000.0;
    btl.monthlyInterestRate = 0.003;
    btl.monthlyPayment = 300.0;  // principal * r
    btl.nPayments = 2;
    CHECK(btl.makeMonthlyPayment() == 300.0);
    // 100000 * (1 + 0.003) - 300: 1.003 is not exact in binary, so only to the last bits
    CHECK(close(100000.0, btl.principal, 1e-15));
    CHECK(close(300.0 + 100000.0, btl.makeMonthlyPayment(), 1e-15));
    CHECK(btl.principal == 0.0);
    CHECK(bank.ended.size() == 1);
}

TEST_CASE("paying off part of a mortgage scales the payment down", "[phase3][housing]") {
    CountingLender bank;
    MortgageAgreement mortgage(bank, false, false);
    mortgage.principal = 1000.0;
    mortgage.monthlyPayment = 100.0;
    mortgage.nPayments = 12;
    CHECK(mortgage.payoff(250.0) == 250.0);
    CHECK(mortgage.principal == 750.0);
    CHECK(mortgage.monthlyPayment == 75.0);  // 100 * (1000 - 250) / 1000
    CHECK(mortgage.nPayments == 12);
    CHECK(bank.ended.empty());
    CHECK(mortgage.payoff(5000.0) == 750.0);  // never more than is owed
    CHECK(mortgage.principal == 0.0);
    CHECK(mortgage.nPayments == 0);
    CHECK(bank.ended.size() == 1);
}

TEST_CASE("market record comparators order by price, then quality or yield, then id", "[phase3][housing]") {
    const FixedYields stats;
    House q1(1, 1);
    House q5(2, 5);
    const HousingMarketRecord::PQComparator pq;
    const HousingMarketRecord::PYComparator py;

    HouseOfferRecord cheap(0, q1, 100000.0, false, 0, stats);
    HouseOfferRecord dear(1, q1, 200000.0, false, 0, stats);
    HouseOfferRecord dearBetter(2, q5, 200000.0, false, 0, stats);
    HouseOfferRecord dearBetterLater(3, q5, 200000.0, false, 0, stats);

    // Price first
    CHECK(pq.XYCompare(&cheap, &dear) < 0);
    CHECK(pq.XCompare(&dear, &dearBetter) == 0);
    // Equal price: higher quality first, then lower id
    CHECK(pq.XYCompare(&dearBetter, &dear) < 0);
    CHECK(pq.XYCompare(&dearBetter, &dearBetterLater) < 0);
    CHECK(pq.XYCompare(&dearBetter, &dearBetter) == 0);
    CHECK(pq.YCompare(&dearBetter, &dear) > 0);

    // Yield = 0.05 * 100,000 * (quality + 1) / price
    CHECK(close(0.05 * 200000.0 / 100000.0, cheap.getYield()));
    CHECK(close(0.05 * 600000.0 / 200000.0, dearBetter.getYield()));
    CHECK(py.XYCompare(&dearBetter, &dear) < 0);  // equal price: higher yield first
    CHECK(py.YCompare(&dear, &dearBetter) < 0);

    // A NaN price is unordered: neither less nor greater, so ordered containers treat it as equal
    HouseOfferRecord nan(4, q1, std::nan(""), false, 0, stats);
    CHECK(pq.XCompare(&nan, &cheap) == std::partial_ordering::unordered);
    CHECK_FALSE(pq.XYCompare(&nan, &cheap) < 0);
    CHECK_FALSE(pq.XYCompare(&cheap, &nan) < 0);

    // Bids by price, then id
    HouseBidderRecord b1 = bid(10, 150000.0);
    HouseBidderRecord b2 = bid(11, 150000.0);
    HouseBidderRecord b3 = bid(12, 120000.0);
    const HouseBidderRecord::PComparator byPrice;
    CHECK(byPrice.compare(&b1, &b2) < 0);
    CHECK(byPrice.compare(&b3, &b1) < 0);
    std::vector<HouseBidderRecord*> bids{&b2, &b1, &b3};
    std::sort(bids.begin(), bids.end(), byPrice);
    CHECK(bids == std::vector<HouseBidderRecord*>{&b3, &b1, &b2});
    CHECK(b1.getQuality() == 0);
}

TEST_CASE("an offer's price change updates its yield but not its initial price", "[phase3][housing]") {
    const FixedYields stats;
    House house(1, 3);
    HouseOfferRecord offer(7, house, 400000.0, true, 12, stats);
    CHECK(offer.getId() == 7);
    CHECK(offer.getQuality() == 3);
    CHECK(&offer.getHouse() == &house);
    CHECK(offer.isBTLOffer());
    CHECK(offer.gettInitialListing() == 12);
    CHECK(close(0.05 * 400000.0 / 400000.0, offer.getYield()));

    offer.setPrice(320000.0);
    CHECK(offer.getPrice() == 320000.0);
    CHECK(offer.getInitialListedPrice() == 400000.0);
    CHECK(close(0.05 * 400000.0 / 320000.0, offer.getYield()));
    offer.setPrice(0.0);  // a non-positive price leaves the yield as it was
    CHECK(close(0.05 * 400000.0 / 320000.0, offer.getYield()));

    HouseOfferRecord free(8, house, 0.0, false, 0, stats);
    CHECK(free.getYield() == 0.0);

    HouseBidderRecord b = bid(9, 1.0);
    offer.matchWith(b);
    CHECK(offer.getMatchedBids() == std::vector<HouseBidderRecord*>{&b});
}

TEST_CASE("offers in a price-quality queue: the best house a bid can afford", "[phase3][housing]") {
    // The sale market's use of PriorityQueue2D with these records (phase 5 builds on this)
    const FixedYields stats;
    House h1(1, 2);
    House h2(2, 6);
    House h3(3, 9);
    HouseOfferRecord o1(0, h1, 150000.0, false, 0, stats);
    HouseOfferRecord o2(1, h2, 200000.0, false, 0, stats);
    HouseOfferRecord o3(2, h3, 400000.0, false, 0, stats);
    housing::utilities::PriorityQueue2D<HousingMarketRecord*, HousingMarketRecord::PQComparator> offers;
    offers.add(&o1);
    offers.add(&o2);
    offers.add(&o3);
    offers.sortPriorities();

    const auto bestFor = [&](double price) -> HousingMarketRecord* {
        HouseBidderRecord b = bid(100, price);
        const std::optional<HousingMarketRecord*> found = offers.peek(&b);
        return found ? *found : nullptr;
    };
    CHECK(bestFor(100000.0) == nullptr);  // cannot afford anything
    CHECK(bestFor(150000.0) == &o1);
    CHECK(bestFor(399999.0) == &o2);       // best quality at or below the bid
    CHECK(bestFor(1e9) == &o3);
    offers.remove(&o2);
    CHECK(bestFor(399999.0) == &o1);
}
