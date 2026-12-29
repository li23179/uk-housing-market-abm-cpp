// The agents (src/housing: Government, Bank, HouseholdBehaviour) against the Java dumps
// agents/<version>.csv, made by housing.AgentReferenceDump from the same config and input files.
//
// Every decision is replayed with the same random draws Java was given, so the check is exact up
// to floating-point rounding. Yes/no decisions are compared as their probability (the Java dump
// finds it by bisecting on the draw).

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "housing/agents/bank.hpp"
#include "housing/agents/government.hpp"
#include "housing/agents/household.hpp"
#include "housing/agents/household_behaviour.hpp"
#include "housing/contracts/house.hpp"
#include "housing/markets/housing_market_record.hpp"
#include "support/agent_world.hpp"
#include "support/reference_data.hpp"

using namespace housing;
using namespace housing::test;

namespace {

/// Tolerances (relative, with an absolute floor for results near zero). Taxes and most bank
/// figures are a few multiplications, but Math.pow and Math.exp may differ from <cmath> in the
/// last bit, which the amortisation factor r / (1 - (1 + r)^-n) and the logistic choices amplify
/// a little. The inverse CDFs of the mark-up Pdfs and the down-payment log-normal go through the
/// same 1e-11 integration error as the data tests. Largest differences seen are reported with
/// the test.
constexpr double kArithmetic = 1e-12;
constexpr double kIntegrated = 1e-11;
constexpr double kAbsolute = 1e-9;

double num(const std::map<std::string, std::string>& parts, const std::string& key) {
    return doubleFromBits(field(parts, key));
}

std::int32_t integer(const std::map<std::string, std::string>& parts, const std::string& key) {
    return std::stoi(field(parts, key));
}

Profile profileFrom(const std::map<std::string, std::string>& parts) {
    Profile p;
    p.ftb = field(parts, "ftb") == "1";
    p.age = num(parts, "age");
    p.income = num(parts, "income");
    p.balance = num(parts, "balance");
    p.lti = num(parts, "lti");
    p.pct = num(parts, "pct");
    p.u1 = num(parts, "u1");
    p.u2 = num(parts, "u2");
    p.u3 = num(parts, "u3");
    return p;
}

/// The case without its trailing ";field=..." or ";what=..." part.
std::string stem(const std::string& caseName) { return caseName.substr(0, caseName.rfind(';')); }

/// Owns the houses, records and agreements the household cases need.
struct Holdings {
    std::vector<std::unique_ptr<House>> houses;
    std::vector<std::unique_ptr<HouseOfferRecord>> records;
    std::int32_t nextHouseId = 1;

    House& newHouse(std::int32_t quality) {
        return *houses.emplace_back(std::make_unique<House>(nextHouseId++, quality));
    }

    /// AgentReferenceDump.ownHouses: a debt-free home of quality 10 and nExtra investment
    /// properties of quality q with interest-only mortgages.
    std::vector<House*> own(AgentWorld& w, Household& h, std::int32_t nExtra, std::int32_t q, double principal,
                            std::int32_t nPayments) {
        House& home = newHouse(10);
        HouseholdTestAccess::addPayment(h, home, std::make_shared<MortgageAgreement>(w.bank, false, h.isFirstTimeBuyer()));
        home.owner = &h;
        home.resident = &h;
        HouseholdTestAccess::setHome(h, &home);
        std::vector<House*> extras;
        for (std::int32_t i = 0; i < nExtra; ++i) {
            House& house = newHouse(q);
            auto mortgage = std::make_shared<MortgageAgreement>(w.bank, true, false);
            mortgage->principal = principal;
            mortgage->nPayments = nPayments;
            mortgage->monthlyInterestRate = 0.04 / w.config.constants.MONTHS_IN_YEAR;
            mortgage->monthlyPayment = principal * mortgage->monthlyInterestRate;
            HouseholdTestAccess::addPayment(h, house, mortgage);
            house.owner = &h;
            extras.push_back(&house);
        }
        return extras;
    }
};

/// The bank scenario of AgentReferenceDump.dumpBankScenario, replayed: case -> value.
std::map<std::string, double> replayBankScenario(AgentWorld& w) {
    std::map<std::string, double> results;
    RecordingCreditSupply credit;
    Bank bank(w.config, w.centralBank, w.rentalStats, credit);
    std::vector<std::shared_ptr<MortgageAgreement>> loans;  // the households' side of the loans
    for (int month = 0; month < 6; ++month) {
        for (int j = 0; j < 8; ++j) {
            Profile p;
            p.ftb = j % 2 == 0;
            p.age = 28.0 + 3.0 * j;
            p.income = 20000.0 + 7000.0 * j + 3000.0 * month;
            p.balance = 15000.0 + 9000.0 * j;
            const std::string key = "fn=bank.scenario;month=" + std::to_string(month) + ";j=" + std::to_string(j);
            p.lti = bank.getLoanToIncomeLimit(p.ftb);
            results[key + ";what=lti"] = p.lti;
            const double max = bank.getMaxMortgagePrice(p.borrower(), true);
            results[key + ";what=maxPrice"] = max;
            const double price = 0.9 * max;
            bank.acceptApprovalInPrincipleLetter(p.balance, price, p.income, p.ftb);
            if (j % 3 != 2) {
                loans.push_back(bank.requestLoan(p.borrower(), price, 0.5 * p.balance, true));
                results[key + ";what=homeLoan"] = loans.back()->principal;
            }
            if (j == 7) {
                const double maxBTL = bank.getMaxMortgagePrice(p.borrower(), false);
                results[key + ";what=maxPriceBTL"] = maxBTL;
                loans.push_back(bank.requestLoan(p.borrower(), 0.8 * std::min(maxBTL, 2.0e6), 0.0, false));
                results[key + ";what=btlLoan"] = loans.back()->principal;
            }
        }
        bank.step(1000);
        const std::string key = "fn=bank.scenario;month=" + std::to_string(month);
        results[key + ";what=rate"] = bank.getMortgageInterestRate();
        results[key + ";what=spread"] = bank.getInterestSpread();
        results[key + ";what=nMortgages"] = static_cast<double>(bank.mortgages().size());
    }
    // A month without lending in a small population: the rate falls to the base rate floor
    bank.step(10);
    results["fn=bank.scenario;month=6;what=rate"] = bank.getMortgageInterestRate();
    results["fn=bank.scenario;month=6;what=spread"] = bank.getInterestSpread();
    return results;
}

}  // namespace

