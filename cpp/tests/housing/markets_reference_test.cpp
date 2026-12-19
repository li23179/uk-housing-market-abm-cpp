// The sale and rental markets (src/housing/housing_market) against the Java dumps
// markets/<version>.csv, made by housing.MarketReferenceDump from the same config.
//
// Every scenario's operations (offers, bids, price changes, withdrawals, clearings) are replayed
// in order on a C++ market, with the same random choices the Java market's clearing made. Record
// ids, yields, transactions (which bid got which offer, at which price, in which order), bid-up
// counts and the queues left after each clearing must all match Java.
//
// As in the Java dump, transactions are recorded instead of completed: this checks the market
// mechanism. Completing them is the agents' code (phase 4) and is checked by markets_test.cpp.

#include <catch2/catch_test_macros.hpp>

#include <boost/math/distributions/geometric.hpp>

#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

#include "housing/house.hpp"
#include "housing/household.hpp"
#include "housing/housing_market.hpp"
#include "housing/housing_market_record.hpp"
#include "support/agent_world.hpp"
#include "support/reference_data.hpp"

using namespace housing;
using namespace housing::test;

namespace {

/// Offer yields are a product and a quotient of the market statistics; the reference prices they
/// use differ from Java's by up to 1.3e-9 absolute on prices of 1e5 and more (see the data tests).
constexpr double kYieldTolerance = 1e-12;

double num(const std::map<std::string, std::string>& parts, const std::string& key) {
    return doubleFromBits(field(parts, key));
}

std::int32_t integer(const std::map<std::string, std::string>& parts, const std::string& key) {
    return std::stoi(field(parts, key));
}

/// The choices the Java market's clearing made, given back in the same order. A request that
/// does not match the next recorded draw (a bid-up count where Java chose a winning bid, or a
/// choice among a different number of bids) means the C++ clearing took another path: it throws.
class ScriptedDraws : public ClearingDraws {
public:
    struct Draw {
        bool uniform = true;
        double u = 0.0;         ///< the uniform commons-math turned into a bid-up count
        std::int32_t n = 0;     ///< nextInt's bound
        std::int32_t result = 0;
    };

    std::int32_t nBidUps(double pSuccessfulBid) override {
        const Draw d = take();
        if (!d.uniform) throw std::runtime_error("C++ drew a bid-up count where Java chose among " + std::to_string(d.n) + " bids");
        // commons-math's GeometricDistribution.sample(): the smallest k >= 0 with P(X <= k) >= u
        if (pSuccessfulBid >= 1.0) return 0;
        const boost::math::geometric_distribution<double> geometric(pSuccessfulBid);
        std::int32_t k = 0;
        while (boost::math::cdf(geometric, k) < d.u) ++k;
        return k;
    }

    std::int32_t winningBid(std::int32_t n) override {
        const Draw d = take();
        if (d.uniform) throw std::runtime_error("C++ chose among " + std::to_string(n) + " bids where Java drew a bid-up count");
        if (d.n != n) {
            throw std::runtime_error("C++ chose among " + std::to_string(n) + " bids, Java among " + std::to_string(d.n));
        }
        return d.result;
    }

