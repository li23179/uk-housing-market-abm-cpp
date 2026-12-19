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

class Demographics {
public:
    Demographics(Environment& env, const data::Demographics& data, Population& households);

    /// One month: age everyone, then births and deaths.
    void step();

    /// Households created so far.
    [[nodiscard]] std::int32_t getNHouseholdsCreated() const noexcept { return lastHouseholdId_; }

private:
    void updateHouseholdsPerAgeBand();
    void updateBirthsAndDeaths();
    void implementBirths();
    void updateDeathProbabilities();
    void implementDeaths();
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
