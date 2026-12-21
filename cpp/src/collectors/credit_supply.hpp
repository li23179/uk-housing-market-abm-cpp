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

/// collectors.CreditSupply: mortgage lending statistics.
class CreditSupply : public housing::CreditSupplySink {
public:
    /// Keeps rollingWindow months of new-mortgage data; targetPopulation sizes the buffers.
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

    // Per-month vectors below are indexed by month modulo the rolling window.

    /// LTV of each new owner-occupier (first-time buyer and home mover) loan, per month.
    [[nodiscard]] const std::vector<std::vector<double>>& getOO_ltv() const noexcept { return oo_ltv_; }
    /// LTI of each new owner-occupier loan, per month.
    [[nodiscard]] const std::vector<std::vector<double>>& getOO_lti() const noexcept { return oo_lti_; }
    /// Sum of buy-to-let LTVs, per month of the window.
    [[nodiscard]] const std::vector<double>& getBTL_ltv_sums() const noexcept { return btl_ltv_sums_; }
    /// The bank's mortgage interest rate at the end of the month.
    [[nodiscard]] double getInterestRate() const noexcept { return interestRate_; }
    /// Number of unpaid mortgages the bank holds.
    [[nodiscard]] std::int32_t getnStockMortgages() const noexcept { return nStockMortgages_; }
    /// New mortgages, per month.
    [[nodiscard]] const std::vector<std::int32_t>& getnNewMortgagesArray() const noexcept { return nNewMortgagesArray_; }
    /// New first-time buyer mortgages this month.
    [[nodiscard]] std::int32_t getnNewFTBMortgages() const;
    /// New first-time buyer mortgages, per month.
    [[nodiscard]] const std::vector<std::int32_t>& getnNewFTBMortgagesArray() const noexcept { return nNewFTBMortgagesArray_; }
    /// New first-time buyer mortgages this month to buy-to-let investors (buying their first home).
    [[nodiscard]] std::int32_t getnNewFTBMortgagesToBTL() const noexcept { return nNewFTBMortgagesToBTL_; }
    /// New home mover mortgages this month: all new mortgages less first-time buyer and buy-to-let.
    [[nodiscard]] std::int32_t getnNewHMMortgages() const;
    /// New buy-to-let mortgages this month.
    [[nodiscard]] std::int32_t getnNewBTLMortgages() const;
    /// New buy-to-let mortgages, per month.
    [[nodiscard]] const std::vector<std::int32_t>& getnNewBTLMortgagesArray() const noexcept { return nNewBTLMortgagesArray_; }
    /// Principal outstanding on buy-to-let mortgages.
    [[nodiscard]] double getTotalBTLCredit() const noexcept { return totalBTLCredit_; }
    /// Principal outstanding on owner-occupier mortgages.
    [[nodiscard]] double getTotalOOCredit() const noexcept { return totalOOCredit_; }
    /// Growth of the credit stock over twelve months, as a fraction (0 in the first year).
    [[nodiscard]] double getNetCreditGrowth() const noexcept { return netCreditGrowth_; }
    /// New principal lent this month to first-time buyers.
    [[nodiscard]] double getNewCreditToFTB() const noexcept { return newCreditToFTB_; }
    /// New principal lent this month to home movers.
    [[nodiscard]] double getNewCreditToHM() const noexcept { return newCreditToHM_; }
    /// New principal lent this month for buy-to-let.
    [[nodiscard]] double getNewCreditToBTL() const noexcept { return newCreditToBTL_; }
    /// New principal lent this month, all borrowers.
    [[nodiscard]] double getNewCreditTotal() const noexcept { return newCreditToFTB_ + newCreditToHM_ + newCreditToBTL_; }

private:
    /// This month's index into the per-month vectors.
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
