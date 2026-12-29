#include "housing/contracts/payment_agreement.hpp"

namespace housing {

double PaymentAgreement::makeMonthlyPayment() {
    if (nPayments == 0) return 0.0;
    nPayments -= 1;
    return monthlyPayment;
}

double MortgageAgreement::makeMonthlyPayment() {
    // No more payments due: a zero payment
    if (nPayments == 0) return 0.0;
    nPayments -= 1;
    // Reduce the amount due by this month's payment, after interest
    principal = principal * (1.0 + monthlyInterestRate) - monthlyPayment;
    // The last payment also pays off any principal left
    if (nPayments == 0) return monthlyPayment + payoff(principal);
    return monthlyPayment;
}

double MortgageAgreement::payoff(double amount) {
    if (amount >= principal) {
        amount = principal;
        principal = 0.0;
        monthlyPayment = 0.0;
        nPayments = 0;
        lender_->endMortgageContract(*this);
    } else {
        monthlyPayment *= (principal - amount) / principal;
        principal -= amount;
    }
    return amount;
}

}  // namespace housing
