#include "config/config.hpp"

#include <array>
#include <cmath>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <type_traits>
#include <variant>

#include "config/properties.hpp"
#include "utilities/parse_number.hpp"

namespace housing::config {
    namespace {

        using Member = std::variant<std::int32_t Config::*, double Config::*, bool Config::*, std::string Config::*>;

        struct Field {
            std::string_view name;
            Member member;
        };

        /// Every field Java's Config reads, in declaration order (generated from Config.java).
        const std::array<Field, 111> kFields = { {
            { "SEED", &Config::SEED },
            { "N_STEPS", &Config::N_STEPS },
            { "N_SIMS", &Config::N_SIMS },
            { "TARGET_POPULATION", &Config::TARGET_POPULATION },
            { "TIME_TO_START_RECORDING_TRANSACTIONS", &Config::TIME_TO_START_RECORDING_TRANSACTIONS },
            { "ROLLING_WINDOW_SIZE_FOR_CORE_INDICATORS", &Config::ROLLING_WINDOW_SIZE_FOR_CORE_INDICATORS },
            { "CUMULATIVE_WEIGHT_BEYOND_YEAR", &Config::CUMULATIVE_WEIGHT_BEYOND_YEAR },
            { "recordTransactions", &Config::recordTransactions },
            { "recordNBidUpFrequency", &Config::recordNBidUpFrequency },
            { "recordCoreIndicators", &Config::recordCoreIndicators },
            { "recordQualityBandPrice", &Config::recordQualityBandPrice },
            { "recordHouseholdID", &Config::recordHouseholdID },
            { "recordEmploymentIncome", &Config::recordEmploymentIncome },
            { "recordRentalIncome", &Config::recordRentalIncome },
            { "recordBankBalance", &Config::recordBankBalance },
            { "recordHousingWealth", &Config::recordHousingWealth },
            { "recordTotalDebt", &Config::recordTotalDebt },
            { "recordNHousesOwned", &Config::recordNHousesOwned },
            { "recordHousingStatus", &Config::recordHousingStatus },
            { "recordAge", &Config::recordAge },
            { "recordConsumption", &Config::recordConsumption },
            { "recordSavingRate", &Config::recordSavingRate },
            { "CENTRAL_BANK_INITIAL_BASE_RATE", &Config::CENTRAL_BANK_INITIAL_BASE_RATE },
            { "CENTRAL_BANK_LTV_HARD_MAX_FTB", &Config::CENTRAL_BANK_LTV_HARD_MAX_FTB },
            { "CENTRAL_BANK_LTV_HARD_MAX_HM", &Config::CENTRAL_BANK_LTV_HARD_MAX_HM },
            { "CENTRAL_BANK_LTV_HARD_MAX_BTL", &Config::CENTRAL_BANK_LTV_HARD_MAX_BTL },
            { "CENTRAL_BANK_LTI_SOFT_MAX_FTB", &Config::CENTRAL_BANK_LTI_SOFT_MAX_FTB },
            { "CENTRAL_BANK_LTI_SOFT_MAX_HM", &Config::CENTRAL_BANK_LTI_SOFT_MAX_HM },
            { "CENTRAL_BANK_LTI_MAX_FRAC_OVER_SOFT_MAX_FTB", &Config::CENTRAL_BANK_LTI_MAX_FRAC_OVER_SOFT_MAX_FTB },
            { "CENTRAL_BANK_LTI_MAX_FRAC_OVER_SOFT_MAX_HM", &Config::CENTRAL_BANK_LTI_MAX_FRAC_OVER_SOFT_MAX_HM },
            { "CENTRAL_BANK_LTI_MONTHS_TO_CHECK", &Config::CENTRAL_BANK_LTI_MONTHS_TO_CHECK },
            { "CENTRAL_BANK_AFFORDABILITY_HARD_MAX", &Config::CENTRAL_BANK_AFFORDABILITY_HARD_MAX },
            { "CENTRAL_BANK_ICR_HARD_MIN", &Config::CENTRAL_BANK_ICR_HARD_MIN },
            { "UK_HOUSEHOLDS", &Config::UK_HOUSEHOLDS },
            { "UK_DWELLINGS", &Config::UK_DWELLINGS },
            { "DATA_AGE_DISTRIBUTION", &Config::DATA_AGE_DISTRIBUTION },
            { "DATA_INCOME_GIVEN_AGE", &Config::DATA_INCOME_GIVEN_AGE },
            { "DATA_WEALTH_GIVEN_INCOME", &Config::DATA_WEALTH_GIVEN_INCOME },
            { "ESSENTIAL_CONSUMPTION_FRACTION", &Config::ESSENTIAL_CONSUMPTION_FRACTION },
            { "MAXIMUM_CONSUMPTION_FRACTION", &Config::MAXIMUM_CONSUMPTION_FRACTION },
            { "HPA_EXPECTATION_FACTOR", &Config::HPA_EXPECTATION_FACTOR },
            { "HPA_EXPECTATION_CONST", &Config::HPA_EXPECTATION_CONST },
            { "HPA_YEARS_TO_CHECK", &Config::HPA_YEARS_TO_CHECK },
            { "BUY_SCALE", &Config::BUY_SCALE },
            { "BUY_EXPONENT", &Config::BUY_EXPONENT },
            { "BUY_MU", &Config::BUY_MU },
            { "BUY_SIGMA", &Config::BUY_SIGMA },
            { "DOWNPAYMENT_FTB_SCALE", &Config::DOWNPAYMENT_FTB_SCALE },
            { "DOWNPAYMENT_FTB_SHAPE", &Config::DOWNPAYMENT_FTB_SHAPE },
            { "DOWNPAYMENT_OO_SCALE", &Config::DOWNPAYMENT_OO_SCALE },
            { "DOWNPAYMENT_OO_SHAPE", &Config::DOWNPAYMENT_OO_SHAPE },
            { "DOWNPAYMENT_BTL_MEAN", &Config::DOWNPAYMENT_BTL_MEAN },
            { "DOWNPAYMENT_BTL_EPSILON", &Config::DOWNPAYMENT_BTL_EPSILON },
            { "enableBTLDownpaymentLognormal", &Config::enableBTLDownpaymentLognormal },
            { "DOWNPAYMENT_BTL_SCALE", &Config::DOWNPAYMENT_BTL_SCALE },
            { "DOWNPAYMENT_BTL_SHAPE", &Config::DOWNPAYMENT_BTL_SHAPE },
            { "HOLD_PERIOD", &Config::HOLD_PERIOD },
            { "DATA_INITIAL_SALE_MARKUP_DIST", &Config::DATA_INITIAL_SALE_MARKUP_DIST },
            { "P_SALE_PRICE_REDUCE", &Config::P_SALE_PRICE_REDUCE },
            { "REDUCTION_MU", &Config::REDUCTION_MU },
            { "REDUCTION_SIGMA", &Config::REDUCTION_SIGMA },
            { "DATA_BTL_PROBABILITY", &Config::DATA_BTL_PROBABILITY },
            { "BTL_P_INCOME_DRIVEN", &Config::BTL_P_INCOME_DRIVEN },
            { "BTL_P_CAPITAL_DRIVEN", &Config::BTL_P_CAPITAL_DRIVEN },
            { "BTL_INCOME_DRIVEN_CAP_GAIN_COEFF", &Config::BTL_INCOME_DRIVEN_CAP_GAIN_COEFF },
            { "BTL_CAPITAL_DRIVEN_CAP_GAIN_COEFF", &Config::BTL_CAPITAL_DRIVEN_CAP_GAIN_COEFF },
            { "BTL_MIX_DRIVEN_CAP_GAIN_COEFF", &Config::BTL_MIX_DRIVEN_CAP_GAIN_COEFF },
            { "enableBTLAlternativeReturn", &Config::enableBTLAlternativeReturn },
            { "BTL_ALTERNATIVE_RETURN", &Config::BTL_ALTERNATIVE_RETURN },
            { "DESIRED_RENT_SCALE", &Config::DESIRED_RENT_SCALE },
            { "DESIRED_RENT_EXPONENT", &Config::DESIRED_RENT_EXPONENT },
            { "TENANCY_LENGTH_MIN", &Config::TENANCY_LENGTH_MIN },
            { "TENANCY_LENGTH_MAX", &Config::TENANCY_LENGTH_MAX },
            { "DATA_INITIAL_RENT_MARKUP_DIST", &Config::DATA_INITIAL_RENT_MARKUP_DIST },
            { "P_RENT_PRICE_REDUCE", &Config::P_RENT_PRICE_REDUCE },
            { "RENT_REDUCTION_MU", &Config::RENT_REDUCTION_MU },
            { "RENT_REDUCTION_SIGMA", &Config::RENT_REDUCTION_SIGMA },
            { "DAYS_UNDER_OFFER", &Config::DAYS_UNDER_OFFER },
            { "BIDUP", &Config::BIDUP },
            { "HOUSE_PRICES_SCALE", &Config::HOUSE_PRICES_SCALE },
            { "HOUSE_PRICES_SHAPE", &Config::HOUSE_PRICES_SHAPE },
            { "RENTAL_PRICES_SCALE", &Config::RENTAL_PRICES_SCALE },
            { "RENTAL_PRICES_SHAPE", &Config::RENTAL_PRICES_SHAPE },
            { "RENT_GROSS_YIELD", &Config::RENT_GROSS_YIELD },
            { "enableBTLAmortizingMortgageMode", &Config::enableBTLAmortizingMortgageMode },
            { "MORTGAGE_DURATION_YEARS", &Config::MORTGAGE_DURATION_YEARS },
            { "BANK_AGE_LIMIT", &Config::BANK_AGE_LIMIT },
            { "BANK_INITIAL_RATE", &Config::BANK_INITIAL_RATE },
            { "BANK_INITIAL_CREDIT_SUPPLY", &Config::BANK_INITIAL_CREDIT_SUPPLY },
            { "BANK_D_INTEREST_D_DEMAND", &Config::BANK_D_INTEREST_D_DEMAND },
            { "BANK_LTV_HARD_MAX_FTB", &Config::BANK_LTV_HARD_MAX_FTB },
            { "BANK_LTV_HARD_MAX_HM", &Config::BANK_LTV_HARD_MAX_HM },
            { "BANK_LTV_HARD_MAX_BTL", &Config::BANK_LTV_HARD_MAX_BTL },
            { "BANK_LTI_HARD_MAX_FTB", &Config::BANK_LTI_HARD_MAX_FTB },
            { "BANK_LTI_HARD_MAX_HM", &Config::BANK_LTI_HARD_MAX_HM },
            { "BANK_AFFORDABILITY_HARD_MAX", &Config::BANK_AFFORDABILITY_HARD_MAX },
            { "BANK_ICR_HARD_MIN", &Config::BANK_ICR_HARD_MIN },
            { "GOVERNMENT_GENERAL_PERSONAL_ALLOWANCE", &Config::GOVERNMENT_GENERAL_PERSONAL_ALLOWANCE },
            { "GOVERNMENT_INCOME_LIMIT_FOR_PERSONAL_ALLOWANCE", &Config::GOVERNMENT_INCOME_LIMIT_FOR_PERSONAL_ALLOWANCE },
            { "GOVERNMENT_MONTHLY_INCOME_SUPPORT", &Config::GOVERNMENT_MONTHLY_INCOME_SUPPORT },
            { "DATA_TAX_RATES", &Config::DATA_TAX_RATES },
            { "DATA_NATIONAL_INSURANCE_RATES", &Config::DATA_NATIONAL_INSURANCE_RATES },
            { "PSYCHOLOGICAL_COST_OF_RENTING", &Config::PSYCHOLOGICAL_COST_OF_RENTING },
            { "SENSITIVITY_RENT_OR_PURCHASE", &Config::SENSITIVITY_RENT_OR_PURCHASE },
            { "BTL_PROBABILITY_MULTIPLIER", &Config::BTL_PROBABILITY_MULTIPLIER },
            { "BTL_CHOICE_INTENSITY", &Config::BTL_CHOICE_INTENSITY },
            { "MARKET_AVERAGE_PRICE_DECAY", &Config::MARKET_AVERAGE_PRICE_DECAY },
            { "BUY_WEIGHT_HPA", &Config::BUY_WEIGHT_HPA },
            { "DOWNPAYMENT_BANK_BALANCE_FOR_CASH_SALE", &Config::DOWNPAYMENT_BANK_BALANCE_FOR_CASH_SALE },
            { "DESIRED_RENT_MU", &Config::DESIRED_RENT_MU },
            { "DESIRED_RENT_SIGMA", &Config::DESIRED_RENT_SIGMA },
        } };

