#include "housing/household_behaviour.hpp"

#include <algorithm>
#include <cmath>
#include <random>
#include <stdexcept>

#include <boost/math/distributions/lognormal.hpp>

#include "housing/bank.hpp"
#include "housing/environment.hpp"
#include "housing/house.hpp"
#include "housing/household.hpp"
#include "housing/housing_market_record.hpp"
#include "utilities/uniform.hpp"

namespace housing {

HouseholdBehaviour::HouseholdBehaviour(Environment& env, double incomePercentile, double uPropensity, double uBTL,
                                       double uStrategy)
    : env_(&env) {
    init(incomePercentile, uPropensity, uBTL, uStrategy);
}

HouseholdBehaviour::HouseholdBehaviour(Environment& env, double incomePercentile) : env_(&env) {
    const double uPropensity = uniform();
    const double uBTL = uniform();
    const double uStrategy = uniform();
    init(incomePercentile, uPropensity, uBTL, uStrategy);
}

void HouseholdBehaviour::init(double incomePercentile, double uPropensity, double uBTL, double uStrategy) {
    const config::Config& c = env_->config;
    // Propensity to save, fixed for the household's life
    propensityToSave_ = uPropensity;
    // Buy-to-let "gene", more likely at higher income percentiles...
    BTLCapGainCoefficient_ = 0.0;
    BTLInvestor_ = uBTL < c.BTL_PROBABILITY_MULTIPLIER * env_->data.btlProbability.getBinAt(incomePercentile);
    // ...and, for investors, a rental-income-driven, capital-gains-driven or mixed strategy
    if (BTLInvestor_) {
        if (uStrategy < c.BTL_P_INCOME_DRIVEN) {
            BTLCapGainCoefficient_ = c.BTL_INCOME_DRIVEN_CAP_GAIN_COEFF;
        } else if (uStrategy < c.BTL_P_INCOME_DRIVEN + c.BTL_P_CAPITAL_DRIVEN) {
            BTLCapGainCoefficient_ = c.BTL_CAPITAL_DRIVEN_CAP_GAIN_COEFF;
        } else {
            BTLCapGainCoefficient_ = c.BTL_MIX_DRIVEN_CAP_GAIN_COEFF;
        }
    }
}

double HouseholdBehaviour::uniform() const { return utilities::uniform01(env_->rng); }

double HouseholdBehaviour::gaussian() const { return std::normal_distribution<double>(0.0, 1.0)(env_->rng); }

double HouseholdBehaviour::sigma(double x) { return 1.0 / (1.0 + std::exp(-1.0 * x)); }

//----- General behaviour -----//

double HouseholdBehaviour::getDesiredConsumption(double bankBalance, double annualGrossTotalIncome,
                                                 double monthlyDisposableIncome) const {
    return 0.5 * std::max(bankBalance - env_->data.wealth.getDesiredBankBalance(annualGrossTotalIncome, propensityToSave_) +
                              monthlyDisposableIncome,
                          0.0);
}

//----- Owner-occupier behaviour -----//

double HouseholdBehaviour::updateDesiredPurchasePrice(double annualGrossEmploymentIncome, double z) const {
    const config::Config& c = env_->config;
    return c.BUY_SCALE * std::pow(annualGrossEmploymentIncome, c.BUY_EXPONENT) * std::exp(c.BUY_MU + c.BUY_SIGMA * z);
}

double HouseholdBehaviour::updateDesiredPurchasePrice(double annualGrossEmploymentIncome) const {
    return updateDesiredPurchasePrice(annualGrossEmploymentIncome, gaussian());
}

double HouseholdBehaviour::getDesiredRentPrice(double annualGrossEmploymentIncome, double monthlyNetTotalIncome,
                                               double z) const {
    const config::Config& c = env_->config;
    const double desiredRentalPrice = c.DESIRED_RENT_SCALE * std::pow(annualGrossEmploymentIncome, c.DESIRED_RENT_EXPONENT) *
                                      std::exp(c.DESIRED_RENT_MU + c.DESIRED_RENT_SIGMA * z);
    // Never more than the net income left after essential consumption
    return std::min(desiredRentalPrice,
                    monthlyNetTotalIncome - c.ESSENTIAL_CONSUMPTION_FRACTION * c.GOVERNMENT_MONTHLY_INCOME_SUPPORT);
}

double HouseholdBehaviour::getDesiredRentPrice(double annualGrossEmploymentIncome, double monthlyNetTotalIncome) const {
    return getDesiredRentPrice(annualGrossEmploymentIncome, monthlyNetTotalIncome, gaussian());
}

double HouseholdBehaviour::getInitialSalePrice(std::int32_t quality, double principal, double u) const {
    return std::max(env_->data.saleMarkUp.inverseCumulativeProbability(u) *
                        env_->housingMarketStats.getExpAvSalePriceForQuality(quality),
                    principal);
}

double HouseholdBehaviour::getInitialSalePrice(std::int32_t quality, double principal) const {
    return getInitialSalePrice(quality, principal, uniform());
}

double HouseholdBehaviour::getInitialRentPrice(std::int32_t quality, double u) const {
    return env_->data.rentMarkUp.inverseCumulativeProbability(u) *
           env_->rentalMarketStats.getExpAvSalePriceForQuality(quality);
}

double HouseholdBehaviour::getInitialRentPrice(std::int32_t quality) const {
    return getInitialRentPrice(quality, uniform());
}

double HouseholdBehaviour::probabilityToSellHome() const {
    // Buy-to-let investors never sell their home
    return isPropertyInvestor() ? 0.0 : env_->config.derivedParams.MONTHLY_P_SELL;
}

bool HouseholdBehaviour::decideToSellHome() const { return decideToSellHome(uniform()); }

double HouseholdBehaviour::decideDownPayment(const Household& me, double housePrice, bool isHome, double z) const {
    const config::Config& c = env_->config;
    // Rich enough: pay cash
    if (me.getBankBalance() > housePrice * c.DOWNPAYMENT_BANK_BALANCE_FOR_CASH_SALE) return housePrice;
    double downpayment = 0.0;
    if (me.isFirstTimeBuyer()) {
        // First-time buyers put down all their savings
        downpayment = me.getBankBalance();
    } else if (!isHome) {
        if (c.enableBTLDownpaymentLognormal) {
            downpayment = env_->housingMarketStats.getHPI() *
                          boost::math::quantile(env_->data.downpaymentBTL, me.getIncomePercentile());
        } else {
            downpayment = housePrice * std::max(0.0, c.DOWNPAYMENT_BTL_MEAN + c.DOWNPAYMENT_BTL_EPSILON * z);
        }
    } else {
        // The HPI moves the (aggregate) distribution with the price level
        downpayment = env_->housingMarketStats.getHPI() *
                      boost::math::quantile(env_->data.downpaymentOO, me.getIncomePercentile());
    }
    return std::min(downpayment, me.getBankBalance());
}

double HouseholdBehaviour::decideDownPayment(const Household& me, double housePrice, bool isHome) const {
    return decideDownPayment(me, housePrice, isHome, gaussian());
}

//----- Renter behaviour -----//

double HouseholdBehaviour::probabilityToBuyRatherThanRent(const Household& me, double purchasePrice,
                                                          double desiredDownPayment, double desiredPrice) const {
    const config::Config& c = env_->config;
    const HousingMarketStatsView& stats = env_->housingMarketStats;
    const std::int32_t topQuality = c.derivedParams.N_QUALITIES - 1;
    // Investors never rent
    if (isPropertyInvestor()) return 1.0;
    // The best quality the household could buy; rent if it cannot afford even the lowest
    const std::int32_t newHouseQuality = stats.getMaxQualityForPrice(purchasePrice);
    if (newHouseQuality < 0) return 0.0;
    // Cap the price at the average price of the top quality, so the mortgage cost compared with
    // the rent stays reasonable
    if (newHouseQuality == topQuality) purchasePrice = stats.getExpAvSalePriceForQuality(topQuality);
    // Rent if the desired price (capped at the top quality's) is above the maximum mortgage price
    if (std::min(desiredPrice, stats.getExpAvSalePriceForQuality(topQuality)) >
        env_->bank.getMaxMortgagePrice(me.borrower(), true)) {
        return 0.0;
    }
    // Yearly cost of owning (mortgage payments less expected capital gains) and of renting the same
    // quality, compared through a logistic function
    const MortgageAgreement mortgageApproval =
        env_->bank.requestApproval(me.borrower(), purchasePrice, desiredDownPayment, true);
    const double costOfHouse =
        mortgageApproval.monthlyPayment * c.constants.MONTHS_IN_YEAR - purchasePrice * getLongTermHPAExpectation();
    const double costOfRent =
        env_->rentalMarketStats.getExpAvSalePriceForQuality(newHouseQuality) * c.constants.MONTHS_IN_YEAR;
    return sigma(c.SENSITIVITY_RENT_OR_PURCHASE * (costOfRent * (1.0 + c.PSYCHOLOGICAL_COST_OF_RENTING) - costOfHouse));
}

bool HouseholdBehaviour::decideRentOrPurchase(const Household& me, double purchasePrice, double desiredDownPayment,
                                              double desiredPrice, double u) const {
    return u < probabilityToBuyRatherThanRent(me, purchasePrice, desiredDownPayment, desiredPrice);
}

bool HouseholdBehaviour::decideRentOrPurchase(const Household& me, double purchasePrice, double desiredDownPayment,
                                              double desiredPrice) const {
    return decideRentOrPurchase(me, purchasePrice, desiredDownPayment, desiredPrice, uniform());
}

//----- Property investor behaviour -----//

double HouseholdBehaviour::probabilityToSellInvestmentProperty(const House& house, const Household& me) const {
    const config::Config& c = env_->config;
    const MortgageAgreement* mortgage = me.mortgageFor(house);
    if (mortgage == nullptr) throw std::logic_error("investment property without a mortgage agreement");
    // Within 2 years of maturity, sell whenever the balance cannot repay the principal
    if (mortgage->nPayments <= 24 && mortgage->principal > me.getBankBalance()) return 1.0;
    // Always keep at least one investment property (two houses), and never sell while it is let
    if (me.getNProperties() < 3) return 0.0;
    if (!house.isOnRentalMarket()) return 0.0;

    // Expected yield on equity: a mix of rental yield and capital gain, times the leverage
    const double currentMarketPrice = env_->housingMarketStats.getExpAvSalePriceForQuality(house.getQuality());
    const double equity = std::max(0.01, currentMarketPrice - mortgage->principal);  // 0.01 avoids dividing by 0
    const double leverage = currentMarketPrice / equity;
    const double currentRentalYield = house.getRentalRecord()->getPrice() * c.constants.MONTHS_IN_YEAR *
                                      env_->rentalMarketStats.getAvOccupancyForQuality(house.getQuality()) /
                                      currentMarketPrice;
    const double financingCostRate = getBTLFinancingCostRate(*mortgage, equity);
    const double expectedEquityYield = leverage * ((1.0 - BTLCapGainCoefficient_) * currentRentalYield +
                                                   BTLCapGainCoefficient_ * getLongTermHPAExpectation() -
                                                   getBTLAlternativeReturn()) -
                                       financingCostRate;
    // Probability to keep it for another month, from a yearly logistic choice
    const double pKeep = std::pow(sigma(c.BTL_CHOICE_INTENSITY * expectedEquityYield), 1.0 / c.constants.MONTHS_IN_YEAR);
    return 1.0 - pKeep;
}

bool HouseholdBehaviour::decideToSellInvestmentProperty(const House& house, const Household& me, double u) const {
    return u < probabilityToSellInvestmentProperty(house, me);
}

bool HouseholdBehaviour::decideToSellInvestmentProperty(const House& house, const Household& me) const {
    return decideToSellInvestmentProperty(house, me, uniform());
}

/// Relative tolerance of the investor's desired bank balance check (Java DESIRED_BALANCE_TOLERANCE).
constexpr double kDesiredBalanceTolerance = 1e-9;

double HouseholdBehaviour::probabilityToBuyInvestmentProperty(const Household& me) const {
    const config::Config& c = env_->config;
    // Not below the target bank balance. The consumption rule moves the balance halfway to the target every
    // month, so the two end up equal to within rounding: a balance within kDesiredBalanceTolerance counts as
    // reached, so that the decision does not depend on the last bits of floating-point arithmetic.
    if (me.getBankBalance() < env_->data.wealth.getDesiredBankBalance(me.getAnnualGrossTotalIncome(), propensityToSave_)
                                  * (1.0 - kDesiredBalanceTolerance)) {
        return 0.0;
    }
    // Always buy a first investment property (when owning only a home)
    if (me.getNProperties() < 2) return 1.0;
    // Not if the maximum mortgage cannot buy the lowest quality
    const double maxPrice = env_->bank.getMaxMortgagePrice(me.borrower(), false);
    if (maxPrice < env_->housingMarketStats.getExpAvSalePriceForQuality(0)) return 0.0;

    // Expected yield on equity of the most leveraged purchase (maximum mortgage, minimum down
    // payment) at the average rental yield over all qualities
    const MortgageAgreement mortgage = env_->bank.requestApproval(me.borrower(), maxPrice, 0.0, false);
    const double equity = std::max(0.01, mortgage.downPayment);  // 0.01 avoids dividing by 0
    const double leverage = mortgage.purchasePrice / equity;
    const double rentalYield = env_->rentalMarketStats.getExpAvFlowYield();
    const double financingCostRate = getBTLFinancingCostRate(mortgage, equity);
    const double expectedEquityYield = leverage * ((1.0 - BTLCapGainCoefficient_) * rentalYield +
                                                   BTLCapGainCoefficient_ * getLongTermHPAExpectation() -
                                                   getBTLAlternativeReturn()) -
                                       financingCostRate;
    // Probability to buy this month, from a yearly logistic choice
    return 1.0 - std::pow(1.0 - sigma(c.BTL_CHOICE_INTENSITY * expectedEquityYield), 1.0 / c.constants.MONTHS_IN_YEAR);
}

bool HouseholdBehaviour::decideToBuyInvestmentProperty(const Household& me, double u) const {
    return u < probabilityToBuyInvestmentProperty(me);
}

bool HouseholdBehaviour::decideToBuyInvestmentProperty(const Household& me) const {
    return decideToBuyInvestmentProperty(me, uniform());
}

namespace {

/// A price cut of exp(mu + sigma z) percent, never below half the price (larger cuts have
/// probability under 1%).
double reducedPrice(double price, double mu, double sigmaLog, double z) {
    const double logReduction = mu + z * sigmaLog;
    return price * std::max(1.0 - std::exp(logReduction) / 100.0, 0.5);
}

}  // namespace

double HouseholdBehaviour::rethinkHouseSalePrice(const HouseOfferRecord& sale, double u, double z) const {
    const config::Config& c = env_->config;
    if (u < c.P_SALE_PRICE_REDUCE) return reducedPrice(sale.getPrice(), c.REDUCTION_MU, c.REDUCTION_SIGMA, z);
    return sale.getPrice();
}

double HouseholdBehaviour::rethinkHouseSalePrice(const HouseOfferRecord& sale) const {
    const double u = uniform();
    const double z = gaussian();
    return rethinkHouseSalePrice(sale, u, z);
}

double HouseholdBehaviour::rethinkHouseRentPrice(const HouseOfferRecord& sale, double u, double z) const {
    const config::Config& c = env_->config;
    if (u < c.P_RENT_PRICE_REDUCE) return reducedPrice(sale.getPrice(), c.RENT_REDUCTION_MU, c.RENT_REDUCTION_SIGMA, z);
    return sale.getPrice();
}

double HouseholdBehaviour::rethinkHouseRentPrice(const HouseOfferRecord& sale) const {
    const double u = uniform();
    const double z = gaussian();
    return rethinkHouseRentPrice(sale, u, z);
}

//----- Helpers -----//

double HouseholdBehaviour::getBTLAlternativeReturn() const {
    return env_->config.enableBTLAlternativeReturn ? env_->config.BTL_ALTERNATIVE_RETURN : 0.0;
}

double HouseholdBehaviour::getBTLFinancingCostRate(const MortgageAgreement& mortgage, double equity) const {
    // Amortising mode: the interest expense; interest-only (legacy) mode: the payment flow
    if (env_->config.enableBTLAmortizingMortgageMode) return mortgage.principal * mortgage.getAnnualInterestRate() / equity;
    return mortgage.nextPayment() * env_->config.constants.MONTHS_IN_YEAR / equity;
}

double HouseholdBehaviour::getLongTermHPAExpectation() const {
    return env_->housingMarketStats.getLongTermHPA() * env_->config.HPA_EXPECTATION_FACTOR +
           env_->config.HPA_EXPECTATION_CONST;
}

}  // namespace housing
