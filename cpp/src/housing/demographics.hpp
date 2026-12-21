#pragma once

/// @file
/// housing.Demographics: births and deaths. Each month every household ages, and each monthly age
/// band is brought towards its expected number of households (data::Demographics): missing
/// households are born with a random age inside the band, surplus ones die with the probability
/// that removes the surplus on average, leaving their wealth to a random household.
///
/// It creates the run's households, so it keeps the household id counter (first id 1, as Java's
/// ++id_pool).

#include <cstdint>
#include <vector>

#include "data/demographics.hpp"
#include "housing/environment.hpp"

namespace housing {

/// Births and deaths of a run's households.
class Demographics {
public:
    /// Births and deaths for `households`, towards the expected households per age band in `data`.
    Demographics(Environment& env, const data::Demographics& data, Population& households);

    /// One month: age everyone, then births and deaths.
    void step();

private:
    /// Age every household a month and count the households in each age band.
    void updateHouseholdsPerAgeBand();
    /// Expected minus actual households per band: positive means births, negative deaths.
    void updateBirthsAndDeaths();
    /// Create the missing households, each with a uniform random age inside its band.
    void implementBirths();
    /// Per band, the death probability that removes the surplus on average (1 past the last band).
    void updateDeathProbabilities();
    /// Each household dies with its band's probability and leaves everything to a random survivor.
    void implementDeaths();
    /// The age band of an age; throws std::out_of_range past the extra last band.
    [[nodiscard]] std::size_t ageBand(double age) const;

    Environment* env_;
    const data::Demographics* data_;
    Population* households_;
    double firstBinMin_;
    double binWidth_;
    std::vector<std::int32_t> householdsPerAgeBand_;
    /// Positive: births to implement; negative: deaths.
    std::vector<std::int32_t> birthsAndDeaths_;
    std::vector<double> deathProbabilities_;
    std::int32_t lastHouseholdId_ = 0;
};

}  // namespace housing
