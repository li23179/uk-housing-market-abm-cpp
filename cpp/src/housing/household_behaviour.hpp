#pragma once

/// @file
/// housing.HouseholdBehaviour: the behavioural rules of one household (how much to consume, what
/// to bid, whether to buy, sell, rent or invest).
///
/// Every random decision comes in two forms:
///   * a pure form that takes its random draws as arguments (u: uniform on [0, 1), z: standard
///     normal), so the rule itself can be compared with Java exactly, and
///   * a form without them, which draws from the run's generator and calls the pure form. It
///     draws every number the rule might need, even when a branch leaves one unused.
/// Yes/no decisions are "u < probability"; the probability is available on its own.
///
/// Not ported, as Java never calls them: getAltDesiredPurchasePrice and decideLTV (an alternative
/// purchase price rule, commented out in Household.step), and the first-time buyer down-payment
/// distribution (first-time buyers put down all their savings).

#include <cstdint>

namespace housing {

struct Environment;
class House;
class HouseOfferRecord;
class Household;
class MortgageAgreement;

/// A household's behavioural rules and fixed traits.
class HouseholdBehaviour {
public:
    /// A new household's behaviour: its propensity to save (uPropensity), whether it is a buy-to-let
    /// investor (uBTL against the probability for its income percentile) and, if so, its strategy
    /// (uStrategy: rental income, capital gains or mixed).
    HouseholdBehaviour(Environment& env, double incomePercentile, double uPropensity, double uBTL, double uStrategy);
    /// The same with fresh draws.
    HouseholdBehaviour(Environment& env, double incomePercentile);

    //----- General behaviour -----//

    /// Monthly non-essential consumption: half of what is above the target bank balance, so the
    /// balance approaches the target exponentially.
    [[nodiscard]] double getDesiredConsumption(double bankBalance, double annualGrossTotalIncome,
                                               double monthlyDisposableIncome) const;

    //----- Owner-occupier behaviour -----//

    /// Desired purchase price: a power of income times log-normal noise.
    [[nodiscard]] double updateDesiredPurchasePrice(double annualGrossEmploymentIncome, double z) const;
    /// As above, drawing z.
    [[nodiscard]] double updateDesiredPurchasePrice(double annualGrossEmploymentIncome) const;

    /// Desired monthly rent, capped by net income after essential consumption.
    [[nodiscard]] double getDesiredRentPrice(double annualGrossEmploymentIncome, double monthlyNetTotalIncome,
                                             double z) const;
    /// As above, drawing z.
    [[nodiscard]] double getDesiredRentPrice(double annualGrossEmploymentIncome, double monthlyNetTotalIncome) const;

    /// Initial asking price: average price of the quality times a mark-up from the data, never
    /// below the mortgage principal left.
    [[nodiscard]] double getInitialSalePrice(std::int32_t quality, double principal, double u) const;
    /// As above, drawing u.
    [[nodiscard]] double getInitialSalePrice(std::int32_t quality, double principal) const;

    /// Initial asking rent: average rent of the quality times a mark-up from the data.
    [[nodiscard]] double getInitialRentPrice(std::int32_t quality, double u) const;
    /// As above, drawing u.
    [[nodiscard]] double getInitialRentPrice(std::int32_t quality) const;

    /// Owner-occupiers sell for reasons outside the model, on average every 11 years; buy-to-let
    /// investors never sell their home.
    [[nodiscard]] double probabilityToSellHome() const;
    /// u < probabilityToSellHome().
    [[nodiscard]] bool decideToSellHome(double u) const { return u < probabilityToSellHome(); }
    /// As above, drawing u.
    [[nodiscard]] bool decideToSellHome() const;

    /// Down payment for a house at this price: everything if rich enough for a cash sale; all savings
    /// for first-time buyers; otherwise from the HPI-scaled distribution for the household's income
    /// percentile (buy-to-let: a noisy fraction of the price, unless the log-normal is enabled).
    /// Never more than the bank balance.
    [[nodiscard]] double decideDownPayment(const Household& me, double housePrice, bool isHome, double z) const;
    /// As above, drawing z.
    [[nodiscard]] double decideDownPayment(const Household& me, double housePrice, bool isHome) const;

    //----- Renter behaviour -----//

