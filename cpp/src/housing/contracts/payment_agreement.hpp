#pragma once

/// @file
/// housing.PaymentAgreement, MortgageAgreement, RentalAgreement: track the monthly payment and
/// payments left; moving the money is the caller's job, as in Java.

#include <cstdint>

namespace housing {

class Household;
class MortgageAgreement;

class PaymentAgreement {
public:
    /// The agreement's kind, so asMortgage/asRental need no dynamic_cast.
    enum class Kind : std::uint8_t { plain, mortgage, rental };

    PaymentAgreement() = default;
    virtual ~PaymentAgreement() = default;

    /// Which agreement this is.
    [[nodiscard]] Kind kind() const noexcept { return kind_; }

    /// Record one monthly payment: the amount due, or 0 once no payments are left.
    virtual double makeMonthlyPayment();

    /// The next monthly payment without making it: 0 once no payments are left.
    [[nodiscard]] double nextPayment() const noexcept { return nPayments == 0 ? 0.0 : monthlyPayment; }

    std::int32_t nPayments = 0;     ///< payments left
    double monthlyPayment = 0.0;  ///< amount of each payment

protected:
    explicit PaymentAgreement(Kind kind) noexcept : kind_(kind) {}

private:
    Kind kind_ = Kind::plain;
};

/// The party a mortgage is owed to, told when it is paid off (Java: Model.bank).
class MortgageLender {
public:
    virtual ~MortgageLender() = default;
    /// Called once the mortgage's principal is fully paid off.
    virtual void endMortgageContract(MortgageAgreement& mortgage) = 0;
};

class MortgageAgreement : public PaymentAgreement {
public:
    /// A first-time buyer mortgage if not buy-to-let and the borrower is a first-time buyer.
    MortgageAgreement(MortgageLender& lender, bool iisBuyToLet, bool borrowerIsFirstTimeBuyer) noexcept
        : PaymentAgreement(Kind::mortgage),
          isBuyToLet(iisBuyToLet),
          isFirstTimeBuyer(!iisBuyToLet && borrowerIsFirstTimeBuyer),
          lender_(&lender) {}

    /// One payment: add interest, take off the payment; the last one also pays off what is left.
    double makeMonthlyPayment() override;

    /// Pay off up to `amount` (all of it ends the contract), scaling the payment down; returns what was paid.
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

/// A tenancy, shared by the tenant and the landlord.
class RentalAgreement : public PaymentAgreement {
public:
    RentalAgreement() noexcept : PaymentAgreement(Kind::rental) {}

    /// Tell the landlord, if any, to recompute its rental income (after the final payment).
    void invalidateLandlordRentalIncome() const;

    Household* landlord = nullptr;  ///< null once the landlord has dropped the tenancy
};

/// The agreement as a mortgage, or null if it is not one (dynamic_cast, by the stored kind).
[[nodiscard]] inline MortgageAgreement* asMortgage(PaymentAgreement* agreement) noexcept {
    return agreement != nullptr && agreement->kind() == PaymentAgreement::Kind::mortgage
               ? static_cast<MortgageAgreement*>(agreement)
               : nullptr;
}
/// As above, read-only.
[[nodiscard]] inline const MortgageAgreement* asMortgage(const PaymentAgreement* agreement) noexcept {
    return asMortgage(const_cast<PaymentAgreement*>(agreement));
}
/// The agreement as a tenancy, or null if it is not one (dynamic_cast, by the stored kind).
[[nodiscard]] inline RentalAgreement* asRental(PaymentAgreement* agreement) noexcept {
    return agreement != nullptr && agreement->kind() == PaymentAgreement::Kind::rental
               ? static_cast<RentalAgreement*>(agreement)
               : nullptr;
}
/// As above, read-only.
[[nodiscard]] inline const RentalAgreement* asRental(const PaymentAgreement* agreement) noexcept {
    return asRental(const_cast<PaymentAgreement*>(agreement));
}

}  // namespace housing
