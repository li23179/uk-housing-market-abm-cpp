#include "housing/bank.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>


namespace housing {

//----- RollingCount -----//

void Bank::RollingCount::reset(std::int32_t months) {
    if (months < 2) throw std::invalid_argument("CENTRAL_BANK_LTI_MONTHS_TO_CHECK must be at least 2");
    prospective = 0;
    current = 0;
    accumulated = 0;
    history.assign(static_cast<std::size_t>(months - 1), 0);
}

void Bank::RollingCount::roll() {
    prospective = 0;
    accumulated -= history.front();  // drop the oldest month...
    history.pop_front();
    accumulated += current;  // ...and add this one
    history.push_back(current);
    current = 0;
}

//----- Bank -----//

Bank::Bank(const config::Config& config, const CentralBank& centralBank, const RentalMarketStatsView& rentalMarketStats,
           CreditSupplySink& creditSupply)
    : config_(&config), centralBank_(&centralBank), rentalMarketStats_(&rentalMarketStats), creditSupply_(&creditSupply) {
    init();
}

void Bank::init() {
    const config::Config& c = *config_;
    mortgages_.clear();
    mortgageIndex_.clear();
    initLTICounters();
    setMortgageInterestRate(c.BANK_INITIAL_RATE);
    resetMonthlyCounters();
    monthlyCreditSupplyOld_ = c.BANK_INITIAL_CREDIT_SUPPLY * c.TARGET_POPULATION;
    firstTimeBuyerHardMaxLTV_ = c.BANK_LTV_HARD_MAX_FTB;
    homeMoverHardMaxLTV_ = c.BANK_LTV_HARD_MAX_HM;
    buyToLetHardMaxLTV_ = c.BANK_LTV_HARD_MAX_BTL;
    firstTimeBuyerHardMaxLTI_ = c.BANK_LTI_HARD_MAX_FTB;
    homeMoverHardMaxLTI_ = c.BANK_LTI_HARD_MAX_HM;
    hardMaxAffordability_ = c.BANK_AFFORDABILITY_HARD_MAX;
    hardMinICR_ = c.BANK_ICR_HARD_MIN;
}

void Bank::initLTICounters() {
    const std::int32_t months = centralBank_->getMonthsToCheckLTI();
    ftbOverSoftMaxLTI_.reset(months);
    ftbMortgages_.reset(months);
    hmOverSoftMaxLTI_.reset(months);
    hmMortgages_.reset(months);
    maxFracFTBProspecOverSoftMaxLTI_ = centralBank_->getFirstTimeBuyerMaxFracOverSoftMaxLTI();
    maxFracHMProspecOverSoftMaxLTI_ = centralBank_->getHomeMoverMaxFracOverSoftMaxLTI();
}

void Bank::step(std::int32_t totalPopulation) {
    setMortgageInterestRate(recalculateInterestRate(totalPopulation));
    resetMonthlyCounters();
}

void Bank::resetMonthlyCounters() {
    // Next month's allowance of approvals in principle over the soft LTI limit. If the central bank
    // allows the same fraction for first-time buyers and home movers, they share one quota.
    if (centralBank_->getFirstTimeBuyerMaxFracOverSoftMaxLTI() == centralBank_->getHomeMoverMaxFracOverSoftMaxLTI()) {
        maxFracFTBProspecOverSoftMaxLTI_ = getNextMaxFracProspecOverSoftMaxLTI(
            ftbOverSoftMaxLTI_.accumulated + hmOverSoftMaxLTI_.accumulated,
            ftbOverSoftMaxLTI_.current + hmOverSoftMaxLTI_.current, ftbMortgages_.accumulated + hmMortgages_.accumulated,
            ftbMortgages_.current + hmMortgages_.current, centralBank_->getHomeMoverMaxFracOverSoftMaxLTI());
    } else {
        maxFracFTBProspecOverSoftMaxLTI_ = getNextMaxFracProspecOverSoftMaxLTI(
            ftbOverSoftMaxLTI_.accumulated, ftbOverSoftMaxLTI_.current, ftbMortgages_.accumulated, ftbMortgages_.current,
            centralBank_->getFirstTimeBuyerMaxFracOverSoftMaxLTI());
        maxFracHMProspecOverSoftMaxLTI_ = getNextMaxFracProspecOverSoftMaxLTI(
            hmOverSoftMaxLTI_.accumulated, hmOverSoftMaxLTI_.current, hmMortgages_.accumulated, hmMortgages_.current,
            centralBank_->getHomeMoverMaxFracOverSoftMaxLTI());
    }
    monthlyCreditSupply_ = 0.0;
    ftbOverSoftMaxLTI_.roll();
    ftbMortgages_.roll();
    hmOverSoftMaxLTI_.roll();
    hmMortgages_.roll();
}

double Bank::getNextMaxFracProspecOverSoftMaxLTI(std::int32_t nMortOverSoftMaxLTI_Acc,
                                                 std::int32_t nMortOverSoftMaxLTI_New, std::int32_t nMortgages_Acc,
                                                 std::int32_t nMortgages_New, double centralBankLimit) {
    // The fraction of actual mortgages over the soft limit so far...
    double actualFraction = 0.0;
    if (nMortgages_Acc + nMortgages_New > 0) {
        actualFraction = static_cast<double>(nMortOverSoftMaxLTI_Acc + nMortOverSoftMaxLTI_New) /
                         (nMortgages_Acc + nMortgages_New);
    }
    // ...and next month's allowance: what is left before the central bank's limit
    if (actualFraction > centralBankLimit) return 0.0;
    return centralBankLimit - actualFraction;
}

double Bank::recalculateInterestRate(std::int32_t totalPopulation) {
    // Linear response to the change in credit demand (which equals supply in this model)
    double rate = getMortgageInterestRate() +
                  config_->BANK_D_INTEREST_D_DEMAND * (monthlyCreditSupply_ - monthlyCreditSupplyOld_) / totalPopulation;
    monthlyCreditSupplyOld_ = monthlyCreditSupply_;
    if (rate < centralBank_->getBaseRate()) rate = centralBank_->getBaseRate();
    return rate;
}

double Bank::getMortgageInterestRate() const noexcept { return centralBank_->getBaseRate() + interestSpread_; }

void Bank::setMortgageInterestRate(double rate) noexcept { interestSpread_ = rate - centralBank_->getBaseRate(); }

double Bank::getMonthlyPaymentFactor(bool isHome, double age) const {
    const double r = getMortgageInterestRate() / config_->constants.MONTHS_IN_YEAR;
    // Homes, and buy-to-let in amortising mode: pay the principal off in the agreed number of
    // payments (shortened by the age limit for homes)
    if (isHome || config_->enableBTLAmortizingMortgageMode) {
        const std::int32_t nPayments = getNPayments(isHome, age);
        if (nPayments <= 0) throw std::logic_error("Trying to find monthly payment factor for a zero payments mortgage");
        return r / (1.0 - std::pow(1.0 + r, -nPayments));
    }
    // Buy-to-let otherwise: interest only
    return r;
}

std::int32_t Bank::getNPayments(bool isHome, double age) const {
    const config::Config& c = *config_;
    const std::int32_t fullTerm = c.MORTGAGE_DURATION_YEARS * c.constants.MONTHS_IN_YEAR;
    // A home loan must be repaid by the age limit, so its term shortens as the limit nears
    if (isHome) {
        if (age <= c.BANK_AGE_LIMIT - c.MORTGAGE_DURATION_YEARS) return fullTerm;
        if (age <= c.BANK_AGE_LIMIT) {
            return static_cast<std::int32_t>((c.BANK_AGE_LIMIT - age) * c.constants.MONTHS_IN_YEAR);
        }
        return 0;
    }
    // A buy-to-let loan always has the full term, but only before the age limit
    return age <= c.BANK_AGE_LIMIT ? fullTerm : 0;
}

std::shared_ptr<MortgageAgreement> Bank::requestLoan(const Borrower& borrower, double housePrice,
                                                     double desiredDownPayment, bool isHome) {
    auto approval = std::make_shared<MortgageAgreement>(requestApproval(borrower, housePrice, desiredDownPayment, isHome));
    // Only an actual mortgage (positive principal) is kept and counted
    if (approval->principal > 0.0) {
        mortgages_.push_back(approval.get());
        mortgageIndex_.emplace(approval.get(), std::prev(mortgages_.end()));
        monthlyCreditSupply_ += approval->principal;
        creditSupply_->recordLoan(borrower, *approval);
        // Count home loans over the central bank's soft LTI limit
        if (isHome) {
            const double income = borrower.annualGrossEmploymentIncome;
            if (borrower.isFirstTimeBuyer) {
                ++ftbMortgages_.current;
                if (approval->principal > income * centralBank_->getFirstTimeBuyerSoftMaxLTI()) {
                    ++ftbOverSoftMaxLTI_.current;
                }
            } else {
                ++hmMortgages_.current;
                if (approval->principal > income * centralBank_->getHomeMoverSoftMaxLTI()) ++hmOverSoftMaxLTI_.current;
            }
        }
    }
    return approval;
}

double Bank::getBTLAnnualPaymentRate(double age) const {
    if (config_->enableBTLAmortizingMortgageMode) {
        return getMonthlyPaymentFactor(false, age) * config_->constants.MONTHS_IN_YEAR;
    }
    return getMortgageInterestRate();
}

MortgageAgreement Bank::requestApproval(const Borrower& borrower, double housePrice, double desiredDownPayment,
                                        bool isHome) {
    MortgageAgreement approval(*this, !isHome, borrower.isFirstTimeBuyer);
    const std::int32_t nPayments = getNPayments(isHome, borrower.age);

    // Loan to value, for every mortgage: the largest principal for this price
    approval.principal = housePrice * getLoanToValueLimit(borrower.isFirstTimeBuyer, isHome);
    if (nPayments > 0) {
        if (isHome) {
            // Affordability: the largest monthly payment as a share of gross employment income
            const double paymentFactor = getMonthlyPaymentFactor(true, borrower.age);
            double affordablePrincipal = getHardMaxAffordability() * borrower.monthlyGrossEmploymentIncome / paymentFactor;
            if (paymentFactor == 1.0) affordablePrincipal = 0.0;
            approval.principal = std::min(approval.principal, affordablePrincipal);
            // Loan to income, at the limit offered in the approval in principle letter
            approval.principal =
                std::min(approval.principal, borrower.annualGrossEmploymentIncome * borrower.persistentLTILimit);
        } else {
            // Interest cover: expected rental income over the annual financing payment
            const double icrPrincipal = rentalMarketStats_->getExpAvFlowYield() * housePrice /
                                        (getHardMinICR() * getBTLAnnualPaymentRate(borrower.age));
            approval.principal = std::min(approval.principal, icrPrincipal);
        }
    } else {
        // No payments possible (age limit): no loan, the purchase is paid outright
        approval.principal = 0.0;
    }

    // Down payment: at least the price not covered by the loan, more if the household wants to
    // put down more and can (home movers sell before they buy, so only cash counts)
    approval.downPayment = housePrice - approval.principal;
    const double liquidWealth = borrower.bankBalance;
    desiredDownPayment = std::min({std::max(desiredDownPayment, 0.0), housePrice, liquidWealth});
    if (desiredDownPayment > approval.downPayment) {
        approval.downPayment = desiredDownPayment;
        approval.principal = housePrice - desiredDownPayment;
    }

    approval.monthlyPayment = nPayments > 0 ? approval.principal * getMonthlyPaymentFactor(isHome, borrower.age) : 0.0;
    approval.nPayments = nPayments;
    approval.monthlyInterestRate = getMortgageInterestRate() / config_->constants.MONTHS_IN_YEAR;
    approval.purchasePrice = approval.principal + approval.downPayment;
    if (approval.downPayment > liquidWealth) {
        throw std::logic_error("Bank::requestApproval: down-payment larger than household's bank balance: downpayment = " +
                               std::to_string(approval.downPayment) + ", bank balance = " + std::to_string(liquidWealth));
    }
    return approval;
}

double Bank::getMaxMortgagePrice(const Borrower& borrower, bool isHome) const {
    // Put down all the cash (less 1p against rounding errors)
    const double maxDownPayment = borrower.bankBalance - 0.01;
    // No payments possible (age limit): only cash purchases
    if (getNPayments(isHome, borrower.age) == 0) return maxDownPayment;

    // Loan to value: the largest price this down payment covers
    double maxPrice = maxDownPayment / (1.0 - getLoanToValueLimit(borrower.isFirstTimeBuyer, isHome));
    if (isHome) {
        // Affordability
        const double paymentFactor = getMonthlyPaymentFactor(true, borrower.age);
        double affordableMaxPrice =
            maxDownPayment + getHardMaxAffordability() * borrower.monthlyGrossEmploymentIncome / paymentFactor;
        if (paymentFactor == 1.0) affordableMaxPrice = maxDownPayment;
        maxPrice = std::min(maxPrice, affordableMaxPrice);
        // Loan to income, at the limit offered in the approval in principle letter
        maxPrice = std::min(maxPrice, maxDownPayment + borrower.annualGrossEmploymentIncome * borrower.persistentLTILimit);
    } else {
        // Interest cover
        double icrMaxPrice = maxDownPayment / (1.0 - rentalMarketStats_->getExpAvFlowYield() /
                                                         (getHardMinICR() * getBTLAnnualPaymentRate(borrower.age)));
        // A rental yield above the interest rate times the ICR never constrains
        if (icrMaxPrice < 0.0) icrMaxPrice = std::numeric_limits<double>::infinity();
        maxPrice = std::min(maxPrice, icrMaxPrice);
    }
    return maxPrice;
}

void Bank::endMortgageContract(MortgageAgreement& mortgage) {
    const auto it = mortgageIndex_.find(&mortgage);
    if (it == mortgageIndex_.end()) return;  // never kept (zero principal) or already ended
    mortgages_.erase(it->second);
    mortgageIndex_.erase(it);
}

double Bank::getLoanToValueLimit(bool isFirstTimeBuyer, bool isHome) const {
    if (isHome) {
        if (isFirstTimeBuyer) return std::min(firstTimeBuyerHardMaxLTV_, centralBank_->getFirstTimeBuyerHardMaxLTV());
        return std::min(homeMoverHardMaxLTV_, centralBank_->getHomeMoverHardMaxLTV());
    }
    return std::min(buyToLetHardMaxLTV_, centralBank_->getBuyToLetHardMaxLTV());
}

double Bank::getLoanToIncomeLimit(bool isFirstTimeBuyer) const {
    const double ftbSoftLimit = std::min(firstTimeBuyerHardMaxLTI_, centralBank_->getFirstTimeBuyerSoftMaxLTI());
    const double hmSoftLimit = std::min(homeMoverHardMaxLTI_, centralBank_->getHomeMoverSoftMaxLTI());
    // Would one more approval over the soft limit exceed this month's allowance?
    bool quotaUsedUp = false;
    if (centralBank_->getFirstTimeBuyerMaxFracOverSoftMaxLTI() == centralBank_->getHomeMoverMaxFracOverSoftMaxLTI()) {
        // One quota shared by first-time buyers and home movers
        quotaUsedUp = static_cast<double>(ftbOverSoftMaxLTI_.prospective + hmOverSoftMaxLTI_.prospective + 1) /
                          (ftbMortgages_.prospective + hmMortgages_.prospective + 1) >
                      maxFracFTBProspecOverSoftMaxLTI_;
    } else if (isFirstTimeBuyer) {
        quotaUsedUp = static_cast<double>(ftbOverSoftMaxLTI_.prospective + 1) / (ftbMortgages_.prospective + 1) >
                      maxFracFTBProspecOverSoftMaxLTI_;
    } else {
        quotaUsedUp = static_cast<double>(hmOverSoftMaxLTI_.prospective + 1) / (hmMortgages_.prospective + 1) >
                      maxFracHMProspecOverSoftMaxLTI_;
    }
    if (quotaUsedUp) return isFirstTimeBuyer ? ftbSoftLimit : hmSoftLimit;
    return isFirstTimeBuyer ? firstTimeBuyerHardMaxLTI_ : homeMoverHardMaxLTI_;
}

double Bank::getHardMaxAffordability() const {
    return std::min(hardMaxAffordability_, centralBank_->getHardMaxAffordability());
}

double Bank::getHardMinICR() const { return std::max(hardMinICR_, centralBank_->getHardMinICR()); }

void Bank::acceptApprovalInPrincipleLetter(double maxDownPayment, double price, double annualGrossEmploymentIncome,
                                           bool isFTB) {
    if (isFTB) {
        ++ftbMortgages_.prospective;
        if (price > maxDownPayment + annualGrossEmploymentIncome * centralBank_->getFirstTimeBuyerSoftMaxLTI()) {
            ++ftbOverSoftMaxLTI_.prospective;
        }
    } else {
        ++hmMortgages_.prospective;
        if (price > maxDownPayment + annualGrossEmploymentIncome * centralBank_->getHomeMoverSoftMaxLTI()) {
            ++hmOverSoftMaxLTI_.prospective;
        }
    }
}

}  // namespace housing
