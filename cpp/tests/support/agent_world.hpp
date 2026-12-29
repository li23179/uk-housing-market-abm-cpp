#pragma once

// Test support for the agents: a version's config, a complete Environment with fixed market
// statistics and either recording markets (which only keep what agents give them) or the real
// markets, and direct access to a household's state.
//
// The fixed statistics are those of AgentReferenceDump's stubs, so the C++ agents see exactly
// what the Java agents saw when the dump was made.

#include <cmath>
#include <cstdint>
#include <list>
#include <map>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "config/config.hpp"
#include "data/demographics.hpp"
#include "data/government.hpp"
#include "data/house_sale_market.hpp"
#include "housing/agents/bank.hpp"
#include "housing/agents/central_bank.hpp"
#include "housing/agents/environment.hpp"
#include "housing/agents/government.hpp"
#include "housing/agents/household.hpp"
#include "housing/contracts/house.hpp"
#include "housing/markets/housing_market.hpp"
#include "housing/markets/housing_market_record.hpp"
#include "housing/markets/market_interfaces.hpp"

namespace housing::test {

/// The config of an input-data version with its "src/main/resources/..." paths pointed at the
/// version's own folder, as the Java dumps and run-java.sh do.
[[nodiscard]] config::Config versionConfig(const std::string& version);

/// Largest relative difference from Java seen per function, reported with a test so the
/// tolerances can be judged against what is actually observed.
class Differences {
public:
    void add(const std::string& fn, double expected, double actual);
    [[nodiscard]] std::string summary() const;

private:
    struct Worst {
        double relative = 0.0;
        double expected = 0.0;  ///< Java's value where the largest difference was seen
    };
    std::map<std::string, Worst> worst_;
};

// AgentReferenceDump's stub values
constexpr double kStubSalePriceFactor = 1.1;
constexpr double kStubHPI = 1.05;
constexpr double kStubLongTermHPA = 0.02;
constexpr double kStubRentFactor = 0.95;
constexpr double kStubExpAvFlowYield = 0.045;
constexpr double kStubAvOccupancy = 0.93;
constexpr double kStubAvFlowYield = 0.05;

class StubHousingMarketStats : public HousingMarketStatsView, public OfferYieldSource {
public:
    explicit StubHousingMarketStats(const data::HouseSaleMarket& prices, std::int32_t nQualities)
        : prices_(&prices), nQualities_(nQualities) {}
    [[nodiscard]] double getReferencePriceForQuality(std::int32_t q) const override {
        return prices_->getReferencePricePerQuality().at(static_cast<std::size_t>(q));
    }
    [[nodiscard]] double getExpAvSalePriceForQuality(std::int32_t q) const override {
        return kStubSalePriceFactor * getReferencePriceForQuality(q);
    }
    [[nodiscard]] double getHPI() const override { return kStubHPI; }
    [[nodiscard]] double getLongTermHPA() const override { return kStubLongTermHPA; }
    /// As collectors.HousingMarketStats.getMaxQualityForPrice.
    [[nodiscard]] std::int32_t getMaxQualityForPrice(double price) const override {
        std::int32_t q = nQualities_ - 1;
        while (q >= 0 && getExpAvSalePriceForQuality(q) > price) --q;
        return q;
    }
    /// OfferYieldSource, for HouseOfferRecord.
    [[nodiscard]] double getAvFlowYieldForQuality(std::int32_t /*q*/) const override { return kStubAvFlowYield; }

private:
    const data::HouseSaleMarket* prices_;
    std::int32_t nQualities_;
};

class StubRentalMarketStats : public RentalMarketStatsView {
public:
    explicit StubRentalMarketStats(const data::HouseSaleMarket& prices) : prices_(&prices) {}
    [[nodiscard]] double getExpAvSalePriceForQuality(std::int32_t q) const override {
        return kStubRentFactor * prices_->getReferenceRentalPricePerQuality().at(static_cast<std::size_t>(q));
    }
    [[nodiscard]] double getExpAvFlowYield() const override { return kStubExpAvFlowYield; }
    [[nodiscard]] double getAvOccupancyForQuality(std::int32_t /*q*/) const override { return kStubAvOccupancy; }

private:
    const data::HouseSaleMarket* prices_;
};

/// A market that keeps the offers and bids it is given, as the phase 5 markets will (listing a
/// house points it at its record; withdrawing it clears that).
class RecordingMarket : public HousingMarketPort {
public:
    struct Bid {
        Household* buyer;
        double price;
        bool BTLBid;
        double desiredDownPayment;
    };

    RecordingMarket(bool isSaleMarket, const OfferYieldSource& yields, const std::int32_t& time)
        : isSaleMarket_(isSaleMarket), yields_(&yields), time_(&time) {}

    HouseOfferRecord& offer(House& house, double price, bool BTLOffer) override;
    void updateOffer(HouseOfferRecord& offer, double newPrice) override { offer.setPrice(newPrice); }
    void removeOffer(HouseOfferRecord& offer) override;
    void bid(Household& buyer, double price, bool BTLBid, double desiredDownPayment) override {
        bids.push_back(Bid{&buyer, price, BTLBid, desiredDownPayment});
    }

