// Unit tests of the collectors (src/collectors): values worked out by hand for small cases, and
// the rules of the output files (which months, which lines). The Java reference test
// (collectors_reference_test.cpp) checks them against Java on a larger world.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <memory>
#include <string>
#include <vector>

#include "collectors/core_indicators.hpp"
#include "collectors/credit_supply.hpp"
#include "collectors/household_stats.hpp"
#include "collectors/housing_market_stats.hpp"
#include "collectors/micro_data_recorder.hpp"
#include "collectors/transaction_recorder.hpp"
#include "housing/agents/household.hpp"
#include "housing/contracts/house.hpp"
#include "housing/markets/housing_market_record.hpp"
#include "support/agent_world.hpp"

using namespace housing;
using namespace housing::collectors;
using namespace housing::test;
using Catch::Approx;

namespace {

/// A market with no offers or bids, for the statistics' before and after clearing records.
struct EmptyMarket {
    explicit EmptyMarket(AgentWorld& w) : draws(w.rng), market(w.config, ids, w.housingStats, w.time, draws, sink) {}
    RecordIdPool ids;
    RandomClearingDraws draws;
    RecordingTransactions sink;
    HouseSaleMarket market;
};

std::string readFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

}  // namespace

TEST_CASE("market statistics start from the reference prices and an HPI of 1", "[phase6][collectors]") {
    AgentWorld w("v4.26");
    HousingMarketStats stats(w.config, w.referencePrices, w.time);  // the constructor initialises
    const auto& reference = w.referencePrices.getReferencePricePerQuality();
    double sum = 0.0;
    for (std::int32_t q = 0; q < w.config.derivedParams.N_QUALITIES; ++q) sum += reference[static_cast<std::size_t>(q)];
    CHECK(stats.getHPI() == 1.0);
    CHECK(stats.getAnnualHPA() == 0.0);
    CHECK(stats.getLongTermHPA() == 0.0);
    CHECK(stats.getQoQHousePriceGrowth() == 0.0);
    CHECK(stats.getExpAvSalePrice() == sum / w.config.derivedParams.N_QUALITIES);
    CHECK(stats.getExpAvSalePriceForQuality(3) == reference[3]);
    CHECK(stats.getHPIRecord().size() == static_cast<std::size_t>(w.config.derivedParams.HPI_RECORD_LENGTH));
    // The most expensive quality affordable at a price
    CHECK(stats.getMaxQualityForPrice(reference[0] / 2) == -1);
    CHECK(stats.getMaxQualityForPrice(reference[3]) == 3);
}

