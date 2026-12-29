#pragma once

/// @file
/// housing.Bank: the mortgage lender. Approves loans under its own and the central bank's limits
/// (LTV, LTI, affordability, interest cover), keeps its mortgages, and sets its rate from credit demand.

#include <cstdint>
#include <deque>
#include <list>
#include <memory>
#include <unordered_map>

#include "config/config.hpp"
#include "housing/agents/central_bank.hpp"
#include "housing/contracts/payment_agreement.hpp"
#include "housing/markets/market_interfaces.hpp"

namespace housing {

/// What the bank looks at when a household applies (Java passes the Household itself).
struct Borrower {
    bool isFirstTimeBuyer = false;              ///< has never owned a home
    double age = 0.0;                           ///< limits the mortgage term
    double monthlyGrossEmploymentIncome = 0.0;  ///< for the affordability limit
    double annualGrossEmploymentIncome = 0.0;   ///< for the loan-to-income limit
    /// The LTI limit the bank offered this household in its approval in principle letter.
    double persistentLTILimit = 0.0;
    double bankBalance = 0.0;  ///< the most it can put down
    /// Not used by the bank; passed on to the credit statistics.
    bool isPropertyInvestor = false;
};

/// The mortgage lender.
class Bank : public MortgageLender {
public:
    /// A bank under `centralBank`'s limits; reads expected rental yields for the interest cover
    /// test and reports every new mortgage to `creditSupply`.
    Bank(const config::Config& config, const CentralBank& centralBank, const RentalMarketStatsView& rentalMarketStats,
         CreditSupplySink& creditSupply);

    /// Restart: no mortgages, initial rate and limits (the central bank must be initialised first).
    void init();

    /// Monthly update: a new interest rate from this month's credit demand, then reset counters.
    void step(std::int32_t totalPopulation);

    /// Annual mortgage interest rate: the central bank's base rate plus the spread.
    [[nodiscard]] double getMortgageInterestRate() const noexcept;
    /// Annual mortgage rate above the base rate.
    [[nodiscard]] double getInterestSpread() const noexcept { return interestSpread_; }

    /// Sign a mortgage on these terms; kept by the bank and recorded if its principal is positive.
    std::shared_ptr<MortgageAgreement> requestLoan(const Borrower& borrower, double housePrice,
                                                   double desiredDownPayment, bool isHome);

    /// The mortgage the household would get at this price (isHome: not buy-to-let), unsigned.
    [[nodiscard]] MortgageAgreement requestApproval(const Borrower& borrower, double housePrice,
                                                    double desiredDownPayment, bool isHome);

    /// The highest price the bank would lend for, with the whole balance (less 1p) put down.
    [[nodiscard]] double getMaxMortgagePrice(const Borrower& borrower, bool isHome) const;

    /// LTI limit for the next approval: the hard limit, or the soft limit once its quota is used.
    [[nodiscard]] double getLoanToIncomeLimit(bool isFirstTimeBuyer) const;

    /// Count an accepted approval in principle towards the soft LTI quota.
    void acceptApprovalInPrincipleLetter(double maxDownPayment, double price, double annualGrossEmploymentIncome,
                                         bool isFTB);

    /// MortgageLender: the mortgage is paid off, so the bank forgets it.
    void endMortgageContract(MortgageAgreement& mortgage) override;

    /// The unpaid mortgages, oldest first (Java's LinkedHashSet order).
    [[nodiscard]] const std::list<MortgageAgreement*>& mortgages() const noexcept { return mortgages_; }

private:
    /// Empty rolling counts of mortgages over the soft LTI limit, and the central bank's fractions.
    void initLTICounters();
    /// Next month's allowance of approvals over the soft LTI limit, then roll the counts.
    void resetMonthlyCounters();
    /// The central bank's soft LTI fraction left this month (at least 0).
    [[nodiscard]] static double getNextMaxFracProspecOverSoftMaxLTI(std::int32_t nMortOverSoftMaxLTI_Acc,
                                                                    std::int32_t nMortOverSoftMaxLTI_New,
                                                                    std::int32_t nMortgages_Acc,
                                                                    std::int32_t nMortgages_New,
                                                                    double centralBankLimit);
    /// Rate + BANK_D_INTEREST_D_DEMAND x (change in monthly credit) / population, at least the base rate.
    [[nodiscard]] double recalculateInterestRate(std::int32_t totalPopulation);
    /// Store a rate as its spread over the base rate.
    void setMortgageInterestRate(double rate) noexcept;
    /// Monthly payment per unit of principal: the annuity factor, or the monthly rate for
    /// interest-only buy-to-let.
    [[nodiscard]] double getMonthlyPaymentFactor(bool isHome, double age) const;
    /// Number of monthly payments: the full term, shortened for homes near BANK_AGE_LIMIT, 0 past it.
    [[nodiscard]] std::int32_t getNPayments(bool isHome, double age) const;
    /// Annual buy-to-let payment per unit of principal (for the interest cover test).
    [[nodiscard]] double getBTLAnnualPaymentRate(double age) const;
    /// The tighter of the bank's and the central bank's loan-to-value limits for this borrower type.
    [[nodiscard]] double getLoanToValueLimit(bool isFirstTimeBuyer, bool isHome) const;
    /// The tighter of the two affordability limits (payment / gross income).
    [[nodiscard]] double getHardMaxAffordability() const;
    /// The tighter of the two interest cover limits (rent / payment).
    [[nodiscard]] double getHardMinICR() const;

    /// A rolling sum over the last (months to check - 1) months.
    struct RollingCount {
        std::int32_t prospective = 0;  ///< approvals in principle accepted this month
        std::int32_t current = 0;      ///< mortgages signed this month
        std::int32_t accumulated = 0;  ///< sum over the previous months in `history`
        std::deque<std::int32_t> history;
        /// Zero counts, with a history of months - 1 zero months.
        void reset(std::int32_t months);
        /// End of month: this month's count replaces the oldest month in the sum.
        void roll();
    };

    const config::Config* config_;
    const CentralBank* centralBank_;
    const RentalMarketStatsView* rentalMarketStats_;
    CreditSupplySink* creditSupply_;

    std::list<MortgageAgreement*> mortgages_;
    std::unordered_map<const MortgageAgreement*, std::list<MortgageAgreement*>::iterator> mortgageIndex_;
    double interestSpread_ = 0.0;  ///< mortgage rate above the base rate (annual)

    RollingCount ftbOverSoftMaxLTI_;
    RollingCount ftbMortgages_;
    RollingCount hmOverSoftMaxLTI_;
    RollingCount hmMortgages_;
    double maxFracFTBProspecOverSoftMaxLTI_ = 0.0;
    double maxFracHMProspecOverSoftMaxLTI_ = 0.0;

    double monthlyCreditSupply_ = 0.0;
    double monthlyCreditSupplyOld_ = 0.0;

    double firstTimeBuyerHardMaxLTV_ = 0.0;
    double homeMoverHardMaxLTV_ = 0.0;
    double buyToLetHardMaxLTV_ = 0.0;
    double firstTimeBuyerHardMaxLTI_ = 0.0;
    double homeMoverHardMaxLTI_ = 0.0;
    double hardMaxAffordability_ = 0.0;
    double hardMinICR_ = 0.0;
};

}  // namespace housing