    std::deque<Draw> script;

private:
    Draw take() {
        if (script.empty()) throw std::runtime_error("C++ drew more than Java did");
        Draw d = script.front();
        script.pop_front();
        return d;
    }
};

struct Sold {
    std::int32_t offerId;
    std::int32_t bidId;
    double price;
};

/// A market that records its transactions instead of completing them, like the Java dump's.
template <typename Market>
class LoggedMarket : public Market {
public:
    using Market::Market;
    std::vector<Sold> sold;

protected:
    void completeTransaction(HouseBidderRecord& purchase, HouseOfferRecord& sale) override {
        sold.push_back(Sold{sale.getId(), purchase.getId(), sale.getPrice()});
    }
};

class NoTransactions : public TransactionSink {
public:
    void recordTransaction(const HouseBidderRecord&, const HouseOfferRecord&) override {}
};

/// The rows of one scenario and market, grouped by step, in file order.
struct Scenario {
    std::string name;
    bool sale = true;
    std::vector<std::vector<const ReferenceRow*>> steps;
};

std::vector<Scenario> scenarios(const std::vector<ReferenceRow>& rows) {
    std::vector<Scenario> result;
    std::string lastScenario;
    std::string lastStep;
    for (const ReferenceRow& row : rows) {
        const auto parts = parseCase(row.caseName);
        const std::string scenario = field(parts, "scenario") + "/" + field(parts, "market");
        if (scenario != lastScenario) {
            result.push_back(Scenario{scenario, field(parts, "market") == "sale", {}});
            lastScenario = scenario;
            lastStep.clear();
        }
        const std::string& step = field(parts, "step");
        if (step != lastStep) {
            result.back().steps.emplace_back();
            lastStep = step;
        }
        result.back().steps.back().push_back(&row);
    }
    return result;
}

/// Counts of what was compared, so the test fails if it compared nothing of a kind.
struct Counts {
    std::size_t offers = 0, bids = 0, updates = 0, removes = 0, clears = 0, draws = 0, sold = 0, bidUps = 0;
};

template <typename Market>
void replay(AgentWorld& w, const Scenario& scenario, MismatchLog& log, Counts& counts) {
    RecordIdPool recordIds;
    ScriptedDraws draws;
    NoTransactions transactions;
    LoggedMarket<Market> market(w.config, recordIds, w.housingStats, w.time, draws, transactions);
    std::map<std::int32_t, std::unique_ptr<Household>> households;
    std::vector<std::unique_ptr<House>> houses;
    std::map<std::int32_t, HouseOfferRecord*> offers;
    std::int32_t nextHouseholdId = 1;

    auto household = [&](std::int32_t index) -> Household& {
        auto& h = households[index];
        if (h == nullptr) h = std::make_unique<Household>(w.env, nextHouseholdId++, 40.0);
        return *h;
    };

    for (const auto& step : scenario.steps) {
        const auto first = parseCase(step.front()->caseName);
        const std::string op = field(first, "op");
        if (op == "offer") {
            House& house = *houses.emplace_back(std::make_unique<House>(integer(first, "house"), integer(first, "quality")));
            const std::int32_t owner = integer(first, "owner");
            if (owner >= 0) house.owner = &household(owner);
            HouseOfferRecord& offer = market.offer(house, num(first, "price"), field(first, "btl") == "1");
            offers[offer.getId()] = &offer;
            log.checkInt(*step.at(0), offer.getId());
            log.checkClose(*step.at(1), offer.getYield(), kYieldTolerance);
            log.checkInt(*step.at(2), offer.isBTLOffer() ? 1 : 0);
            ++counts.offers;
        } else if (op == "bid") {
            market.bid(household(integer(first, "bidder")), num(first, "price"), field(first, "btl") == "1", num(first, "dp"));
            log.checkInt(*step.at(0), market.getBids().back()->getId());
            ++counts.bids;
        } else if (op == "update") {
            HouseOfferRecord& offer = *offers.at(integer(first, "offer"));
            market.updateOffer(offer, num(first, "price"));
            log.checkInt(*step.at(0), market.getnHousesOnMarket());
            log.checkClose(*step.at(1), offer.getYield(), kYieldTolerance);
            ++counts.updates;
        } else if (op == "remove") {
            const std::int32_t id = integer(first, "offer");
            market.removeOffer(*offers.at(id));
            offers.erase(id);
            log.checkInt(*step.at(0), market.getnHousesOnMarket());
            ++counts.removes;
        } else if (op == "clear") {
            for (const ReferenceRow* row : step) {
                const auto parts = parseCase(row->caseName);
                if (field(parts, "what") != "draw") continue;
                ScriptedDraws::Draw d;
                d.uniform = field(parts, "kind") == "u";
                if (d.uniform) {
                    d.u = doubleFromBits(row->bits);
                } else {
                    d.n = integer(parts, "n");
                    d.result = intFromBits(row->bits);
                }
                draws.script.push_back(d);
                ++counts.draws;
            }
            market.sold.clear();
            market.clearMarket();
            log.check(*step.front(), draws.script.empty(),
                      std::to_string(draws.script.size()) + " of Java's draws left unused");
            // Transactions, bid-ups and the queues left, against Java's rows of each kind
            std::size_t nSold = 0, nPQ = 0, nPY = 0;
            std::vector<const HousingMarketRecord*> pq(market.getOffersPQ().begin(), market.getOffersPQ().end());
            std::vector<const HousingMarketRecord*> py;
            if constexpr (std::is_same_v<Market, HouseSaleMarket>) {
                py.assign(market.getOffersPY().begin(), market.getOffersPY().end());
            }
            for (const ReferenceRow* row : step) {
                const auto parts = parseCase(row->caseName);
                const std::string what = field(parts, "what");
                const auto k = static_cast<std::size_t>(row->index);
                if (what == "sold") {
                    ++nSold;
                    const bool exists = k < market.sold.size();
                    log.check(*row, exists && market.sold[k].offerId == integer(parts, "offer") &&
                                        market.sold[k].bidId == integer(parts, "bid"),
                              exists ? "offer=" + std::to_string(market.sold[k].offerId) +
                                           ";bid=" + std::to_string(market.sold[k].bidId)
                                     : "no such transaction");
                    if (exists) log.checkDouble(*row, market.sold[k].price);
                    ++counts.sold;
                } else if (what == "bidups") {
                    log.checkInt(*row, market.getnBidUpFrequency().at(k));
                    ++counts.bidUps;
                } else if (what == "pq") {
                    ++nPQ;
                    log.checkInt(*row, k < pq.size() ? pq[k]->getId() : -1);
                } else if (what == "py") {
                    ++nPY;
                    log.checkInt(*row, k < py.size() ? py[k]->getId() : -1);
                }
            }
            log.check(*step.front(), nSold == market.sold.size(),
                      std::to_string(market.sold.size()) + " transactions, Java " + std::to_string(nSold));
            log.check(*step.front(), nPQ == pq.size(), std::to_string(pq.size()) + " offers left, Java " + std::to_string(nPQ));
            log.check(*step.front(), nPY == py.size(), std::to_string(py.size()) + " offers left by yield, Java " + std::to_string(nPY));
            // Sold offers are gone: only those left can be changed later
            offers.clear();
            for (const HousingMarketRecord* record : pq) {
                offers[record->getId()] = static_cast<HouseOfferRecord*>(const_cast<HousingMarketRecord*>(record));
            }
            ++counts.clears;
        } else {
            FAIL("unknown op " << op << " in " << step.front()->caseName);
        }
    }
}

}  // namespace

