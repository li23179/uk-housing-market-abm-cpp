#include "collectors/transaction_recorder.hpp"

#include <limits>
#include <stdexcept>
#include <utility>

#include "collectors/output_format.hpp"
#include "housing/agents/household.hpp"
#include "housing/contracts/house.hpp"
#include "housing/contracts/payment_agreement.hpp"
#include "housing/markets/housing_market_record.hpp"

namespace housing::collectors {

using housing::HouseBidderRecord;
using housing::HouseOfferRecord;
using housing::Household;

std::ofstream openOutputFile(const std::string& name) {
    std::ofstream file(name, std::ios::out | std::ios::binary | std::ios::trunc);
    if (!file) throw std::runtime_error("cannot open output file " + name);
    return file;
}

TransactionRecorder::TransactionRecorder(const config::Config& config, std::string outputFolder,
                                         const housing::RentalMarketStatsView& rentalMarketStats,
                                         const std::int32_t& time)
    : config_(&config), outputFolder_(std::move(outputFolder)), rentalMarketStats_(&rentalMarketStats), time_(&time) {}

void TransactionRecorder::openSingleRunFiles(std::int32_t nRun) {
    const std::string run = std::to_string(nRun);
    if (config_->recordTransactions) {
        saleTransactions_ = openOutputFile(outputFolder_ + "SaleTransactions-run" + run + ".csv");
        saleTransactions_ << "modelTime; "
                             "houseId; houseQuality; initialListedPrice; timeFirstOffered; transactionPrice; buyerId;"
                             "buyerAge; buyerHasBTLGene; buyerMonthlyGrossTotalIncome; buyerMonthlyGrossEmploymentIncome; "
                             "buyerMonthlyNetEmploymentIncome; desiredPurchasePrice; buyerPostPurchaseBankBalance; "
                             "buyerCapGainCoeff; mortgageDownpayment; mortgagePrincipal; mortgageMonthlyPayment; "
                             "annualInterestRate; ICR; maturity; "
                             "firstTimeBuyerMortgage; buyToLetMortgage; sellerId; sellerAge; sellerHasBTLGene; "
                             "sellerMonthlyGrossTotalIncome; sellerMonthlyGrossEmploymentIncome; "
                             "sellerPostPurchaseBankBalance; sellerCapGainCoeff";
        rentalTransactions_ = openOutputFile(outputFolder_ + "RentalTransactions-run" + run + ".csv");
        rentalTransactions_ << "modelTime; "
                               "houseId; houseQuality; initialListedPrice; timeFirstOffered; transactionPrice; buyerId; "
                               "buyerAge; buyerMonthlyGrossTotalIncome; buyerMonthlyGrossEmploymentIncome; "
                               "buyerPostPurchaseBankBalance; sellerId; sellerAge; sellerHasBTLGene; "
                               "sellerMonthlyGrossTotalIncome; sellerMonthlyGrossEmploymentIncome; "
                               "sellerPostPurchaseBankBalance";
    }
    if (config_->recordNBidUpFrequency) {
        nBidUpFrequency_ = openOutputFile(outputFolder_ + "NBidUpFrequency-run" + run + ".csv");
        nBidUpFrequency_ << "Model time; "
                            "F(nBidUps=0); F(nBidUps=1); F(nBidUps=2); F(nBidUps=3); F(nBidUps=4); F(nBidUps=5); "
                            "F(nBidUps=6); F(nBidUps=7); F(nBidUps=8); F(nBidUps=9); F(nBidUps=10); F(nBidUps=11); "
                            "F(nBidUps=12); F(nBidUps=13); F(nBidUps=14); F(nBidUps=15); F(nBidUps=16); F(nBidUps=17); "
                            "F(nBidUps=18); F(nBidUps=19); F(nBidUps=20)";
    }
}

bool TransactionRecorder::recordingTransactions() const {
    return config_->recordTransactions && *time_ >= config_->TIME_TO_START_RECORDING_TRANSACTIONS;
}

void TransactionRecorder::recordSaleTransaction(const HouseBidderRecord& purchase, const HouseOfferRecord& sale,
                                                const housing::MortgageAgreement* mortgage) {
    if (!recordingTransactions()) return;
    if (mortgage == nullptr) throw std::logic_error("TransactionRecorder: a sale without the buyer's mortgage");
    const double ICR = mortgage->principal > 0.0 && mortgage->isBuyToLet
                           ? rentalMarketStats_->getExpAvFlowYield() * sale.getPrice()
                                 / (mortgage->principal * mortgage->getAnnualInterestRate())
                           : std::numeric_limits<double>::quiet_NaN();
    const Household& buyer = *purchase.getBidder();
    FieldWriter line;
    line.integer(*time_)
        .integer(sale.getHouse().id)
        .integer(sale.getHouse().getQuality())
        .fixed(sale.getInitialListedPrice(), 2)
        .integer(sale.gettInitialListing())
        .fixed(sale.getPrice(), 2)
        .integer(buyer.getId())
        .fixed(buyer.getAge(), 2)
        .boolean(buyer.behaviour().isPropertyInvestor())
        .fixed(buyer.getMonthlyGrossTotalIncome(), 2)
        .fixed(buyer.getMonthlyGrossEmploymentIncome(), 2)
        .fixed(buyer.getMonthlyNetEmploymentIncome(), 2)
        .fixed(buyer.getDesiredPurchasePrice(), 2)
        .fixed(buyer.getBankBalance(), 2)
        .fixed(buyer.behaviour().getBTLCapGainCoefficient(), 2)
        .fixed(mortgage->downPayment, 2)
        .fixed(mortgage->principal, 2)
        .fixed(mortgage->monthlyPayment, 2)
        .fixed(mortgage->getAnnualInterestRate(), 4)
        .fixed(ICR, 2)
        .integer(mortgage->getMaturity())
        .boolean(mortgage->isFirstTimeBuyer)
        .boolean(mortgage->isBuyToLet);
    if (const auto* seller = dynamic_cast<const Household*>(sale.getHouse().owner); seller != nullptr) {
        line.integer(seller->getId())
            .fixed(seller->getAge(), 2)
            .boolean(seller->behaviour().isPropertyInvestor())
            .fixed(seller->getMonthlyGrossTotalIncome(), 2)
            .fixed(seller->getMonthlyGrossEmploymentIncome(), 2)
            .fixed(seller->getBankBalance(), 2)
            .fixed(seller->behaviour().getBTLCapGainCoefficient(), 2);
    } else {
        line.text("-1; -1; false; -1; -1; -1; -1");  // the construction sector
    }
    saleTransactions_ << '\n' << line.str();
}

void TransactionRecorder::recordRentalTransaction(const HouseBidderRecord& purchase, const HouseOfferRecord& sale) {
    if (!recordingTransactions()) return;
    const auto* seller = dynamic_cast<const Household*>(sale.getHouse().owner);
    if (seller == nullptr) throw std::logic_error("TransactionRecorder: a letting by the construction sector");
    const Household& tenant = *purchase.getBidder();
    FieldWriter line;
    line.integer(*time_)
        .integer(sale.getHouse().id)
        .integer(sale.getHouse().getQuality())
        .fixed(sale.getInitialListedPrice(), 2)
        .integer(sale.gettInitialListing())
        .fixed(sale.getPrice(), 2)
        .integer(tenant.getId())
        .fixed(tenant.getAge(), 2)
        .fixed(tenant.getMonthlyGrossTotalIncome(), 2)
        .fixed(tenant.getMonthlyGrossEmploymentIncome(), 2)
        .fixed(tenant.getBankBalance(), 2)
        .integer(seller->getId())
        .fixed(seller->getAge(), 2)
        .boolean(seller->behaviour().isPropertyInvestor())
        .fixed(seller->getMonthlyGrossTotalIncome(), 2)
        .fixed(seller->getMonthlyGrossEmploymentIncome(), 2)
        .fixed(seller->getBankBalance(), 2);
    rentalTransactions_ << '\n' << line.str();
}

void TransactionRecorder::recordNBidUpFrequency(
    std::int32_t time, const std::array<std::int32_t, housing::HousingMarket::kBidUpBins>& nBidUpFrequency) {
    FieldWriter line;
    line.integer(time);
    for (const std::int32_t n : nBidUpFrequency) line.integer(n);
    nBidUpFrequency_ << '\n' << line.str();
}

void TransactionRecorder::finishRun() {
    if (config_->recordTransactions) {
        saleTransactions_.close();
        rentalTransactions_.close();
    }
    if (config_->recordNBidUpFrequency) nBidUpFrequency_.close();
}

}  // namespace housing::collectors