        /// Config.isOptionalBooleanField: booleans that may be absent without an error.
        bool isOptionalBooleanField(std::string_view name) {
            return name == "recordTotalDebt" || name == "recordHousingStatus" || name == "recordConsumption";
        }

        /// String.replace("\"", "").replace("'", "").
        std::string removeQuotes(const std::string& value) {
            std::string out;
            out.reserve(value.size());
            for (const char c : value) {
                if (c != '"' && c != '\'') out.push_back(c);
            }
            return out;
        }

        /// Config.setDerivedParams.
        void setDerivedParams(Config& c) {
            DerivedParams& d = c.derivedParams;
            const Constants& k = c.constants;
            // Housing market parameters
            d.HPI_RECORD_LENGTH = c.HPA_YEARS_TO_CHECK * k.MONTHS_IN_YEAR + 3;  // Plus three months in a quarter
            d.MONTHS_UNDER_OFFER = c.DAYS_UNDER_OFFER / k.DAYS_IN_MONTH;
            d.SMOOTHING_FACTOR = 1.0 - std::pow(c.CUMULATIVE_WEIGHT_BEYOND_YEAR, 1.0 / k.MONTHS_IN_YEAR);
            d.HOUSE_PRICES_MEAN = std::exp(c.HOUSE_PRICES_SCALE + c.HOUSE_PRICES_SHAPE * c.HOUSE_PRICES_SHAPE / 2.0);  // Mean of a log-normal distribution
            // Household behaviour parameters: general
            d.MONTHLY_P_SELL = 1.0 / (c.HOLD_PERIOD * k.MONTHS_IN_YEAR);
            // Household behaviour parameters: rent
            d.TENANCY_LENGTH_AVERAGE = (c.TENANCY_LENGTH_MIN + c.TENANCY_LENGTH_MAX) / 2.0;
            // Bank parameters
            d.N_PAYMENTS = c.MORTGAGE_DURATION_YEARS * k.MONTHS_IN_YEAR;
            // Construction parameters
            d.UK_HOUSES_PER_HOUSEHOLD = static_cast<double>(c.UK_DWELLINGS) / c.UK_HOUSEHOLDS;  // Target ratio of houses per household
            // House parameters (Java: Math.round, i.e. halves round up)
            d.N_QUALITIES = static_cast<std::int32_t>(
                std::floor(c.TARGET_POPULATION * d.UK_HOUSES_PER_HOUSEHOLD / (c.HOLD_PERIOD * k.MONTHS_IN_YEAR) + 0.5));
        }

    }  // namespace

