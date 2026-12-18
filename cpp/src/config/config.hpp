#pragma once

/// @file
/// housing.Config: every model parameter, read from a .properties config file.
///
/// Field names, order and comments are generated from src/main/java/housing/Config.java, so a
/// field can be found by its Java name. Java fills the fields by reflection; here a table maps each
/// name to its member (config.cpp).
///
/// Reading rules (the same values as Java for every config in input-data-versions/, which the
/// tests check), but stricter on bad input:
///   * the file is read with config::Properties; values are trimmed;
///   * int fields must be integers, double fields numbers, boolean fields "true" or "false";
///     String fields have every ' and " removed;
///   * every field must be present, except recordTotalDebt, recordHousingStatus and
///     recordConsumption (false when absent), and every key must be a field;
///   * the derived parameters are then computed from the values read.
/// Java prints an error for a bad, missing or unknown value and runs on with a default; here any
/// such problem stops loading with std::runtime_error listing all of them, so a typo in a config
/// cannot silently change a run.

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace housing::config {

/// Config.DerivedParams: parameters computed from the file's values, not read from it.
struct DerivedParams {
    // House parameters
    std::int32_t N_QUALITIES = 0;  ///< Number of quality bands for houses
    // Housing market parameters
    std::int32_t HPI_RECORD_LENGTH = 0;  ///< Number of months to record HPI (to compute price growth at different time scales)
    double MONTHS_UNDER_OFFER = 0.0;   ///< Time (in months) that a house remains under offer
    double SMOOTHING_FACTOR = 0.0;     ///< Smoothing factor for exponential moving averaging, i.e., (1 - Exponential Decay Constant)
    double HOUSE_PRICES_MEAN = 0.0;    ///< Mean of reference house prices (scale + shape**2/2)
    // Household behaviour parameters: general
    double MONTHLY_P_SELL = 0.0;  ///< Monthly probability for owner-occupiers to sell their houses
    // Household behaviour parameters: rent
    double TENANCY_LENGTH_AVERAGE = 0.0;  ///< Average number of months a tenant will stay in a rented house
    // Bank parameters
    std::int32_t N_PAYMENTS = 0;  ///< Number of monthly repayments (mortgage duration in months)
    // Construction parameters
    double UK_HOUSES_PER_HOUSEHOLD = 0.0;  ///< Target ratio of houses per household

    [[nodiscard]] std::int32_t getHPIRecordLength() const noexcept { return HPI_RECORD_LENGTH; }
};

/// Config.Constants: fixed values, neither read nor derived.
struct Constants {
    std::int32_t DAYS_IN_MONTH = 30;
    std::int32_t MONTHS_IN_YEAR = 12;
};

/// The value of one parameter, of the Java field's type.
using FieldValue = std::variant<std::int32_t, double, bool, std::string>;

struct Config {
    /// Read a config file like `new Config(configFileName)` (see the file comment). Throws
    /// std::runtime_error if the file cannot be read or has bad, missing or unknown values.
    [[nodiscard]] static Config load(const std::filesystem::path& file);

    /// The same from the text of a config file; `source` names it in error messages.
    [[nodiscard]] static Config parse(std::string_view text, const std::string& source = "config");

    /// Names of the parameters read from the file, in Java declaration order.
    [[nodiscard]] static std::vector<std::string_view> fieldNames();

    /// A parameter by its Java name: "SEED", "derived.N_QUALITIES" or "constants.DAYS_IN_MONTH".
    /// Throws std::out_of_range for an unknown name.
    [[nodiscard]] FieldValue fieldValue(std::string_view name) const;

    /// Config.getUKHouseholds().
    [[nodiscard]] std::int32_t getUKHouseholds() const noexcept { return UK_HOUSEHOLDS; }

    // USER SET PARAMETERS

    // General model control
    std::int32_t SEED = 0;  ///< Seed for the random number generator
    std::int32_t N_STEPS = 0;  ///< Simulation duration in time steps
    std::int32_t N_SIMS = 0;  ///< Number of simulations to run (monte-carlo)
    std::int32_t TARGET_POPULATION = 0;  ///< Target number of households
    std::int32_t TIME_TO_START_RECORDING_TRANSACTIONS = 0;  ///< Time step to start recording transactions (to avoid too large files)
    std::int32_t ROLLING_WINDOW_SIZE_FOR_CORE_INDICATORS = 0;  ///< Size, in months, of the rolling window used to compute averages of core indicators
    double CUMULATIVE_WEIGHT_BEYOND_YEAR = 0.0;  ///< Total cumulative weight given to events older than 12 months when computing exponential moving averages
    bool recordTransactions = false;  ///< True to write data for each transaction
    bool recordNBidUpFrequency = false;  ///< True to write the frequency of the number of bid-ups
    bool recordCoreIndicators = false;  ///< True to write time series for each core indicator
    bool recordQualityBandPrice = false;  ///< True to write time series of prices for each quality band to a single file per run
    bool recordHouseholdID = false;  ///< True to write individual household ID so as to identify households across time steps
    bool recordEmploymentIncome = false;  ///< True to write individual household monthly gross employment income data
    bool recordRentalIncome = false;  ///< True to write individual household monthly gross rental income data (after market clearing)
    bool recordBankBalance = false;  ///< True to write individual household liquid wealth (bank balance) data (after market clearing)
    bool recordHousingWealth = false;  ///< True to write individual household housing wealth data (after market clearing, assuming constant house prices!)
    bool recordTotalDebt = false;  ///< True to write individual household mortgage debt data (after market clearing)
    bool recordNHousesOwned = false;  ///< True to write individual household number of houses owned data (after market clearing)
    bool recordHousingStatus = false;  ///< True to write individual household housing-status data (after market clearing)
    bool recordAge = false;  ///< True to write individual household age of the household representative person
    bool recordConsumption = false;  ///< True to write individual household non-housing consumption data
    bool recordSavingRate = false;  ///< True to write individual household saving rate data [1 - (taxExpenses + housing expenses(except deposits) + essentialConsumption + nonEssentialConsumption)/monthlyGrossTotalIncome]

    // Central Bank policy
    double CENTRAL_BANK_INITIAL_BASE_RATE = 0.0;  ///< Central Bank initial base rate
    double CENTRAL_BANK_LTV_HARD_MAX_FTB = 0.0;  ///< Mandatory Central Bank policy: Hard maximum LTV ratio for first-time buyers
    double CENTRAL_BANK_LTV_HARD_MAX_HM = 0.0;  ///< Mandatory Central Bank policy: Hard maximum LTV ratio for home movers
    double CENTRAL_BANK_LTV_HARD_MAX_BTL = 0.0;  ///< Mandatory Central Bank policy: Hard maximum LTV ratio for BTL investors
    double CENTRAL_BANK_LTI_SOFT_MAX_FTB = 0.0;  ///< Mandatory Central Bank policy: Soft maximum LTI ratio for first-time buyers
    double CENTRAL_BANK_LTI_SOFT_MAX_HM = 0.0;  ///< Mandatory Central Bank policy: Soft maximum LTI ratio for home movers
    double CENTRAL_BANK_LTI_MAX_FRAC_OVER_SOFT_MAX_FTB = 0.0;  ///< Mandatory Central Bank policy: Maximum fraction of mortgages allowed to go over their LTI soft limit
    double CENTRAL_BANK_LTI_MAX_FRAC_OVER_SOFT_MAX_HM = 0.0;  ///< Mandatory Central Bank policy: Maximum fraction of mortgages allowed to go over their LTI soft limit
    std::int32_t CENTRAL_BANK_LTI_MONTHS_TO_CHECK = 0;  ///< Mandatory Central Bank policy: Months to check for moving average of fraction of mortgages over their LTI soft limit
    double CENTRAL_BANK_AFFORDABILITY_HARD_MAX = 0.0;  ///< Mandatory Central Bank policy: Hard maximum fraction of household's income to be spent on mortgage repayments
    double CENTRAL_BANK_ICR_HARD_MIN = 0.0;  ///< Mandatory Central Bank policy: Hard minimum ratio between (expected) annual rental income and annual interest payments

    // INPUT CALIBRATED PARAMETERS (including design decisions with robustness analysis)

    // General
    std::int32_t UK_HOUSEHOLDS = 0;  ///< Number of households in the UK, used to compute core indicators and the ratio of houses per household
    std::int32_t UK_DWELLINGS = 0;  ///< Number of dwellings in the UK, used to compute the ratio of houses per household

    // Household
    std::string DATA_AGE_DISTRIBUTION;  ///< Address for data on the age distribution of household representative persons
    std::string DATA_INCOME_GIVEN_AGE;  ///< Address for conditional probability of total gross non-rent income given age
    std::string DATA_WEALTH_GIVEN_INCOME;  ///< Address for conditional probability of liquid wealth given total gross non-rent income

    // Household behaviour: Consumption
    double ESSENTIAL_CONSUMPTION_FRACTION = 0.0;  ///< Fraction of Government support necessarily spent monthly by all households as essential consumption
    double MAXIMUM_CONSUMPTION_FRACTION = 0.0;  ///< Maximum monthly consumption as a fraction of the household's gross annual income

    // Household behaviour: Expectations
    double HPA_EXPECTATION_FACTOR = 0.0;  ///< Dampening (or multiplier) factor for previous trend when computing future HPI growth expectations
    double HPA_EXPECTATION_CONST = 0.0;  ///< Constant to be added or subtracted from previous trend when computing future HPI growth expectations
    std::int32_t HPA_YEARS_TO_CHECK = 0;  ///< Number of years of the HPI record to check when computing the annual HPA

    // Household behaviour: Purchase: Desired purchase expenditure
    double BUY_SCALE = 0.0;  ///< Scale, number of annual salaries (raised to the BUY_EXPONENT power) the buyer is willing to spend
    double BUY_EXPONENT = 0.0;  ///< Exponent to which the annual gross employment income of the household is raised when computing its budget
    double BUY_MU = 0.0;  ///< Mean of the normal noise used to create a log-normal variate, which is then used as a multiplicative noise
    double BUY_SIGMA = 0.0;  ///< Standard deviation of the normal noise used to create a log-normal variate, which is then used as a multiplicative noise

    // Household behaviour: Purchase: Desired down-payment
    double DOWNPAYMENT_FTB_SCALE = 0.0;  ///< Scale parameter for the log-normal distribution of downpayments by first-time-buyers
    double DOWNPAYMENT_FTB_SHAPE = 0.0;  ///< Shape parameter for the log-normal distribution of downpayments by first-time-buyers
    double DOWNPAYMENT_OO_SCALE = 0.0;  ///< Scale parameter for the log-normal distribution of downpayments by owner-occupiers
    double DOWNPAYMENT_OO_SHAPE = 0.0;  ///< Shape parameter for the log-normal distribution of downpayments by owner-occupiers
    double DOWNPAYMENT_BTL_MEAN = 0.0;  ///< Average down-payment, as a percentage of house price, for but-to-let investors
    double DOWNPAYMENT_BTL_EPSILON = 0.0;  ///< Standard deviation of the noise for down-payments by buy-to-let investors
    bool enableBTLDownpaymentLognormal = false;  ///< True to use HPI-scaled log-normal downpayments for BTL investors
    double DOWNPAYMENT_BTL_SCALE = 0.0;  ///< Scale parameter for the log-normal distribution of downpayments by buy-to-let investors
    double DOWNPAYMENT_BTL_SHAPE = 0.0;  ///< Shape parameter for the log-normal distribution of downpayments by buy-to-let investors

    // Household behaviour: Sale: Sale decision
    double HOLD_PERIOD = 0.0;  ///< Average period, in years, for which owner-occupiers hold their houses

    // Household behaviour: Sale: Initial sale price
    std::string DATA_INITIAL_SALE_MARKUP_DIST;  ///< Address for probability distribution of sale price mark-ups

    // Household behaviour: Sale: Sale price reduction
    double P_SALE_PRICE_REDUCE = 0.0;  ///< Monthly probability of reducing the price of a house on the market
    double REDUCTION_MU = 0.0;  ///< Mean percentage log-reduction for prices of houses on the market
    double REDUCTION_SIGMA = 0.0;  ///< Standard deviation of percentage log-reductions for prices of houses on the market

    // Household behaviour: Buy-to-let
    std::string DATA_BTL_PROBABILITY;  ///< Probability of being a buy-to-let investor per income percentile bin
    double BTL_P_INCOME_DRIVEN = 0.0;  ///< Probability of a BTL investor having a rental-income-driven strategy
    double BTL_P_CAPITAL_DRIVEN = 0.0;  ///< Probability of a BTL investor having a capital-gains-driven strategy
    double BTL_INCOME_DRIVEN_CAP_GAIN_COEFF = 0.0;  ///< Weight that rental-income-driven BTL investors put on capital gains
    double BTL_CAPITAL_DRIVEN_CAP_GAIN_COEFF = 0.0;  ///< Weight that capital-gains-driven BTL investors put on capital gains
    double BTL_MIX_DRIVEN_CAP_GAIN_COEFF = 0.0;  ///< Weight that mix-driven BTL investors put on capital gains
    bool enableBTLAlternativeReturn = false;  ///< True to subtract the alternative return from BTL expected equity yields
    double BTL_ALTERNATIVE_RETURN = 0.0;  ///< Expected return on alternative (non-BTL) investments

    // Household behaviour: Rent: Rent Desired rental expenditure
    double DESIRED_RENT_SCALE = 0.0;  ///< Scale, number of annual salaries (raised to the DESIRED_RENT_EXPONENT power) the household is willing to spend on rent
    double DESIRED_RENT_EXPONENT = 0.0;  ///< Exponent to which the annual gross employment income of the household is raised when computing its rental budget

    // Household behaviour: Rent: Rental length
    std::int32_t TENANCY_LENGTH_MIN = 0;  ///< Minimum number of months of a rental contract
    std::int32_t TENANCY_LENGTH_MAX = 0;  ///< Maximum number of months of a rental contract

    // Household behaviour: Rent-out: Initial rent-out price
    std::string DATA_INITIAL_RENT_MARKUP_DIST;  ///< Address for probability distribution of rent price mark-ups

    // Household behaviour: Rent-out: Rent-out price reduction
    double P_RENT_PRICE_REDUCE = 0.0;  ///< Monthly probability of reducing the price of a house on the market
    double RENT_REDUCTION_MU = 0.0;  ///< Mean percentage log-reduction for prices of houses on the market
    double RENT_REDUCTION_SIGMA = 0.0;  ///< Standard deviation of percentage log-reductions for prices of houses on the market

    // Housing market
    double DAYS_UNDER_OFFER = 0.0;  ///< Time (in days) that a house remains under offer
    double BIDUP = 0.0;  ///< Smallest proportional increase in price that can cause a gazump
    double HOUSE_PRICES_SCALE = 0.0;  ///< Scale parameter for the log-normal distribution of house prices (logarithm of median house price = mean and median of logarithmic house prices)
    double HOUSE_PRICES_SHAPE = 0.0;  ///< Shape parameter for the log-normal distribution of house prices (standard deviation of logarithmic house prices)
    double RENTAL_PRICES_SCALE = 0.0;  ///< Scale parameter for the log-normal distribution of house rental prices (logarithm of median house rental price = mean and median of logarithmic house rental prices)
    double RENTAL_PRICES_SHAPE = 0.0;  ///< Shape parameter for the log-normal distribution of house rental prices (standard deviation of logarithmic house rental prices)
    double RENT_GROSS_YIELD = 0.0;  ///< Profit margin for buy-to-let investors

    // Bank
    bool enableBTLAmortizingMortgageMode = false;  ///< True to size and price BTL mortgages using amortising payments
    std::int32_t MORTGAGE_DURATION_YEARS = 0;  ///< Mortgage duration in years
    std::int32_t BANK_AGE_LIMIT = 0;  ///< Maximum age for a household to get a mortgage and maximum age for a non-BTL household to finish repaying its mortgages
    double BANK_INITIAL_RATE = 0.0;  ///< Private bank's initial interest rate
    double BANK_INITIAL_CREDIT_SUPPLY = 0.0;  ///< Private bank's initial supply of credit per household per month
    double BANK_D_INTEREST_D_DEMAND = 0.0;  ///< Rate of change of the interest rate in response to a change in the demand for credit per household per month (in points per pound per household per month)
    double BANK_LTV_HARD_MAX_FTB = 0.0;  ///< Internal private bank policy: Hard maximum LTV ratio for first-time buyers
    double BANK_LTV_HARD_MAX_HM = 0.0;  ///< Internal private bank policy: Hard maximum LTV ratio for home movers
    double BANK_LTV_HARD_MAX_BTL = 0.0;  ///< Internal private bank policy: Hard maximum LTV ratio for BTL investors
    double BANK_LTI_HARD_MAX_FTB = 0.0;  ///< Internal private bank policy: Hard maximum LTI ratio for first-time-buyers
    double BANK_LTI_HARD_MAX_HM = 0.0;  ///< Internal private bank policy: Hard maximum LTI ratio for home movers
    double BANK_AFFORDABILITY_HARD_MAX = 0.0;  ///< Internal private bank policy: Hard maximum fraction of household's income to be spent on mortgage repayments
    double BANK_ICR_HARD_MIN = 0.0;  ///< Internal private bank policy: Hard minimum ratio between (expected) annual rental income and annual interest payments

    // Government
    double GOVERNMENT_GENERAL_PERSONAL_ALLOWANCE = 0.0;  ///< General personal allowance to be deducted when computing taxable income
    double GOVERNMENT_INCOME_LIMIT_FOR_PERSONAL_ALLOWANCE = 0.0;  ///< Limit of income above which personal allowance starts to decrease £1 for every £2 of income above this limit
    double GOVERNMENT_MONTHLY_INCOME_SUPPORT = 0.0;  ///< Income support for a couple, both over 18 years old (Jobseeker's allowance)
    std::string DATA_TAX_RATES;  ///< Address for tax bands and rates data
    std::string DATA_NATIONAL_INSURANCE_RATES;  ///< Address for national insurance bands and rates data

    // OUTPUT CALIBRATED PARAMETERS

    // Household behaviour: Rent vs purchase decision
    double PSYCHOLOGICAL_COST_OF_RENTING = 0.0;  ///< Annual psychological cost of renting
    double SENSITIVITY_RENT_OR_PURCHASE = 0.0;  ///< Sensitivity parameter of the decision between buying and renting

    // Household behaviour: Buy-to-let
    double BTL_PROBABILITY_MULTIPLIER = 0.0;  ///< Multiplier for the probability of being a buy-to-let investor
    double BTL_CHOICE_INTENSITY = 0.0;  ///< Shape parameter, or intensity of choice on effective yield when deciding whether buy/sell a BTL property

    // Housing market
    double MARKET_AVERAGE_PRICE_DECAY = 0.0;  ///< Decay constant for the exponential moving average of sale prices

    // LEGACY PARAMETERS

    // Household behaviour: Purchase: Desired purchase expenditure
    double BUY_WEIGHT_HPA = 0.0;  ///< Weight given to house price appreciation when deciding how much to spend

    // Household behaviour: Purchase: Desired down-payment
    double DOWNPAYMENT_BANK_BALANCE_FOR_CASH_SALE = 0.0;  ///< If bankBalance/housePrice is above this, payment will be made fully in cash

    // Household behaviour: Rent Desired rental expenditure
    double DESIRED_RENT_MU = 0.0;  ///< Mean of the normal noise used to create a log-normal variate, which is then used as a multiplicative noise for the desired rental budget
    double DESIRED_RENT_SIGMA = 0.0;  ///< Standard deviation of the normal noise used to create a log-normal variate, which is then used as a multiplicative noise for the desired rental budget

    /** Derived parameters and constants **/

    Constants constants;
    DerivedParams derivedParams;
};

}  // namespace housing::config
