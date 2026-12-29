#pragma once

/// @file
/// housing.HouseholdBehaviour: a household's rules: consumption, bids, and whether to buy, sell,
/// rent or invest. Each random decision has a pure form taking its draws (u uniform, z normal),
/// compared with Java exactly in tests, and a form that draws them. Yes/no decisions are
/// "u < probability". Java code it never calls is not ported.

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
    /// Propensity to save, whether an investor (by income percentile) and its strategy.
    HouseholdBehaviour(Environment& env, double incomePercentile, double uPropensity, double uBTL, double uStrategy);
    /// The same with fresh draws.
    HouseholdBehaviour(Environment& env, double incomePercentile);

    //----- General behaviour -----//

    /// Monthly non-essential consumption: half of the balance above the target.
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

    /// Initial asking price: the quality's average price x a mark-up, at least the principal left.
    [[nodiscard]] double getInitialSalePrice(std::int32_t quality, double principal, double u) const;
    /// As above, drawing u.
    [[nodiscard]] double getInitialSalePrice(std::int32_t quality, double principal) const;

    /// Initial asking rent: average rent of the quality times a mark-up from the data.
    [[nodiscard]] double getInitialRentPrice(std::int32_t quality, double u) const;
    /// As above, drawing u.
    [[nodiscard]] double getInitialRentPrice(std::int32_t quality) const;

    /// Owner-occupiers sell on average every 11 years; investors never sell their home.
    [[nodiscard]] double probabilityToSellHome() const;
    /// u < probabilityToSellHome().
    [[nodiscard]] bool decideToSellHome(double u) const { return u < probabilityToSellHome(); }
    /// As above, drawing u.
    [[nodiscard]] bool decideToSellHome() const;

    /// Down payment: all of it for a cash buyer, all savings for a first-time buyer, else drawn by
    /// income percentile (buy-to-let: a noisy share of the price); at most the balance.
    [[nodiscard]] double decideDownPayment(const Household& me, double housePrice, bool isHome, double z) const;
    /// As above, drawing z.
    [[nodiscard]] double decideDownPayment(const Household& me, double housePrice, bool isHome) const;

    //----- Renter behaviour -----//

    /// Probability of buying rather than renting: 1 for investors, 0 if unaffordable, else logistic.
    [[nodiscard]] double probabilityToBuyRatherThanRent(const Household& me, double purchasePrice,
                                                        double desiredDownPayment, double desiredPrice) const;
    /// True to buy: u < probabilityToBuyRatherThanRent.
    [[nodiscard]] bool decideRentOrPurchase(const Household& me, double purchasePrice, double desiredDownPayment,
                                            double desiredPrice, double u) const;
    /// As above, drawing u.
    [[nodiscard]] bool decideRentOrPurchase(const Household& me, double purchasePrice, double desiredDownPayment,
                                            double desiredPrice) const;

    //----- Property investor behaviour -----//

    /// Probability of selling an investment property: 1 if it cannot repay near maturity, 0 with
    /// fewer than 3 houses or while let, else from its expected equity yield.
    [[nodiscard]] double probabilityToSellInvestmentProperty(const House& house, const Household& me) const;
    /// u < probabilityToSellInvestmentProperty.
    [[nodiscard]] bool decideToSellInvestmentProperty(const House& house, const Household& me, double u) const;
    /// As above, drawing u.
    [[nodiscard]] bool decideToSellInvestmentProperty(const House& house, const Household& me) const;

    /// Probability of bidding for an investment: 0 below the target balance (1e-9 tolerance), 1 with
    /// only a home, 0 if unaffordable, else from the expected equity yield.
    [[nodiscard]] double probabilityToBuyInvestmentProperty(const Household& me) const;
    /// u < probabilityToBuyInvestmentProperty.
    [[nodiscard]] bool decideToBuyInvestmentProperty(const Household& me, double u) const;
    /// As above, drawing u.
    [[nodiscard]] bool decideToBuyInvestmentProperty(const Household& me) const;

    /// Unsold house: with probability P_SALE_PRICE_REDUCE, cut by a log-normal percentage.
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
    /// Expected price growth next year: the scaled long-term trend plus a constant.
    [[nodiscard]] double getLongTermHPAExpectation() const;

    Environment* env_;
    bool BTLInvestor_ = false;
    /// 0 cares only about rental yield, 1 only about capital gains.
    double BTLCapGainCoefficient_ = 0.0;
    double propensityToSave_ = 0.0;
};

}  // namespace housing