    Config Config::load(const std::filesystem::path& file) {
        std::ifstream in(file, std::ios::binary);
        if (!in) throw std::runtime_error("cannot read config file '" + file.string() + "'");
        std::ostringstream text;
        text << in.rdbuf();
        return parse(text.str(), file.string());
    }

    Config Config::parse(std::string_view text, const std::string& source) {
        const Properties prop = Properties::parse(text);
        Config config;
        std::vector<std::string> problems;

        for (const auto& [key, value] : prop.entries()) {
            bool declared = false;
            for (const Field& field : kFields) declared = declared || field.name == key;
            if (!declared) problems.push_back("unknown parameter " + key);
        }

        for (const Field& field : kFields) {
            const std::string name(field.name);
            const std::string* value = prop.get(name);
            if (value == nullptr) {
                if (!isOptionalBooleanField(field.name)) problems.push_back("missing parameter " + name);
                continue;
            }
            try {
                std::visit(
                    [&](auto member) {
                        using T = std::remove_reference_t<decltype(config.*member)>;
                        if constexpr (std::is_same_v<T, bool>) {
                            if (*value != "true" && *value != "false") {
                                throw std::invalid_argument("\"" + *value + "\" is not true or false");
                            }
                            config.*member = (*value == "true");
                        }
                        else if constexpr (std::is_same_v<T, std::string>) {
                            config.*member = removeQuotes(*value);
                        }
                        else if constexpr (std::is_same_v<T, std::int32_t>) {
                            config.*member = utilities::parseInt32(*value);
                        }
                        else {
                            config.*member = utilities::parseDouble(*value);
                        }
                    },
                    field.member);
            }
            catch (const std::invalid_argument& e) {
                problems.push_back(name + ": " + e.what());
            }
        }

        if (!problems.empty()) {
            std::string message = "invalid config " + source + ":";
            for (const std::string& problem : problems) message += "\n  " + problem;
            throw std::runtime_error(message);
        }

        // Finally, compute and set values for all derived parameters
        setDerivedParams(config);
        return config;
    }