TEST_CASE("a month of sales updates the averages, the HPI and its growth", "[phase6][collectors]") {
    AgentWorld w("v4.26");
    HousingMarketStats stats(w.config, w.referencePrices, w.time);
    EmptyMarket empty(w);
    const auto& reference = w.referencePrices.getReferencePricePerQuality();
    const double alpha = w.config.derivedParams.SMOOTHING_FACTOR;
    const double decay = w.config.MARKET_AVERAGE_PRICE_DECAY;
    const double expAvSalePrice0 = stats.getExpAvSalePrice();

    // Month 3: two sales of quality 0 at twice its reference price, listed in months 1 and 2
    w.time = 3;
    stats.preClearingRecord(empty.market, w.time);
    Household buyer(w.env, 1, 40.0);
    House house1(1, 0);
    House house2(2, 0);
    const HouseOfferRecord sale1(1, house1, 2.0 * reference[0], false, 1, w.housingStats);
    const HouseOfferRecord sale2(2, house2, 2.0 * reference[0], false, 2, w.housingStats);
    const HouseBidderRecord bid(3, &buyer, 3.0 * reference[0], false, 0.0);
    stats.recordTransaction(bid, sale1);
    stats.recordTransaction(bid, sale2);
    // Counts only become visible after clearing (except the number of sales)
    CHECK(stats.getnSalesForQuality(0) == 0);
    stats.postClearingRecord(empty.market);

    CHECK(stats.getnSales() == 2);
    CHECK(stats.getnSalesForQuality(0) == 2);
    CHECK(stats.getAvSalePrice() == 2.0 * reference[0]);
    CHECK(stats.getAvMonthsOnMarket() == 1.5);  // (3 - 1 + 3 - 2) / 2
    CHECK(stats.getExpAvMonthsOnMarket() == Approx(alpha * 1.5));
    CHECK(stats.getExpAvSalePrice() == Approx(alpha * 2.0 * reference[0] + (1.0 - alpha) * expAvSalePrice0));
    CHECK(stats.getHPI() == 2.0);
    // Last quarter's HPI (1 + 1 + 2) over the same quarter a year earlier (1 + 1 + 1)
    CHECK(stats.getAnnualHPA() == Approx(4.0 / 3.0 - 1.0));
    CHECK(stats.getQoQHousePriceGrowth() == Approx(100.0 / 3.0));
    // Quality 0: averaged with this month's price, then relaxed towards HPI times its reference price
    const double averaged = alpha * 2.0 * reference[0] + (1.0 - alpha) * reference[0];
    CHECK(stats.getExpAvSalePriceForQuality(0) == Approx(decay * averaged + (1.0 - decay) * 2.0 * reference[0]));
    // Quality 1: no sales, only relaxed
    CHECK(stats.getExpAvSalePriceForQuality(1) == Approx(decay * reference[1] + (1.0 - decay) * 2.0 * reference[1]));
    // No mortgage on these houses: neither first-time buyer nor buy-to-let sales
    CHECK(stats.getnFTBSales() == 0);
    CHECK(stats.getnBTLSales() == 0);

    // A month without sales keeps the HPI
    w.time = 4;
    stats.preClearingRecord(empty.market, w.time);
    stats.postClearingRecord(empty.market);
    CHECK(stats.getnSales() == 0);
    CHECK(stats.getHPI() == 2.0);
    CHECK(stats.getAvSalePrice() == 0.0);

    // init() restarts a simulation on the same object: back to the reference prices
    stats.init();
    CHECK(stats.getHPI() == 1.0);
    CHECK(stats.getnSales() == 0);
    CHECK(stats.getExpAvSalePrice() == expAvSalePrice0);
    CHECK(stats.getExpAvSalePriceForQuality(0) == reference[0]);
    CHECK(stats.getExpAvMonthsOnMarket() == 0.0);
    CHECK(stats.getAnnualHPA() == 0.0);
}

TEST_CASE("rental statistics give occupancy and yields per quality", "[phase6][collectors]") {
    AgentWorld w("v4.26");
    HousingMarketStats sale(w.config, w.referencePrices, w.time);
    RentalMarketStats rental(w.config, w.referencePrices, sale, w.time);
    CHECK(rental.getExpAvFlowYield() == w.config.RENT_GROSS_YIELD);
    CHECK(rental.getAvOccupancyForQuality(0) == 1.0);
    CHECK(rental.getExpAvSalePriceForQuality(2) == w.referencePrices.getReferenceRentalPricePerQuality()[2]);

    EmptyMarket empty(w);
    rental.preClearingRecord(empty.market, 0);
    rental.postClearingRecord(empty.market);
    // Nothing let: occupancy 1 (no months on the market), yield of rent over price for a full year
    const double rent = rental.getExpAvSalePriceForQuality(2);
    CHECK(rental.getAvOccupancyForQuality(2) == 1.0);
    CHECK(rental.getAvFlowYieldForQuality(2) == Approx(rent * 12.0 / sale.getExpAvSalePriceForQuality(2)));
    // Without lettings the average yield keeps its value, and its moving average follows it
    CHECK(rental.getAvFlowYield() == w.config.RENT_GROSS_YIELD);
    CHECK(rental.getExpAvFlowYield() == Approx(w.config.RENT_GROSS_YIELD));
}

