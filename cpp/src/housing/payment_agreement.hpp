#pragma once

/// @file
/// housing.PaymentAgreement, MortgageAgreement and RentalAgreement: payment contracts that track
/// the monthly payment and the number of payments left. They only keep count; moving money
/// between agents is the caller's job, as in Java.

#include <cstdint>

namespace housing {

class Household;
class MortgageAgreement;

class PaymentAgreement {
public:
    virtual ~PaymentAgreement() = default;

    /// Record one monthly payment: the amount due, or 0 once no payments are left.
    virtual double makeMonthlyPayment();

    /// The next monthly payment without making it: 0 once no payments are left.
    [[nodiscard]] double nextPayment() const noexcept { return nPayments == 0 ? 0.0 : monthlyPayment; }

    std::int32_t nPayments = 0;     ///< payments left
    double monthlyPayment = 0.0;  ///< amount of each payment
};

/// The party a mortgage is owed to. Java calls Model.bank.endMortgageContract when a mortgage is
/// paid off; here the mortgage holds the lender it was taken from.
class MortgageLender {
public:
    virtual ~MortgageLender() = default;
    /// Called once the mortgage's principal is fully paid off.
    virtual void endMortgageContract(MortgageAgreement& mortgage) = 0;
};

class MortgageAgreement : public PaymentAgreement {
public:
    /// Java: MortgageAgreement(borrower, isBuyToLet), with isFirstTimeBuyer = !isBuyToLet &&
    /// borrower.isFirstTimeBuyer(). The borrower's status is passed in directly.
    MortgageAgreement(MortgageLender& lender, bool iisBuyToLet, bool borrowerIsFirstTimeBuyer) noexcept
        : isBuyToLet(iisBuyToLet), isFirstTimeBuyer(!iisBuyToLet && borrowerIsFirstTimeBuyer), lender_(&lender) {}

    /// Record one monthly payment: interest is added to the principal and the payment taken off.
    /// The last payment also pays off whatever principal is left (close to zero for a repayment
    /// mortgage, all of it for an interest-only one).
    double makeMonthlyPayment() override;

    /// Pay off `amount` of the principal (all of it if amount >= principal, which ends the
    /// contract with the lender), scaling the monthly payment down in proportion. Returns the
    /// amount actually paid off.
    double payoff(double amount);
    /// Pay off the whole principal.
    double payoff() { return payoff(principal); }

    /// Annual interest rate: the monthly rate times 12.
    [[nodiscard]] double getAnnualInterestRate() const noexcept { return monthlyInterestRate * 12.0; }
    /// Payments left.
    [[nodiscard]] std::int32_t getMaturity() const noexcept { return nPayments; }
    /// The bank that lent it.
    [[nodiscard]] MortgageLender& lender() const noexcept { return *lender_; }

    double downPayment = 0.0;    ///< paid in cash at purchase
    double purchasePrice = 0.0;  ///< price paid (for an inherited house, the deceased's price)
    const bool isBuyToLet;       ///< a loan for an investment property
    const bool isFirstTimeBuyer; ///< a home loan to a first-time buyer
    double principal = 0.0;  ///< Remaining principal to be paid off
    double monthlyInterestRate = 0.0;  ///< fixed at signing

private:
    MortgageLender* lender_;
};

/// A tenancy, shared by the tenant (in its house payments) and the landlord (in its rental
/// contracts).
class RentalAgreement : public PaymentAgreement {
public:
    /// Tell the landlord, if any, to recompute its rental income (after the final payment).
    void invalidateLandlordRentalIncome() const;

    Household* landlord = nullptr;  ///< null once the landlord has dropped the tenancy
};

}  // namespace housing
