#include "collectors/credit_supply.hpp"

#include <algorithm>

#include "housing/bank.hpp"
#include "housing/payment_agreement.hpp"

namespace housing::collectors {

CreditSupply::CreditSupply(std::int32_t targetPopulation, std::int32_t rollingWindow)
    : rollingWindow_(rollingWindow),
      oo_ltv_(static_cast<std::size_t>(rollingWindow)),
      oo_lti_(static_cast<std::size_t>(rollingWindow)),
      btl_ltv_sums_(static_cast<std::size_t>(rollingWindow), 0.0),
      nNewMortgagesArray_(static_cast<std::size_t>(rollingWindow), 0),
      nNewFTBMortgagesArray_(static_cast<std::size_t>(rollingWindow), 0),
      nNewBTLMortgagesArray_(static_cast<std::size_t>(rollingWindow), 0) {
    // Room for about 5% of households getting a new mortgage each month, as in Java
    const auto capacity = static_cast<std::size_t>(targetPopulation * 0.05);
    for (std::size_t i = 0; i < oo_ltv_.size(); ++i) {
        oo_ltv_[i].reserve(capacity);
        oo_lti_[i].reserve(capacity);
    }
    init();
}

void CreditSupply::init() {
    for (std::size_t i = 0; i < static_cast<std::size_t>(rollingWindow_); ++i) {
        oo_ltv_[i].clear();
        oo_lti_[i].clear();
        btl_ltv_sums_[i] = 0.0;
        nNewMortgagesArray_[i] = 0;
        nNewFTBMortgagesArray_[i] = 0;
        nNewBTLMortgagesArray_[i] = 0;
    }
    totalBTLCredit_ = 0.0;
    totalOOCredit_ = 0.0;
    totalCreditStock_.fill(0.0);
}

void CreditSupply::preClearingResetCounters(std::int32_t currentTime) {
    currentTime_ = currentTime;
    currentIndex_ = currentTime_ % rollingWindow_;
    nNewMortgagesArray_[slot()] = 0;
    nNewFTBMortgagesArray_[slot()] = 0;
    nNewBTLMortgagesArray_[slot()] = 0;
    nNewFTBMortgagesToBTL_ = 0;
    newCreditToHM_ = 0.0;
    newCreditToFTB_ = 0.0;
    newCreditToBTL_ = 0.0;
    oo_ltv_[slot()].clear();
    oo_lti_[slot()].clear();
    btl_ltv_sums_[slot()] = 0.0;
}

void CreditSupply::postClearingRecord(const housing::Bank& bank) {
    interestRate_ = bank.getMortgageInterestRate();
    nStockMortgages_ = static_cast<std::int32_t>(bank.mortgages().size());
    // Stock of credit, owner-occupier (first-time buyers and home movers) and buy-to-let
    totalOOCredit_ = 0.0;
    totalBTLCredit_ = 0.0;
    for (const housing::MortgageAgreement* m : bank.mortgages()) {
        if (m->isBuyToLet) {
            totalBTLCredit_ += m->principal;
        } else {
            totalOOCredit_ += m->principal;
        }
    }
    // Growth over the last twelve months: (stock now - stock a year ago) / stock a year ago
    const auto month = static_cast<std::size_t>(currentTime_ % 12);
    if (totalCreditStock_[month] > 0.0) {
        netCreditGrowth_ = (totalOOCredit_ + totalBTLCredit_ - totalCreditStock_[month]) / totalCreditStock_[month];
    } else {
        netCreditGrowth_ = 0.0;
    }
    totalCreditStock_[month] = totalOOCredit_ + totalBTLCredit_;
}

void CreditSupply::recordLoan(const housing::Borrower& borrower, const housing::MortgageAgreement& approval) {
    nNewMortgagesArray_[slot()] += 1;
    if (approval.isFirstTimeBuyer) {
        nNewFTBMortgagesArray_[slot()] += 1;
        newCreditToFTB_ += approval.principal;
        oo_ltv_[slot()].push_back(approval.principal / (approval.principal + approval.downPayment));
        oo_lti_[slot()].push_back(approval.principal / borrower.annualGrossEmploymentIncome);
        if (borrower.isPropertyInvestor) nNewFTBMortgagesToBTL_ += 1;
    } else if (approval.isBuyToLet) {
        newCreditToBTL_ += approval.principal;
        btl_ltv_sums_[slot()] += approval.principal / (approval.principal + approval.downPayment);
        nNewBTLMortgagesArray_[slot()] += 1;
    } else {
        newCreditToHM_ += approval.principal;
        oo_ltv_[slot()].push_back(approval.principal / (approval.principal + approval.downPayment));
        oo_lti_[slot()].push_back(approval.principal / borrower.annualGrossEmploymentIncome);
    }
}

std::int32_t CreditSupply::getnNewFTBMortgages() const {
    return nNewFTBMortgagesArray_[slot()];
}

std::int32_t CreditSupply::getnNewHMMortgages() const {
    return nNewMortgagesArray_[slot()] - nNewFTBMortgagesArray_[slot()] - nNewBTLMortgagesArray_[slot()];
}

std::int32_t CreditSupply::getnNewBTLMortgages() const {
    return nNewBTLMortgagesArray_[slot()];
}

}  // namespace housing::collectors