TEST_CASE("bids at or above the average price of the lowest quality are counted", "[phase6][collectors]") {
    AgentWorld w("v4.26");
    HousingMarketStats sale(w.config, w.referencePrices, w.time);
    Population households;
    HouseholdStats stats(w.config, households, sale, w.time);
    const double average = sale.getExpAvSalePriceForQuality(0);
    stats.countNonBTLBidsAboveExpAvSalePrice(average);  // at the average: counted
    stats.countNonBTLBidsAboveExpAvSalePrice(std::nextafter(average, 0.0));
    stats.countBTLBidsAboveExpAvSalePrice(average);
    stats.countBTLBidsAboveExpAvSalePrice(2.0 * average);
    stats.addRentalCashOutflow(100.0);
    stats.addRentalCashOutflow(50.0);
    // Counters are reported once the month is recorded, then start again
    CHECK(stats.getnNonBTLBidsAboveExpAvSalePrice() == 0);
    stats.record(10);
    CHECK(stats.getnNonBTLBidsAboveExpAvSalePrice() == 1);
    CHECK(stats.getnBTLBidsAboveExpAvSalePrice() == 2);
    CHECK(stats.getRentalCashOutflow() == 150.0);
    CHECK(stats.getnEmptyHouses() == 10);  // no households
    stats.record(10);
    CHECK(stats.getnNonBTLBidsAboveExpAvSalePrice() == 0);
    CHECK(stats.getRentalCashOutflow() == 0.0);
}

TEST_CASE("credit statistics: new loans by type and twelve-month credit growth", "[phase6][collectors]") {
    AgentWorld w("v4.26");
    CreditSupply credit(w.config.TARGET_POPULATION, w.config.ROLLING_WINDOW_SIZE_FOR_CORE_INDICATORS);
    Bank bank(w.config, w.centralBank, w.rentalStats, credit);
    const Borrower ftb{true, 30.0, 4000.0, 48000.0, 4.5, 50000.0, true};
    const Borrower mover{false, 45.0, 5000.0, 60000.0, 4.5, 100000.0, false};

    credit.preClearingResetCounters(0);
    const auto loan1 = bank.requestLoan(ftb, 200000.0, 40000.0, true);
    const auto loan2 = bank.requestLoan(mover, 250000.0, 100000.0, true);
    credit.postClearingRecord(bank);
    CHECK(credit.getnNewFTBMortgages() == 1);
    CHECK(credit.getnNewFTBMortgagesToBTL() == 1);  // a first-time buyer with the investor gene
    CHECK(credit.getnNewHMMortgages() == 1);
    CHECK(credit.getnNewBTLMortgages() == 0);
    CHECK(credit.getNewCreditToFTB() == loan1->principal);
    CHECK(credit.getNewCreditToHM() == loan2->principal);
    CHECK(credit.getOO_ltv()[0].at(0) == loan1->principal / (loan1->principal + loan1->downPayment));
    CHECK(credit.getOO_lti()[0].at(1) == loan2->principal / 60000.0);
    CHECK(credit.getnStockMortgages() == 2);
    CHECK(credit.getTotalOOCredit() == loan1->principal + loan2->principal);
    CHECK(credit.getNetCreditGrowth() == 0.0);  // no stock a year ago

    // Twelve months later, half the credit is repaid: growth -50%
    for (std::int32_t t = 1; t <= 12; ++t) {
        credit.preClearingResetCounters(t);
        if (t == 12) {
            loan1->principal /= 2.0;
            loan2->principal /= 2.0;
        }
        credit.postClearingRecord(bank);
    }
    CHECK(credit.getNetCreditGrowth() == Approx(-0.5));
    CHECK(credit.getnNewFTBMortgages() == 0);
    // Month 12 reused month 0's slot of the rolling window (of 6 months), so its loans are gone
    CHECK(credit.getnNewMortgagesArray()[0] == 0);

    // init() restarts a simulation on the same object: no loans, no credit
    credit.init();
    CHECK(credit.getTotalOOCredit() == 0.0);
    CHECK(credit.getOO_ltv()[1].empty());
    CHECK(credit.getnNewMortgagesArray()[1] == 0);
}

TEST_CASE("core indicator helpers follow Java's arithmetic", "[phase6][collectors]") {
    // Mean of the values at and above the median of all months together
    CHECK(meanAboveMedian({{1.0, 5.0}, {3.0}, {2.0, 4.0}}) == 4.0);
    CHECK(meanAboveMedian({{1.0, 2.0}, {}}) == 2.0);
    CHECK(std::isnan(meanAboveMedian({{}, {}})));
    CHECK(meanOfSums({1.0, 2.0}, {1, 3}) == 0.75);
    CHECK(std::isnan(meanOfSums({0.0}, {0})));
    // Java's integer division drops the fraction
    CHECK(integerMean({1, 2}) == 1.0);
    CHECK(integerMean({3, 3, 4}) == 3.0);
    // Java's (int) cast
    CHECK(toInt32(-2.7) == -2);
    CHECK(toInt32(std::numeric_limits<double>::quiet_NaN()) == 0);
    CHECK(toInt32(3e9) == std::numeric_limits<std::int32_t>::max());
    CHECK(toInt32(-3e9) == std::numeric_limits<std::int32_t>::min());
}

