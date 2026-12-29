// The collectors (src/collectors) against the Java dumps collectors/<version>.csv and the output
// files in collectors/<version>/, made by housing.CollectorReferenceDump from the same config.
//
// The dump runs the Java collectors on a scripted world: households with given profiles, houses
// built and sold to them, a real bank lending to them and the real markets clearing their bids.
// This test replays every operation in order on the same C++ world (households, bank, markets and
// collectors), giving the markets the draws Java's clearing made. Every value the collectors
// report must match Java's, and every output file must be identical to Java's, byte for byte.

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "collectors/core_indicators.hpp"
#include "collectors/credit_supply.hpp"
#include "collectors/household_stats.hpp"
#include "collectors/housing_market_stats.hpp"
#include "collectors/micro_data_recorder.hpp"
#include "collectors/recorder.hpp"
#include "collectors/transaction_recorder.hpp"
#include "data/government.hpp"
#include "data/house_sale_market.hpp"
#include "housing/agents/bank.hpp"
#include "housing/agents/central_bank.hpp"
#include "housing/agents/construction.hpp"
#include "housing/agents/environment.hpp"
#include "housing/agents/government.hpp"
#include "housing/agents/household.hpp"
#include "housing/contracts/house.hpp"
#include "housing/markets/housing_market.hpp"
#include "housing/markets/housing_market_record.hpp"
#include "support/agent_world.hpp"
#include "support/reference_data.hpp"
#include "support/scripted_draws.hpp"

using namespace housing;
using namespace housing::collectors;
using namespace housing::test;

namespace {

/// Everything is the same arithmetic as Java's except the reference prices and rents, which come
/// from commons-math's inverse-CDF solver in Java, accurate to 1e-9 absolute (see the data
/// tests): up to 2e-12 relative on a rent of about 600. Rental statistics inherit that (largest
/// seen: 4e-12 relative). Growth rates are differences of HPIs, so their error is absolute: up to
/// 2e-12 for the rental HPA, and 100 times that for the quarterly growth in percent (largest
/// seen: 2e-10).
constexpr double kRelativeTolerance = 1e-10;
constexpr double kAbsoluteTolerance = 1e-9;

/// The version's config with every output switched on, as CollectorReferenceDump.switchOnOutput.
config::Config dumpConfig(const std::string& version) {
    config::Config c = versionConfig(version);
    c.recordTransactions = true;
    c.TIME_TO_START_RECORDING_TRANSACTIONS = 984 + 3;
    c.recordNBidUpFrequency = true;
    c.recordCoreIndicators = true;
    c.recordQualityBandPrice = true;
    c.recordHouseholdID = true;
    c.recordEmploymentIncome = true;
    c.recordRentalIncome = true;
    c.recordBankBalance = true;
    c.recordHousingWealth = true;
    c.recordTotalDebt = true;
    c.recordNHousesOwned = true;
    c.recordHousingStatus = true;
    c.recordAge = true;
    c.recordConsumption = true;
    c.recordSavingRate = true;
    return c;
}

/// What every run of a version shares.
struct Inputs {
    explicit Inputs(const std::string& version)
        : config(dumpConfig(version)), governmentData(config), referencePrices(config), data(config) {}
    config::Config config;
    data::Government governmentData;
    data::HouseSaleMarket referencePrices;
    AgentData data;
};

/// One run's world: agents, markets, collectors and the run's recorders.
struct Run {
    Run(const Inputs& in, const std::string& folder)
        : config(in.config),
          government(config, in.governmentData),
          centralBank(config),
          saleStats(config, in.referencePrices, time),
          rentalStats(config, in.referencePrices, saleStats, time),
          yields(saleStats, rentalStats),
          householdStats(config, households, saleStats, time),
          creditSupply(config.TARGET_POPULATION, config.ROLLING_WINDOW_SIZE_FOR_CORE_INDICATORS),
          bank(config, centralBank, rentalStats, creditSupply),
          saleMarket(config, recordIds, yields, time, saleDraws, saleStats),
          rentalMarket(config, recordIds, yields, time, rentalDraws, rentalStats),
          coreIndicators(config, creditSupply, householdStats, saleStats, bank),
          env{config, in.data, rng, government, centralBank, bank, saleMarket, rentalMarket,
              saleStats, rentalStats, householdStats, time},
          construction(env, households),
          transactionRecorder(config, folder, rentalStats, time),
          microDataRecorder(config, folder) {
        saleStats.setTransactionRecorder(&transactionRecorder);
        rentalStats.setTransactionRecorder(&transactionRecorder);
        householdStats.setMicroDataRecorder(&microDataRecorder);
        // Each run builds its own world, initialised by the constructors (Java reuses its objects
        // and calls init() on them before each run)
    }