    std::list<HouseOfferRecord> offers;
    std::vector<Bid> bids;

private:
    bool isSaleMarket_;
    const OfferYieldSource* yields_;
    const std::int32_t* time_;
    std::int32_t nextId_ = 0;
};

/// Keeps every transaction a real market reports.
class RecordingTransactions : public TransactionSink {
public:
    struct Transaction {
        House* house;
        Household* buyer;
        double price;
        std::int32_t nMatchedBids;
    };
    void recordTransaction(const HouseBidderRecord& purchase, const HouseOfferRecord& sale) override {
        transactions.push_back(Transaction{&sale.getHouse(), purchase.getBidder(), sale.getPrice(),
                                           static_cast<std::int32_t>(sale.getMatchedBids().size())});
    }
    std::vector<Transaction> transactions;
};

class RecordingHouseholdStats : public HouseholdStatsSink {
public:
    void countNonBTLBidsAboveExpAvSalePrice(double) override { ++nonBTLBids; }
    void countBTLBidsAboveExpAvSalePrice(double) override { ++btlBids; }
    void addNonHousingConsumption(double amount) override { nonHousingConsumption += amount; }
    void addRentalCashOutflow(double amount) override { rentalCashOutflow += amount; }
    void addDownpaymentCashOutflow(double amount) override { downpaymentCashOutflow += amount; }
    void addMortgagePrincipalPayment(double amount) override { mortgagePrincipalPayment += amount; }
    void addMortgageInterestPayment(double amount) override { mortgageInterestPayment += amount; }

    int nonBTLBids = 0;
    int btlBids = 0;
    double nonHousingConsumption = 0.0;
    double rentalCashOutflow = 0.0;
    double downpaymentCashOutflow = 0.0;
    double mortgagePrincipalPayment = 0.0;
    double mortgageInterestPayment = 0.0;
};

class RecordingCreditSupply : public CreditSupplySink {
public:
    void recordLoan(const Borrower& /*borrower*/, const MortgageAgreement& mortgage) override {
        ++nLoans;
        totalPrincipal += mortgage.principal;
    }
    int nLoans = 0;
    double totalPrincipal = 0.0;
};

/// Which markets the agents of an AgentWorld use.
enum class Markets {
    recording,  ///< saleMarket and rentalMarket: keep offers and bids, never clear
    real,       ///< realSaleMarket and realRentalMarket (phase 5)
};

/// Everything one run's agents need, for a given input-data version.
struct AgentWorld {
    explicit AgentWorld(const std::string& version, std::uint64_t seed = 1, Markets markets = Markets::recording);

    config::Config config;
    data::Government governmentData;
    data::HouseSaleMarket referencePrices;
    data::Demographics demographicsData;
    AgentData data;
    std::mt19937_64 rng;
    Government government;
    CentralBank centralBank;
    StubHousingMarketStats housingStats;
    StubRentalMarketStats rentalStats;
    RecordingCreditSupply creditSupply;
    Bank bank;
    std::int32_t time = 0;
    RecordingMarket saleMarket;
    RecordingMarket rentalMarket;
    RecordIdPool recordIds;
    RandomClearingDraws clearingDraws;
    RecordingTransactions sales;
    RecordingTransactions lettings;
    HouseSaleMarket realSaleMarket;
    HouseRentalMarket realRentalMarket;
    RecordingHouseholdStats householdStats;
    Environment env;
};

/// A household's state, as AgentReferenceDump.Profile sets it.
struct Profile {
    bool ftb = false;
    double age = 40.0;
    double income = 40000.0;
    double balance = 20000.0;
    double lti = 4.5;
    double pct = 0.5;
    double u1 = 0.37;
    double u2 = std::nextafter(1.0, 0.0);  // not an investor
    double u3 = 0.5;

    [[nodiscard]] Borrower borrower() const {
        return Borrower{ftb, age, income / 12.0, income, lti, balance, false};
    }
};

}  // namespace housing::test

namespace housing {

/// Declared a friend by Household: sets up a household's state directly.
struct HouseholdTestAccess {
    static void apply(Household& h, Environment& env, const test::Profile& p) {
        h.age_ = p.age;
        h.incomePercentile_ = p.pct;
        h.behaviour_ = HouseholdBehaviour(env, p.pct, p.u1, p.u2, p.u3);
        h.annualGrossEmploymentIncome_ = p.income;
        h.monthlyGrossEmploymentIncome_ = p.income / env.config.constants.MONTHS_IN_YEAR;
        h.bankBalance_ = p.balance;
        h.isFirstTimeBuyer_ = p.ftb;
        h.persistentLTILimit_ = p.lti;
    }
    static void setBankBalance(Household& h, double balance) { h.bankBalance_ = balance; }
    /// Add a house and its payment agreement, as Java's housePayments.put.
    static void addPayment(Household& h, House& house, std::shared_ptr<PaymentAgreement> payment) {
        h.housePayments_[&house] = std::move(payment);
    }
    static void setHome(Household& h, House* home) { h.home_ = home; }
};

}  // namespace housing
