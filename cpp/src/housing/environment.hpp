#pragma once

/// @file
/// What one simulation run shares with its agents. Java keeps all of this in static fields of
/// Model (Model.config, Model.prng, Model.bank, Model.housingMarketStats, ...) and in static
/// fields of HouseholdBehaviour; here each run owns these objects and hands its agents an
/// Environment, so runs never share state and can run on separate threads.

#include <cstdint>
#include <memory>
#include <random>
#include <vector>

#include <boost/math/distributions/lognormal.hpp>

#include "config/config.hpp"
#include "data/employment_income.hpp"
#include "data/wealth.hpp"
#include "housing/market_interfaces.hpp"
#include "utilities/binned_data_double.hpp"
#include "utilities/pdf.hpp"

namespace housing {

class Bank;
class CentralBank;
class Government;
class Household;

/// The households of a run, in the order Java's Model.households keeps them.
using Population = std::vector<std::unique_ptr<Household>>;

/// Read-only input data the agents use, built once from a config. Nothing in it changes during a
/// run, so runs with the same config may share one.
struct AgentData {
    /// Read the files the config names and set up the distributions.
    explicit AgentData(const config::Config& config);

    data::EmploymentIncome employmentIncome;  ///< income given age and percentile
    data::Wealth wealth;                      ///< desired bank balance given income
    /// Probability of being a buy-to-let investor, by income percentile.
    utilities::BinnedDataDouble btlProbability;
    /// Initial mark-up of sale and rent prices over the average for the quality.
    utilities::Pdf saleMarkUp;
    utilities::Pdf rentMarkUp;
    /// Down payments of owner-occupiers and (if enabled) buy-to-let investors, scaled by the HPI.
    boost::math::lognormal downpaymentOO;
    boost::math::lognormal downpaymentBTL;
};

/// References to the objects of one run that agents use.
struct Environment {
    const config::Config& config;                      ///< the run's settings
    const AgentData& data;                             ///< input distributions
    std::mt19937_64& rng;                              ///< the run's only random number generator
    const Government& government;                      ///< tax and national insurance
    const CentralBank& centralBank;                    ///< policy limits
    Bank& bank;                                        ///< the mortgage lender
    HousingMarketPort& saleMarket;                     ///< where houses are bought and sold
    HousingMarketPort& rentalMarket;                   ///< where houses are let
    const HousingMarketStatsView& housingMarketStats;  ///< sale prices, HPI and its growth
    const RentalMarketStatsView& rentalMarketStats;    ///< rents, yields and occupancy
    HouseholdStatsSink& householdStats;                ///< where households report cash flows
    /// The current month (Java: Model.getTime()).
    const std::int32_t& time;
};

}  // namespace housing