TEST_CASE("markets match Java on scripted offers and bids for v0, v4.0 and v4.26", "[phase5][markets][java-reference]") {
    for (const std::string version : {"v0", "v4.0", "v4.26"}) {
        INFO("version " << version);
        AgentWorld w(version);
        const auto rows = readReference("markets/" + version + ".csv");
        MismatchLog log;
        Counts counts;
        std::size_t nScenarios = 0;
        for (const Scenario& scenario : scenarios(rows)) {
            INFO("scenario " << scenario.name);
            if (scenario.sale) {
                replay<HouseSaleMarket>(w, scenario, log, counts);
            } else {
                replay<HouseRentalMarket>(w, scenario, log, counts);
            }
            ++nScenarios;
        }
        INFO(log.summary());
        INFO("compared: " << counts.offers << " offers, " << counts.bids << " bids, " << counts.updates << " price changes, "
                          << counts.removes << " withdrawals, " << counts.clears << " clearings with " << counts.draws
                          << " draws and " << counts.sold << " transactions");
        CHECK(log.failures() == 0);
        // Every scenario and every kind of operation was compared (4 scenarios on each market)
        CHECK(nScenarios == 8);
        CHECK(counts.offers > 300);
        CHECK(counts.bids > 5000);
        CHECK(counts.updates > 50);
        CHECK(counts.removes > 40);
        CHECK(counts.clears == 16);
        CHECK(counts.draws > 500);
        CHECK(counts.sold > 400);
        CHECK(counts.bidUps == 16 * HousingMarket::kBidUpBins);
        CHECK(log.checked() > 8000);
    }
}