TEST_CASE("agents match Java for v0, v4.0 and v4.26", "[phase4][agents][java-reference]") {
    Differences differences;
    std::size_t total = 0;
    for (const std::string version : {"v0", "v4.0", "v4.26"}) {
        INFO("version " << version);
        AgentWorld w(version);
        const std::int32_t nQualities = w.config.derivedParams.N_QUALITIES;
        const double notInvestor = std::nextafter(1.0, 0.0);
        const HouseholdBehaviour b0(w.env, 0.5, 0.37, notInvestor, 0.5);
        const std::map<std::string, double> scenario = replayBankScenario(w);
        std::map<std::string, MortgageAgreement> approvals;
        std::int32_t nextHouseholdId = 1;

        // A household with this profile (the constructor's own draws are overwritten)
        auto household = [&](const Profile& p) {
            auto h = std::make_unique<Household>(w.env, nextHouseholdId++, p.age);
            HouseholdTestAccess::apply(*h, w.env, p);
            return h;
        };

        MismatchLog log;
        std::map<std::string, std::size_t> rows;
        for (const ReferenceRow& row : readReference("agents/" + version + ".csv")) {
            const auto parts = parseCase(row.caseName);
            const std::string fn = field(parts, "fn");
            ++rows[fn];
            const double expected = row.type == "double" ? doubleFromBits(row.bits) : 0.0;
            auto close = [&](double actual, double relative) {
                differences.add(fn, expected, actual);
                log.checkClose(row, actual, relative, kAbsolute);
            };

            if (fn == "tax") {
                close(w.government.incomeTaxDue(num(parts, "income")), kArithmetic);
            } else if (fn == "ni") {
                close(w.government.class1NICsDue(num(parts, "income")), kArithmetic);
            } else if (fn == "bank.maxPrice") {
                close(w.bank.getMaxMortgagePrice(profileFrom(parts).borrower(), field(parts, "home") == "1"), kArithmetic);
            } else if (fn == "bank.approval") {
                const std::string key = stem(row.caseName);
                auto it = approvals.find(key);
                if (it == approvals.end()) {
                    it = approvals
                             .emplace(key, w.bank.requestApproval(profileFrom(parts).borrower(), num(parts, "price"),
                                                                  num(parts, "dd"), field(parts, "home") == "1"))
                             .first;
                }
                const MortgageAgreement& a = it->second;
                const std::string f = field(parts, "field");
                if (f == "nPayments") {
                    log.checkInt(row, a.nPayments);
                } else {
                    close(f == "principal"             ? a.principal
                          : f == "downPayment"         ? a.downPayment
                          : f == "monthlyPayment"      ? a.monthlyPayment
                          : f == "monthlyInterestRate" ? a.monthlyInterestRate
                                                       : a.purchasePrice,
                          kArithmetic);
                }
            } else if (fn == "bank.scenario") {
                const auto it = scenario.find(row.caseName);
                REQUIRE(it != scenario.end());
                if (row.type == "int") {
                    log.checkInt(row, static_cast<std::int64_t>(it->second));
                } else {
                    close(it->second, kArithmetic);
                }
            } else if (fn == "behaviour.new") {
                const HouseholdBehaviour b(w.env, num(parts, "pct"), num(parts, "u1"), num(parts, "u2"), num(parts, "u3"));
                const std::string what = field(parts, "what");
                if (what == "investor") {
                    log.checkInt(row, b.isPropertyInvestor() ? 1 : 0);
                } else {
                    log.checkDouble(row, what == "propensity" ? b.getPropensityToSave() : b.getBTLCapGainCoefficient());
                }
            } else if (fn == "behaviour.consumption") {
                close(b0.getDesiredConsumption(num(parts, "balance"), num(parts, "income"), num(parts, "disposable")),
                      kIntegrated);
            } else if (fn == "behaviour.purchasePrice") {
                close(b0.updateDesiredPurchasePrice(num(parts, "income"), num(parts, "z")), kArithmetic);
            } else if (fn == "behaviour.rentPrice") {
                close(b0.getDesiredRentPrice(num(parts, "income"), num(parts, "net"), num(parts, "z")), kArithmetic);
            } else if (fn == "behaviour.salePrice") {
                close(b0.getInitialSalePrice(integer(parts, "q"), num(parts, "principal"), num(parts, "u")), kIntegrated);
            } else if (fn == "behaviour.rentListing") {
                close(b0.getInitialRentPrice(integer(parts, "q"), num(parts, "u")), kIntegrated);
            } else if (fn == "behaviour.downpayment") {
                const auto h = household(profileFrom(parts));
                close(h->behaviour().decideDownPayment(*h, num(parts, "price"), field(parts, "home") == "1", num(parts, "z")),
                      kIntegrated);
            } else if (fn == "behaviour.buy") {
                const auto h = household(profileFrom(parts));
                const double desired = num(parts, "desired");
                const double price = std::min(desired, w.bank.getMaxMortgagePrice(h->borrower(), true));
                const double dd = h->behaviour().decideDownPayment(*h, price, true, 0.0);
                const std::string what = field(parts, "what");
                if (what == "price") {
                    close(price, kArithmetic);
                } else if (what == "downpayment") {
                    close(dd, kIntegrated);
                } else {
                    close(h->behaviour().probabilityToBuyRatherThanRent(*h, price, dd, desired), kIntegrated);
                }
            } else if (fn == "behaviour.sell") {
                const auto h = household(profileFrom(parts));
                Holdings holdings;
                const std::vector<House*> extras = holdings.own(w, *h, integer(parts, "nExtra"), integer(parts, "q"),
                                                                num(parts, "principal"), integer(parts, "nPayments"));
                House& target = *extras.front();
                if (field(parts, "let") == "1") {
                    auto& record = holdings.records.emplace_back(std::make_unique<HouseOfferRecord>(
                        0, target, num(parts, "rent"), false, 0, w.housingStats));
                    target.putForRent(record.get());
                }
                close(h->behaviour().probabilityToSellInvestmentProperty(target, *h), kArithmetic);
            } else if (fn == "behaviour.invest") {
                const auto h = household(profileFrom(parts));
                Holdings holdings;
                (void)holdings.own(w, *h, integer(parts, "nOwned") - 1, nQualities / 2, 0.0, 0);
                close(h->behaviour().probabilityToBuyInvestmentProperty(*h), kIntegrated);
            } else if (fn == "behaviour.rethinkSale" || fn == "behaviour.rethinkRent") {
                House house(1, nQualities / 2);
                const HouseOfferRecord offer(0, house, num(parts, "price"), false, 0, w.housingStats);
                close(fn == "behaviour.rethinkSale" ? b0.rethinkHouseSalePrice(offer, num(parts, "u"), num(parts, "z"))
                                                    : b0.rethinkHouseRentPrice(offer, num(parts, "u"), num(parts, "z")),
                      kArithmetic);
            } else {
                FAIL("unknown case " << row.caseName);
            }
        }
        INFO(log.summary());
        CHECK(log.failures() == 0);
        // Every kind of row is present, so a dump that silently lost a section fails
        CHECK(rows.size() == 17);
        CHECK(rows["bank.approval"] == 252U * 2U * 3U * 3U * 6U);
        CHECK(rows["behaviour.sell"] == 1728U);
        total += log.checked();
    }
    INFO(differences.summary());
    CHECK(total > 90000);
}