    [[nodiscard]] RunCollectors collectors() const {
        return RunCollectors{householdStats, saleStats, rentalStats, creditSupply, coreIndicators};
    }

    const config::Config& config;
    std::int32_t time = 0;
    std::mt19937_64 rng{1};
    Government government;
    CentralBank centralBank;
    Population households;
    HousingMarketStats saleStats;
    RentalMarketStats rentalStats;
    MarketStatsYields yields;
    HouseholdStats householdStats;
    CreditSupply creditSupply;
    Bank bank;
    RecordIdPool recordIds;
    ScriptedDraws saleDraws;
    ScriptedDraws rentalDraws;
    HouseSaleMarket saleMarket;
    HouseRentalMarket rentalMarket;
    CoreIndicators coreIndicators;
    Environment env;
    Construction construction;
    TransactionRecorder transactionRecorder;
    MicroDataRecorder microDataRecorder;
    std::map<std::int32_t, std::unique_ptr<House>> houses;
};

double num(const std::map<std::string, std::string>& parts, const std::string& key) {
    return doubleFromBits(field(parts, key));
}

std::int32_t integer(const std::map<std::string, std::string>& parts, const std::string& key) {
    return std::stoi(field(parts, key));
}

/// The rows of one step, in file order.
std::vector<std::vector<const ReferenceRow*>> steps(const std::vector<ReferenceRow>& rows) {
    std::vector<std::vector<const ReferenceRow*>> result;
    std::string last;
    for (const ReferenceRow& row : rows) {
        const auto parts = parseCase(row.caseName);
        const std::string key = field(parts, "run") + "/" + field(parts, "step");
        if (key != last) {
            result.emplace_back();
            last = key;
        }
        result.back().push_back(&row);
    }
    return result;
}

using Values = std::vector<double>;

template <typename T>
Values values(const std::vector<T>& v) {
    return Values(v.begin(), v.end());
}

/// Every value CollectorReferenceDump reports, by collector and name, as doubles (counts too).
std::map<std::string, std::function<Values()>> reportedValues(const Run& r) {
    std::map<std::string, std::function<Values()>> v;
    const auto market = [&v](const std::string& c, const HousingMarketStats& s, bool sale) {
        v[c + "nBuyers"] = [&s] { return Values{double(s.getnBuyers())}; };
        v[c + "nBTLBuyers"] = [&s] { return Values{double(s.getnBTLBuyers())}; };
        v[c + "nSellers"] = [&s] { return Values{double(s.getnSellers())}; };
        v[c + "nNewSellers"] = [&s] { return Values{double(s.getnNewSellers())}; };
        v[c + "nBTLSellers"] = [&s] { return Values{double(s.getnBTLSellers())}; };
        v[c + "nUnsoldNewBuild"] = [&s] { return Values{double(s.getnUnsoldNewBuild())}; };
        v[c + "nSales"] = [&s] { return Values{double(s.getnSales())}; };
        v[c + "nSalesArray"] = [&s] { return values(s.getnSalesArray()); };
        v[c + "nFTBSales"] = [&s] { return Values{double(s.getnFTBSales())}; };
        v[c + "nBTLSales"] = [&s] { return Values{double(s.getnBTLSales())}; };
        v[c + "expAvMonthsOnMarketPerQuality"] = [&s] { return s.getExpAvMonthsOnMarketPerQuality(); };
        v[c + "nSalesPerQuality"] = [&s] { return values(s.getnSalesPerQuality()); };
        v[c + "expAvMonthsOnMarket"] = [&s] { return Values{s.getExpAvMonthsOnMarket()}; };
        v[c + "expAvSalePricePerQuality"] = [&s] { return s.getExpAvSalePricePerQuality(); };
        v[c + "expAvSalePrice"] = [&s] { return Values{s.getExpAvSalePrice()}; };
        v[c + "HPI"] = [&s] { return Values{s.getHPI()}; };
        v[c + "HPIRecord"] = [&s] { return Values(s.getHPIRecord().begin(), s.getHPIRecord().end()); };
        v[c + "annualHPA"] = [&s] { return Values{s.getAnnualHPA()}; };
        v[c + "longTermHPA"] = [&s] { return Values{s.getLongTermHPA()}; };
        v[c + "QoQHousePriceGrowth"] = [&s] { return Values{s.getQoQHousePriceGrowth()}; };
        v[c + "avBidPrice"] = [&s] { return Values{s.getAvBidPrice()}; };
        v[c + "avOfferPrice"] = [&s] { return Values{s.getAvOfferPrice()}; };
        v[c + "avSalePrice"] = [&s] { return Values{s.getAvSalePrice()}; };
        v[c + "avMonthsOnMarket"] = [&s] { return Values{s.getAvMonthsOnMarket()}; };
        v[c + "avSalePricePerQuality"] = [&s] { return s.getAvSalePricePerQuality(); };
        // The prices CollectorReferenceDump asks about
        const double low = sale ? 50000.0 : 100.0;
        const double high = sale ? 1e9 : 1e6;
        v[c + "maxQualityForPrice"] = [&s, low, high] {
            const std::int32_t mid = s.getReferencePricePerQuality().size() > 0
                                         ? static_cast<std::int32_t>(s.getReferencePricePerQuality().size()) / 2
                                         : 0;
            return Values{double(s.getMaxQualityForPrice(low)),
                          double(s.getMaxQualityForPrice(s.getExpAvSalePriceForQuality(mid))),
                          double(s.getMaxQualityForPrice(high))};
        };
    };
    market("sale;name=", r.saleStats, true);
    market("rental;name=", r.rentalStats, false);
    const RentalMarketStats& rs = r.rentalStats;
    v["rental;name=avOccupancyPerQuality"] = [&rs] { return rs.getAvOccupancyPerQuality(); };
    v["rental;name=avFlowYieldPerQuality"] = [&rs] { return rs.getAvFlowYieldPerQuality(); };
    v["rental;name=avFlowYield"] = [&rs] { return Values{rs.getAvFlowYield()}; };
    v["rental;name=expAvFlowYield"] = [&rs] { return Values{rs.getExpAvFlowYield()}; };

    const HouseholdStats& h = r.householdStats;
    const std::string hh = "households;name=";
    v[hh + "nBTL"] = [&h] { return Values{double(h.getnBTL())}; };
    v[hh + "nActiveBTL"] = [&h] { return Values{double(h.getnActiveBTL())}; };
    v[hh + "nBTLOwnerOccupier"] = [&h] { return Values{double(h.getnBTLOwnerOccupier())}; };
    v[hh + "nBTLHomeless"] = [&h] { return Values{double(h.getnBTLHomeless())}; };
    v[hh + "nBTLBankruptcies"] = [&h] { return Values{double(h.getnBTLBankruptcies())}; };
    v[hh + "nNonBTLOwnerOccupier"] = [&h] { return Values{double(h.getnNonBTLOwnerOccupier())}; };
    v[hh + "nRenting"] = [&h] { return Values{double(h.getnRenting())}; };
    v[hh + "nNonBTLHomeless"] = [&h] { return Values{double(h.getnNonBTLHomeless())}; };
    v[hh + "nNonBTLBankruptcies"] = [&h] { return Values{double(h.getnNonBTLBankruptcies())}; };
    v[hh + "activeBTLAnnualisedNetTotalIncome"] = [&h] { return Values{h.getActiveBTLAnnualisedNetTotalIncome()}; };
    v[hh + "ownerOccupierAnnualisedNetTotalIncome"] = [&h] { return Values{h.getOwnerOccupierAnnualisedNetTotalIncome()}; };
    v[hh + "rentingAnnualisedNetTotalIncome"] = [&h] { return Values{h.getRentingAnnualisedNetTotalIncome()}; };
    v[hh + "homelessAnnualisedNetTotalIncome"] = [&h] { return Values{h.getHomelessAnnualisedNetTotalIncome()}; };
    v[hh + "avStockYield"] = [&h] { return Values{h.getAvStockYield()}; };
    v[hh + "nonHousingConsumption"] = [&h] { return Values{h.getNonHousingConsumption()}; };
    v[hh + "rentalCashOutflow"] = [&h] { return Values{h.getRentalCashOutflow()}; };
    v[hh + "downpaymentCashOutflow"] = [&h] { return Values{h.getDownpaymentCashOutflow()}; };
    v[hh + "mortgagePrincipalPayment"] = [&h] { return Values{h.getMortgagePrincipalPayment()}; };
    v[hh + "mortgageInterestPayment"] = [&h] { return Values{h.getMortgageInterestPayment()}; };
    v[hh + "totalFinancialWealth"] = [&h] { return Values{h.getTotalFinancialWealth()}; };
    v[hh + "totalHousingNetWealth"] = [&h] { return Values{h.getTotalHousingNetWealth()}; };
    v[hh + "totalHousingGrossWealth"] = [&h] { return Values{h.getTotalHousingGrossWealth()}; };
    v[hh + "nEmptyHouses"] = [&h] { return Values{double(h.getnEmptyHouses())}; };
    v[hh + "BTLStockFraction"] = [&h] { return Values{h.getBTLStockFraction()}; };
    v[hh + "nNonBTLBidsAboveExpAvSalePrice"] = [&h] { return Values{double(h.getnNonBTLBidsAboveExpAvSalePrice())}; };
    v[hh + "nBTLBidsAboveExpAvSalePrice"] = [&h] { return Values{double(h.getnBTLBidsAboveExpAvSalePrice())}; };

    const CreditSupply& cs = r.creditSupply;
    const std::string cr = "credit;name=";
    for (std::size_t slot = 0; slot < cs.getOO_ltv().size(); ++slot) {
        v[cr + "OO_ltv;slot=" + std::to_string(slot)] = [&cs, slot] { return cs.getOO_ltv()[slot]; };
        v[cr + "OO_lti;slot=" + std::to_string(slot)] = [&cs, slot] { return cs.getOO_lti()[slot]; };
    }
    v[cr + "BTL_ltv_sums"] = [&cs] { return cs.getBTL_ltv_sums(); };
    v[cr + "interestRate"] = [&cs] { return Values{cs.getInterestRate()}; };
    v[cr + "nStockMortgages"] = [&cs] { return Values{double(cs.getnStockMortgages())}; };
    v[cr + "nNewMortgagesArray"] = [&cs] { return values(cs.getnNewMortgagesArray()); };
    v[cr + "nNewFTBMortgages"] = [&cs] { return Values{double(cs.getnNewFTBMortgages())}; };
    v[cr + "nNewFTBMortgagesArray"] = [&cs] { return values(cs.getnNewFTBMortgagesArray()); };
    v[cr + "nNewFTBMortgagesToBTL"] = [&cs] { return Values{double(cs.getnNewFTBMortgagesToBTL())}; };
    v[cr + "nNewHMMortgages"] = [&cs] { return Values{double(cs.getnNewHMMortgages())}; };
    v[cr + "nNewBTLMortgages"] = [&cs] { return Values{double(cs.getnNewBTLMortgages())}; };
    v[cr + "nNewBTLMortgagesArray"] = [&cs] { return values(cs.getnNewBTLMortgagesArray()); };
    v[cr + "totalBTLCredit"] = [&cs] { return Values{cs.getTotalBTLCredit()}; };
    v[cr + "totalOOCredit"] = [&cs] { return Values{cs.getTotalOOCredit()}; };
    v[cr + "netCreditGrowth"] = [&cs] { return Values{cs.getNetCreditGrowth()}; };
    v[cr + "newCreditToFTB"] = [&cs] { return Values{cs.getNewCreditToFTB()}; };
    v[cr + "newCreditToHM"] = [&cs] { return Values{cs.getNewCreditToHM()}; };
    v[cr + "newCreditToBTL"] = [&cs] { return Values{cs.getNewCreditToBTL()}; };
    v[cr + "newCreditTotal"] = [&cs] { return Values{cs.getNewCreditTotal()}; };

    const CoreIndicators& ci = r.coreIndicators;
    const std::string co = "core;name=";
    v[co + "ownerOccupierLTVMeanAboveMedian"] = [&ci] { return Values{ci.getOwnerOccupierLTVMeanAboveMedian()}; };
    v[co + "ownerOccupierLTIMeanAboveMedian"] = [&ci] { return Values{ci.getOwnerOccupierLTIMeanAboveMedian()}; };
    v[co + "buyToLetLTVMean"] = [&ci] { return Values{ci.getBuyToLetLTVMean()}; };
    v[co + "householdCreditGrowth"] = [&ci] { return Values{ci.getHouseholdCreditGrowth()}; };
    v[co + "mortgageDebtToIncome"] = [&ci] { return Values{ci.getMortgageDebtToIncome()}; };
    v[co + "OOMortgageDebtToIncome"] = [&ci] { return Values{ci.getOOMortgageDebtToIncome()}; };
    v[co + "mortgageApprovals"] = [&ci] { return Values{double(ci.getMortgageApprovals())}; };
    v[co + "housingTransactions"] = [&ci] { return Values{double(ci.getHousingTransactions())}; };
    v[co + "advancesToFTB"] = [&ci] { return Values{double(ci.getAdvancesToFTB())}; };
    v[co + "advancesToBTL"] = [&ci] { return Values{double(ci.getAdvancesToBTL())}; };
    v[co + "advancesToHM"] = [&ci] { return Values{double(ci.getAdvancesToHM())}; };
    v[co + "housePriceGrowth"] = [&ci] { return Values{ci.getHousePriceGrowth()}; };
    v[co + "priceToIncome"] = [&ci] { return Values{ci.getPriceToIncome()}; };
    v[co + "avStockRentalYield"] = [&ci] { return Values{ci.getAvStockRentalYield()}; };
    v[co + "interestRateSpread"] = [&ci] { return Values{ci.getInterestRateSpread()}; };
    return v;
}

/// The profile in an op=household case (AgentReferenceDump.Profile.key()).
Profile profile(const std::map<std::string, std::string>& parts) {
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

std::string readFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

/// The first line where two files differ, for the report.
std::string firstDifference(const std::string& expected, const std::string& actual) {
    std::istringstream e(expected), a(actual);
    std::string le, la;
    for (int line = 1;; ++line) {
        const bool he = static_cast<bool>(std::getline(e, le));
        const bool ha = static_cast<bool>(std::getline(a, la));
        if (!he && !ha) return "differs only in line endings";
        if (le != la || he != ha) {
            return "line " + std::to_string(line) + ":\n  Java: " + (he ? le : "<end>") + "\n  C++:  " + (ha ? la : "<end>");
        }
    }
}

struct Counts {
    std::size_t households = 0, builds = 0, offers = 0, updates = 0, bids = 0, clears = 0, draws = 0, relists = 0,
                months = 0, values = 0, files = 0;
};

void replay(const std::string& version, MismatchLog& log, Differences& differences, Counts& counts,
            const std::filesystem::path& folder) {
    const Inputs in(version);
    const std::string prefix = folder.generic_string() + "/";
    CoreIndicatorFiles coreIndicatorFiles(in.config, prefix);
    Recorder recorder(in.config, prefix, coreIndicatorFiles);
    std::unique_ptr<Run> run;
    std::int32_t nextHouseholdId = 1;
    std::int32_t nextHouseId = 1;
    std::map<std::int32_t, Household*> households;
    const auto house = [&run](const std::map<std::string, std::string>& parts) -> House& {
        return *run->houses.at(integer(parts, "house"));
    };

    const auto replayStep = [&](const std::vector<const ReferenceRow*>& step) {
        const ReferenceRow& first = *step.front();
        const auto parts = parseCase(first.caseName);
        const std::string op = field(parts, "op");
        if (op == "open") {
            const std::int32_t nRun = integer(parts, "run");
            run.reset();  // the previous run's world, after its files are closed
            run = std::make_unique<Run>(in, prefix);
            recorder.openSingleRunFiles(nRun);
            run->transactionRecorder.openSingleRunFiles(nRun);
            run->microDataRecorder.openSingleRunSingleVariableFiles(nRun);
            nextHouseholdId = 1;
            nextHouseId = 1;
            households.clear();
        } else if (op == "household") {
            auto& h = run->households.emplace_back(std::make_unique<Household>(run->env, nextHouseholdId++, 40.0));
            HouseholdTestAccess::apply(*h, run->env, profile(parts));
            households[h->getId()] = h.get();
            log.checkInt(first, h->getId());
            ++counts.households;
        } else if (op == "month") {
            run->time = integer(parts, "t");
            ++counts.months;
        } else if (op == "build") {
            auto& built = run->houses[nextHouseId];
            built = std::make_unique<House>(nextHouseId++, integer(parts, "quality"));
            built->owner = &run->construction;
            HouseOfferRecord& offer = run->saleMarket.offer(*built, num(parts, "price"), false);
            log.checkInt(*step.at(0), built->id);
            log.checkInt(*step.at(1), offer.getId());
            ++counts.builds;
        } else if (op == "offer") {
            HouseOfferRecord& offer = run->saleMarket.offer(house(parts), num(parts, "price"), field(parts, "btl") == "1");
            log.checkInt(first, offer.getId());
            ++counts.offers;
        } else if (op == "update") {
            run->saleMarket.updateOffer(*house(parts).getSaleRecord(), num(parts, "price"));
            log.checkInt(first, run->saleMarket.getnHousesOnMarket());
            ++counts.updates;
        } else if (op == "bid") {
            Household& h = *households.at(integer(parts, "household"));
            const double price = num(parts, "price");
            const bool btl = field(parts, "btl") == "1";
            HousingMarket* market = &run->rentalMarket;
            if (field(parts, "market") == "sale") {
                market = &run->saleMarket;
                if (btl) {
                    run->householdStats.countBTLBidsAboveExpAvSalePrice(price);
                } else {
                    run->householdStats.countNonBTLBidsAboveExpAvSalePrice(price);
                }
            }
            market->bid(h, price, btl, num(parts, "dp"));
            log.checkInt(first, market->getBids().back()->getId());
            ++counts.bids;
        } else if (op == "cashFlows") {
            run->householdStats.addNonHousingConsumption(num(parts, "consumption"));
            run->householdStats.addRentalCashOutflow(num(parts, "rent"));
            run->householdStats.addDownpaymentCashOutflow(num(parts, "downpayment"));
            run->householdStats.addMortgagePrincipalPayment(num(parts, "principal"));
            run->householdStats.addMortgageInterestPayment(num(parts, "interest"));
        } else if (op == "creditPre") {
            run->creditSupply.preClearingResetCounters(run->time);
        } else if (op == "statsPre" || op == "statsPost") {
            const bool sale = field(parts, "market") == "sale";
            HousingMarketStats& stats = sale ? static_cast<HousingMarketStats&>(run->saleStats) : run->rentalStats;
            const HousingMarket& market = sale ? static_cast<const HousingMarket&>(run->saleMarket) : run->rentalMarket;
            if (op == "statsPre") {
                stats.preClearingRecord(market, run->time);
            } else {
                stats.postClearingRecord(market);
            }
        } else if (op == "clear") {
            const bool sale = field(parts, "market") == "sale";
            HousingMarket& market = sale ? static_cast<HousingMarket&>(run->saleMarket) : run->rentalMarket;
            ScriptedDraws& draws = sale ? run->saleDraws : run->rentalDraws;
            // The queues before clearing, in order
            const std::vector<const HousingMarketRecord*> pq(market.getOffersPQ().begin(), market.getOffersPQ().end());
            std::vector<const HousingMarketRecord*> py;
            if (sale) py.assign(run->saleMarket.getOffersPY().begin(), run->saleMarket.getOffersPY().end());
            std::size_t nPQ = 0, nPY = 0;
            for (const ReferenceRow* row : step) {
                const std::string what = field(parseCase(row->caseName), "what");
                const auto k = static_cast<std::size_t>(row->index);
                if (what == "pq") {
                    ++nPQ;
                    log.checkInt(*row, k < pq.size() ? pq[k]->getId() : -1);
                } else if (what == "py") {
                    ++nPY;
                    log.checkInt(*row, k < py.size() ? py[k]->getId() : -1);
                } else if (what == "draw") {
                    draws.add(*row);
                    ++counts.draws;
                }
            }
            log.check(first, nPQ == pq.size(), std::to_string(pq.size()) + " offers, Java " + std::to_string(nPQ));
            log.check(first, nPY == py.size(), std::to_string(py.size()) + " offers by yield, Java " + std::to_string(nPY));
            market.clearMarket();
            log.check(first, draws.script.empty(), std::to_string(draws.script.size()) + " of Java's draws left unused");
            log.checkInt(*step.back(), market.getnHousesOnMarket());
            // Java's markets write their bid-up counts at the end of clearMarket
            run->transactionRecorder.recordNBidUpFrequency(run->time, market.getnBidUpFrequency());
            ++counts.clears;
        } else if (op == "relist") {
            House& h = house(parts);
            run->rentalMarket.removeOffer(*h.getRentalRecord());
            HouseOfferRecord& offer = run->rentalMarket.offer(h, num(parts, "price"), false);
            log.checkInt(first, offer.getId());
            ++counts.relists;
        } else if (op == "householdsRecord") {
            run->householdStats.record(integer(parts, "stock"));
        } else if (op == "creditPost") {
            run->creditSupply.postClearingRecord(run->bank);
        } else if (op == "bankStep") {
            run->bank.step(static_cast<std::int32_t>(run->households.size()));
        } else if (op == "write") {
            recorder.writeTimeStampResults(run->time, run->collectors());
        } else if (op == "stats") {
            const auto reported = reportedValues(*run);
            std::map<std::string, Values> cache;
            for (const ReferenceRow* row : step) {
                const auto rowParts = parseCase(row->caseName);
                std::string name = field(rowParts, "collector") + ";name=" + field(rowParts, "name");
                if (rowParts.count("slot") != 0) name += ";slot=" + field(rowParts, "slot");
                auto cached = cache.find(name);
                if (cached == cache.end()) {
                    const auto getter = reported.find(name);
                    if (getter == reported.end()) {
                        log.check(*row, false, "no C++ value " + name);
                        continue;
                    }
                    cached = cache.emplace(name, getter->second()).first;
                }
                const Values& actual = cached->second;
                const auto k = static_cast<std::size_t>(row->index);
                if (k >= actual.size()) {
                    log.check(*row, false, name + " has only " + std::to_string(actual.size()) + " elements");
                    continue;
                }
                if (row->type == "int") {
                    log.checkInt(*row, static_cast<std::int64_t>(actual[k]));
                } else {
                    log.checkClose(*row, actual[k], kRelativeTolerance, kAbsoluteTolerance);
                    differences.add(field(rowParts, "collector") + "." + field(rowParts, "name"),
                                    doubleFromBits(row->bits), actual[k]);
                }
                ++counts.values;
            }
            // Every element was compared: Java wrote as many as C++ has
            for (const auto& [name, actual] : cache) {
                std::size_t n = 0;
                for (const ReferenceRow* row : step) {
                    const auto rowParts = parseCase(row->caseName);
                    std::string rowName = field(rowParts, "collector") + ";name=" + field(rowParts, "name");
                    if (rowParts.count("slot") != 0) rowName += ";slot=" + field(rowParts, "slot");
                    if (rowName == name) ++n;
                }
                log.check(first, n == actual.size(),
                          name + ": C++ " + std::to_string(actual.size()) + " elements, Java " + std::to_string(n));
            }
        } else if (op == "finishRun") {
            recorder.finishRun();  // Java's "last" flag: CoreIndicatorFiles puts line breaks between runs
            run->transactionRecorder.finishRun();
            run->microDataRecorder.finishRun();
        } else if (op == "finish") {
            coreIndicatorFiles.finish();
        } else {
            FAIL("unknown op " << op);
        }
    };

    const auto rows = readReference("collectors/" + version + ".csv");
    for (const auto& step : steps(rows)) {
        try {
            replayStep(step);
        } catch (const std::exception& e) {
            // The C++ world took another path than Java's: report where, and stop
            log.check(*step.front(), false, std::string("threw: ") + e.what());
            return;
        }
    }
}

}  // namespace

TEST_CASE("collectors match Java on a scripted world for v0, v4.0 and v4.26", "[phase6][collectors][java-reference]") {
    for (const std::string version : {"v0", "v4.0", "v4.26"}) {
        INFO("version " << version);
        const std::filesystem::path folder = std::filesystem::temp_directory_path() / ("housing-collectors-test-" + version);
        std::filesystem::remove_all(folder);
        std::filesystem::create_directories(folder);
        MismatchLog log;
        Differences differences;
        Counts counts;
        replay(version, log, differences, counts, folder);
        INFO(log.summary());
        INFO(differences.summary());
        INFO("compared: " << counts.households << " households, " << counts.months << " months, " << counts.builds
                          << " new houses, " << counts.offers << " offers, " << counts.bids << " bids, " << counts.clears
                          << " clearings with " << counts.draws << " draws, " << counts.relists << " relistings, "
                          << counts.values << " reported values");
        CHECK(log.failures() == 0);

        // Every output file Java wrote, byte for byte, and no others
        const std::filesystem::path javaFolder = referenceDir() / "collectors" / version;
        REQUIRE(std::filesystem::is_directory(javaFolder));
        std::set<std::string> javaFiles;
        for (const auto& entry : std::filesystem::directory_iterator(javaFolder)) {
            const std::string name = entry.path().filename().string();
            javaFiles.insert(name);
            INFO("file " << name);
            const std::filesystem::path ours = folder / name;
            REQUIRE(std::filesystem::exists(ours));
            const std::string expected = readFile(entry.path());
            const std::string actual = readFile(ours);
            const std::string difference = expected == actual ? std::string("identical") : firstDifference(expected, actual);
            INFO(difference);
            CHECK(expected == actual);
            ++counts.files;
        }
        for (const auto& entry : std::filesystem::directory_iterator(folder)) {
            const std::string name = entry.path().filename().string();
            INFO("file " << name << " written by C++ only");
            CHECK(javaFiles.count(name) == 1);
        }

        // Every kind of operation and output was compared
        CHECK(counts.households == 160);
        CHECK(counts.months == 60);
        CHECK(counts.builds > 100);
        CHECK(counts.offers > 20);
        CHECK(counts.updates > 100);
        CHECK(counts.bids > 1000);
        CHECK(counts.clears == 120);
        CHECK(counts.relists > 20);
        CHECK(counts.values > 35000);
        // 2 runs of Output, QualityBandPrice, 2 transaction files, NBidUpFrequency and 11 micro
        // data files, and 15 core indicator files
        CHECK(counts.files == 2 * (2 + 2 + 1 + 11) + 15);
        std::filesystem::remove_all(folder);
    }
}