    /// Probability that a household looking for a home buys rather than rents: 1 for investors;
    /// 0 if it cannot afford the lowest quality or its desired price is above its maximum mortgage;
    /// otherwise a logistic function of the yearly cost of renting less the cost of owning.
    [[nodiscard]] double probabilityToBuyRatherThanRent(const Household& me, double purchasePrice,
                                                        double desiredDownPayment, double desiredPrice) const;
    /// True to buy: u < probabilityToBuyRatherThanRent.
    [[nodiscard]] bool decideRentOrPurchase(const Household& me, double purchasePrice, double desiredDownPayment,
                                            double desiredPrice, double u) const;
    /// As above, drawing u.
    [[nodiscard]] bool decideRentOrPurchase(const Household& me, double purchasePrice, double desiredDownPayment,
                                            double desiredPrice) const;

    //----- Property investor behaviour -----//

    /// Probability of putting an investment property up for sale this month: 1 near maturity if the
    /// balance cannot repay the principal; 0 while owning fewer than 3 houses or while it is let;
    /// otherwise from the property's expected equity yield.
    [[nodiscard]] double probabilityToSellInvestmentProperty(const House& house, const Household& me) const;
    /// u < probabilityToSellInvestmentProperty.
    [[nodiscard]] bool decideToSellInvestmentProperty(const House& house, const Household& me, double u) const;
    /// As above, drawing u.
    [[nodiscard]] bool decideToSellInvestmentProperty(const House& house, const Household& me) const;

    /// Probability of bidding for a new investment property this month: 0 below the target balance
    /// (with a 1e-9 relative tolerance, so rounding cannot decide it: see VERIFICATION.md);
    /// 1 if owning only a home; 0 if the maximum mortgage cannot buy the lowest quality; otherwise
    /// from the expected equity yield of the most leveraged purchase.
    [[nodiscard]] double probabilityToBuyInvestmentProperty(const Household& me) const;
    /// u < probabilityToBuyInvestmentProperty.
    [[nodiscard]] bool decideToBuyInvestmentProperty(const Household& me, double u) const;
    /// As above, drawing u.
    [[nodiscard]] bool decideToBuyInvestmentProperty(const Household& me) const;

    /// New asking price for a house still unsold: with probability P_SALE_PRICE_REDUCE, cut by a
    /// log-normal percentage (never below half).
    [[nodiscard]] double rethinkHouseSalePrice(const HouseOfferRecord& sale, double u, double z) const;
    /// As above, drawing u and z.
    [[nodiscard]] double rethinkHouseSalePrice(const HouseOfferRecord& sale) const;

    /// The same for an unlet house on the rental market.
    [[nodiscard]] double rethinkHouseRentPrice(const HouseOfferRecord& sale, double u, double z) const;
    /// As above, drawing u and z.
    [[nodiscard]] double rethinkHouseRentPrice(const HouseOfferRecord& sale) const;

    /// Investor's weight on capital gains: 0 rental yield only, 1 capital gains only (0 for non-investors).
    [[nodiscard]] double getBTLCapGainCoefficient() const noexcept { return BTLCapGainCoefficient_; }
    /// Whether the household is a buy-to-let investor (fixed for life).
    [[nodiscard]] bool isPropertyInvestor() const noexcept { return BTLInvestor_; }
    /// Propensity to save, in [0, 1): where in the wealth distribution the household aims to be.
    [[nodiscard]] double getPropensityToSave() const noexcept { return propensityToSave_; }

    /// The logistic function 1 / (1 + e^-x).
    [[nodiscard]] static double sigma(double x);

private:
    /// Set the fixed traits from the draws (shared by both constructors).
    void init(double incomePercentile, double uPropensity, double uBTL, double uStrategy);
    /// A uniform draw on [0, 1) from the run's generator.
    [[nodiscard]] double uniform() const;
    /// A standard normal draw from the run's generator.
    [[nodiscard]] double gaussian() const;
    /// The return investors compare property with: BTL_ALTERNATIVE_RETURN if enabled, else 0.
    [[nodiscard]] double getBTLAlternativeReturn() const;
    /// Annual financing cost of a mortgaged investment per unit of equity.
    [[nodiscard]] double getBTLFinancingCostRate(const MortgageAgreement& mortgage, double equity) const;
    /// Expected house price growth over the next year: the long-term trend, damped or amplified,
    /// plus a constant.
    [[nodiscard]] double getLongTermHPAExpectation() const;

    Environment* env_;
    bool BTLInvestor_ = false;
    /// 0 cares only about rental yield, 1 only about capital gains.
    double BTLCapGainCoefficient_ = 0.0;
    double propensityToSave_ = 0.0;
};

}  // namespace housing
