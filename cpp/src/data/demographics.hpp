#pragma once

/// @file
/// data.Demographics: the age distribution as monthly age bands, with the expected number of
/// households in each for the target population. An object per Config (Java: static fields).

#include <cstdint>
#include <vector>

#include "config/config.hpp"
#include "utilities/binned_data_double.hpp"

namespace housing::data {

class Demographics {
public:
    /// Reads config.DATA_AGE_DISTRIBUTION and uses config.TARGET_POPULATION.
    explicit Demographics(const config::Config& config);

    /// Expected households in monthly band i (0 for the extra last band); throws std::out_of_range outside.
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