    std::vector<std::string_view> Config::fieldNames() {
        std::vector<std::string_view> names;
        names.reserve(kFields.size());
        for (const Field& field : kFields) names.push_back(field.name);
        return names;
    }

    FieldValue Config::fieldValue(std::string_view name) const {
        for (const Field& field : kFields) {
            if (field.name == name) {
                return std::visit([this](auto member) { return FieldValue(this->*member); }, field.member);
            }
        }
        const DerivedParams& d = derivedParams;
        if (name == "derived.N_QUALITIES") return d.N_QUALITIES;
        if (name == "derived.HPI_RECORD_LENGTH") return d.HPI_RECORD_LENGTH;
        if (name == "derived.MONTHS_UNDER_OFFER") return d.MONTHS_UNDER_OFFER;
        if (name == "derived.SMOOTHING_FACTOR") return d.SMOOTHING_FACTOR;
        if (name == "derived.HOUSE_PRICES_MEAN") return d.HOUSE_PRICES_MEAN;
        if (name == "derived.MONTHLY_P_SELL") return d.MONTHLY_P_SELL;
        if (name == "derived.TENANCY_LENGTH_AVERAGE") return d.TENANCY_LENGTH_AVERAGE;
        if (name == "derived.N_PAYMENTS") return d.N_PAYMENTS;
        if (name == "derived.UK_HOUSES_PER_HOUSEHOLD") return d.UK_HOUSES_PER_HOUSEHOLD;
        if (name == "constants.DAYS_IN_MONTH") return constants.DAYS_IN_MONTH;
        if (name == "constants.MONTHS_IN_YEAR") return constants.MONTHS_IN_YEAR;
        throw std::out_of_range("Config has no parameter \"" + std::string(name) + "\"");
    }

}  // namespace housing::config
