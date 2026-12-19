#pragma once

/// @file
/// collectors.CreditSupply: new mortgages each month (numbers, credit, and the LTV and LTI ratios
/// of owner-occupier and buy-to-let loans over a rolling window) and the stock of mortgage credit.
///
/// Java reads Model.bank when asked for the number of mortgages; here postClearingRecord keeps it
/// with the interest rate, read from the same bank at the same time.

#include <array>
#include <cstdint>
#include <vector>

#include "config/config.hpp"
#include "housing/market_interfaces.hpp"

namespace housing {
class Bank;
}

namespace housing::collectors {

class CreditSupply : public housing::CreditSupplySink {
public:
    CreditSupply(std::int32_t targetPopulation, std::int32_t rollingWindow);

    /// Start of a simulation: no loans, no credit
    /// (a new object starts there; call init() only to restart a simulation on the same object).
    void init();

    /// Start of a month: reset this month's slot of the rolling window and its counters.
    void preClearingResetCounters(std::int32_t currentTime);

    /// End of a month: the bank's interest rate, its stock of credit, and the growth of credit over
    /// the last twelve months.
    void postClearingRecord(const housing::Bank& bank);

    /// CreditSupplySink: a new mortgage.
    void recordLoan(const housing::Borrower& borrower, const housing::MortgageAgreement& approval) override;

    /// LTV and LTI of owner-occupier (first-time buyer and home mover) loans, per month of the window.
    [[nodiscard]] const std::vector<std::vector<double>>& getOO_ltv() const noexcept { return oo_ltv_; }
    [[nodiscard]] const std::vector<std::vector<double>>& getOO_lti() const noexcept { return oo_lti_; }
    /// Sum of buy-to-let LTVs, per month of the window.
    [[nodiscard]] const std::vector<double>& getBTL_ltv_sums() const noexcept { return btl_ltv_sums_; }
    [[nodiscard]] double getInterestRate() const noexcept { return interestRate_; }
    [[nodiscard]] std::int32_t getnStockMortgages() const noexcept { return nStockMortgages_; }
    [[nodiscard]] const std::vector<std::int32_t>& getnNewMortgagesArray() const noexcept { return nNewMortgagesArray_; }
    [[nodiscard]] std::int32_t getnNewFTBMortgages() const;
    [[nodiscard]] const std::vector<std::int32_t>& getnNewFTBMortgagesArray() const noexcept { return nNewFTBMortgagesArray_; }
    [[nodiscard]] std::int32_t getnNewFTBMortgagesToBTL() const noexcept { return nNewFTBMortgagesToBTL_; }
    [[nodiscard]] std::int32_t getnNewHMMortgages() const;
    [[nodiscard]] std::int32_t getnNewBTLMortgages() const;
    [[nodiscard]] const std::vector<std::int32_t>& getnNewBTLMortgagesArray() const noexcept { return nNewBTLMortgagesArray_; }
    [[nodiscard]] double getTotalBTLCredit() const noexcept { return totalBTLCredit_; }
    [[nodiscard]] double getTotalOOCredit() const noexcept { return totalOOCredit_; }
    [[nodiscard]] double getNetCreditGrowth() const noexcept { return netCreditGrowth_; }
    [[nodiscard]] double getNewCreditToFTB() const noexcept { return newCreditToFTB_; }
    [[nodiscard]] double getNewCreditToHM() const noexcept { return newCreditToHM_; }
    [[nodiscard]] double getNewCreditToBTL() const noexcept { return newCreditToBTL_; }
    [[nodiscard]] double getNewCreditTotal() const noexcept { return newCreditToFTB_ + newCreditToHM_ + newCreditToBTL_; }

private:
    [[nodiscard]] std::size_t slot() const noexcept { return static_cast<std::size_t>(currentIndex_); }

    std::int32_t rollingWindow_;
    std::int32_t currentTime_ = 0;
    std::int32_t currentIndex_ = 0;
    std::vector<std::vector<double>> oo_ltv_;
    std::vector<std::vector<double>> oo_lti_;
    std::vector<double> btl_ltv_sums_;
    double interestRate_ = 0.0;
    std::int32_t nStockMortgages_ = 0;
    std::array<double, 12> totalCreditStock_{};  ///< a year of month-end credit stocks
    double totalBTLCredit_ = 0.0;
    double totalOOCredit_ = 0.0;
    double netCreditGrowth_ = 0.0;
    std::vector<std::int32_t> nNewMortgagesArray_;
    std::vector<std::int32_t> nNewFTBMortgagesArray_;
    std::vector<std::int32_t> nNewBTLMortgagesArray_;
    std::int32_t nNewFTBMortgagesToBTL_ = 0;
    double newCreditToHM_ = 0.0;
    double newCreditToFTB_ = 0.0;
    double newCreditToBTL_ = 0.0;
};

}  // namespace housing::collectors