TEST_CASE("micro data are sampled every 12 months from month 996", "[phase6][collectors]") {
    CHECK_FALSE(MicroDataRecorder::isSampled(984));
    CHECK(MicroDataRecorder::isSampled(996));
    CHECK_FALSE(MicroDataRecorder::isSampled(997));
    CHECK(MicroDataRecorder::isSampled(1008));

    config::Config config = versionConfig("v4.26");
    config.recordHouseholdID = true;
    config.recordEmploymentIncome = false;
    config.recordRentalIncome = false;
    config.recordBankBalance = false;
    config.recordHousingWealth = false;
    config.recordTotalDebt = false;
    config.recordNHousesOwned = false;
    config.recordHousingStatus = false;
    config.recordAge = false;
    config.recordConsumption = false;
    config.recordSavingRate = true;
    const auto folder = std::filesystem::temp_directory_path() / "housing-micro-data-test";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    {
        MicroDataRecorder micro(config, folder.generic_string() + "/");
        micro.openSingleRunSingleVariableFiles(3);
        for (const std::int32_t t : {995, 996, 1007, 1008}) {
            micro.timeStampSingleRunSingleVariableFiles(t);
            micro.recordHouseholdID(t, 7);
            micro.recordHouseholdID(t, 8);
            micro.recordSavingRate(t, 0.123456);
        }
        micro.finishRun();
    }
    CHECK(readFile(folder / "HouseholdID-run3.csv") == "996; 7; 8\n1008; 7; 8");
    CHECK(readFile(folder / "SavingRate-run3.csv") == "996; 0.1235\n1008; 0.1235");
    CHECK_FALSE(std::filesystem::exists(folder / "Age-run3.csv"));
    std::filesystem::remove_all(folder);
}

TEST_CASE("transactions are written from the configured month on", "[phase6][collectors]") {
    AgentWorld w("v4.26");
    config::Config config = w.config;
    config.recordTransactions = true;
    config.recordNBidUpFrequency = true;
    config.TIME_TO_START_RECORDING_TRANSACTIONS = 10;
    const auto folder = std::filesystem::temp_directory_path() / "housing-transactions-test";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    {
        TransactionRecorder recorder(config, folder.generic_string() + "/", w.rentalStats, w.time);
        recorder.openSingleRunFiles(1);
        Household tenant(w.env, 1, 30.0);
        Household landlord(w.env, 2, 50.0);
        House house(5, 2);
        house.owner = &landlord;
        const HouseOfferRecord letting(1, house, 800.0, false, 8, w.housingStats);
        const HouseBidderRecord rent(2, &tenant, 850.0, false, 0.0);
        w.time = 9;
        recorder.recordRentalTransaction(rent, letting);  // before month 10: not written
        w.time = 10;
        recorder.recordRentalTransaction(rent, letting);
        std::array<std::int32_t, HousingMarket::kBidUpBins> bidUps{};
        bidUps[0] = 4;
        bidUps[20] = 1;
        recorder.recordNBidUpFrequency(10, bidUps);
        recorder.finishRun();
    }
    const std::string rentals = readFile(folder / "RentalTransactions-run1.csv");
    const auto lines = std::count(rentals.begin(), rentals.end(), '\n');
    CHECK(lines == 1);  // the header, then one transaction (Java starts each row with a line break)
    CHECK(rentals.substr(rentals.find('\n') + 1).rfind("10; 5; 2; 800.00; 8; 800.00; 1; 30.00; ", 0) == 0);
    const std::string bidUps = readFile(folder / "NBidUpFrequency-run1.csv");
    CHECK(bidUps.substr(bidUps.find('\n') + 1) == "10; 4; 0; 0; 0; 0; 0; 0; 0; 0; 0; 0; 0; 0; 0; 0; 0; 0; 0; 0; 0; 1");
    std::filesystem::remove_all(folder);
}
