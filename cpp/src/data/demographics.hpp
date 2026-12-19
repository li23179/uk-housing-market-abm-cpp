#pragma once

/// @file
/// data.Demographics: the age distribution of household representative persons, turned into
/// monthly age bands and an expected number of households per band for the target population.
///
/// Java keeps this in static fields filled when the class is first used; here it is an object
/// built from a Config, so several runs (or threads) can each hold their own.

#include <cstdint>
#include <vector>

#include "config/config.hpp"
#include "utilities/binned_data_double.hpp"

namespace housing::data {

class Demographics {
public:
    /// Reads config.DATA_AGE_DISTRIBUTION and uses config.TARGET_POPULATION.
    explicit Demographics(const config::Config& config);

    /// Expected households in monthly age band i; the band after the last one holds 0 by
    /// definition. Throws std::out_of_range outside [0, getMonthlyAgeDistributionSize()].
    [[nodiscard]] std::int32_t getExpectedHouseholdsForAgeBand(std::int32_t i) const;
    [[nodiscard]] double getMonthlyAgeDistributionMinimum() const noexcept;
    [[nodiscard]] double getMonthlyAgeDistributionBinWidth() const noexcept;
    [[nodiscard]] std::int32_t getMonthlyAgeDistributionSize() const noexcept;

    /// Probability density per monthly age band (sums to 1 when multiplied by the bin width).
    [[nodiscard]] const utilities::BinnedDataDouble& monthlyAgeDistribution() const noexcept {
        return monthlyAgeDistribution_;
    }

private:
    utilities::BinnedDataDouble monthlyAgeDistribution_;
    std::vector<std::int32_t> expectedHouseholdsPerAgeBand_;
};

}  // namespace housing::data
