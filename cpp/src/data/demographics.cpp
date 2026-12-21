#include "data/demographics.hpp"

#include <cmath>
#include <stdexcept>
#include <string>

namespace housing::data {
namespace {

using utilities::BinnedDataDouble;

/// For each value of shortEdges, the number of longEdges values it is not below: 0 for values
/// below the first, longEdges.size() for values beyond the last. Both are ascending.
std::vector<std::size_t> computeWhichBin(const std::vector<double>& shortEdges, const std::vector<double>& longEdges) {
    std::vector<std::size_t> whichBin(shortEdges.size());
    std::size_t i = 0;
    std::size_t j = 0;
    for (const double threshold : longEdges) {
        while (j < shortEdges.size() && shortEdges[j] < threshold) {
            whichBin[j] = i;
            j++;
        }
        i++;
    }
    // Short centers beyond the maximum long center receive longEdges.size() as bin number
    while (j < shortEdges.size()) {
        whichBin[j] = i;
        j++;
    }
    return whichBin;
}

struct Lines {
    std::vector<double> slopes;
    std::vector<double> intercepts;
};

/// Slope and intercept of the straight line through every two consecutive points of the original
/// distribution, with the first and last lines extended to the edges.
Lines computeSlopesAndIntercepts(const std::vector<double>& binCenters, const BinnedDataDouble& ageDistribution) {
    Lines lines{std::vector<double>(binCenters.size() + 1, 0.0), std::vector<double>(binCenters.size() + 1, 0.0)};
    for (std::size_t i = 1; i < binCenters.size(); i++) {
        lines.slopes[i] = (ageDistribution.getBinAt(binCenters[i]) - ageDistribution.getBinAt(binCenters[i - 1])) /
                          (binCenters[i] - binCenters[i - 1]);
        lines.intercepts[i] = ageDistribution.getBinAt(binCenters[i]) - lines.slopes[i] * binCenters[i];
    }
    lines.slopes[0] = lines.slopes[1];
    lines.intercepts[0] = lines.intercepts[1];
    lines.slopes[lines.slopes.size() - 1] = lines.slopes[lines.slopes.size() - 2];
    lines.intercepts[lines.intercepts.size() - 1] = lines.intercepts[lines.intercepts.size() - 2];
    return lines;
}

/// The age distribution with one bin per month, interpolating linearly between the original bin
/// centres, negative densities set to 0, then renormalised.
BinnedDataDouble transformAgeDistributionToMonthly(const BinnedDataDouble& ageDistribution, std::int32_t monthsInYear) {
    BinnedDataDouble monthly(ageDistribution.getSupportLowerBound(), 1.0 / monthsInYear);
    // Java: (int) casts, truncating towards zero
    const auto minAge = static_cast<std::int32_t>(ageDistribution.getSupportLowerBound());
    const auto maxAge = static_cast<std::int32_t>(ageDistribution.getSupportUpperBound());

    std::vector<double> binCenters(static_cast<std::size_t>(ageDistribution.size()));
    for (std::int32_t i = 0; i < ageDistribution.size(); i++) {
        binCenters[static_cast<std::size_t>(i)] = ageDistribution.getBinCenter(i);
    }

    const std::int32_t nMonths = (maxAge - minAge) * monthsInYear;
    std::vector<double> monthlyBinCenters(static_cast<std::size_t>(nMonths < 0 ? 0 : nMonths));
    for (std::int32_t i = 0; i < nMonths; i++) {
        monthlyBinCenters[static_cast<std::size_t>(i)] =
            minAge + monthly.getBinWidth() / 2.0 + i * monthly.getBinWidth();
    }

    const std::vector<std::size_t> whichBin = computeWhichBin(monthlyBinCenters, binCenters);
    const Lines lines = computeSlopesAndIntercepts(binCenters, ageDistribution);

    for (std::size_t i = 0; i < monthlyBinCenters.size(); i++) {
        const double density = lines.slopes[whichBin[i]] * monthlyBinCenters[i] + lines.intercepts[whichBin[i]];
        monthly.add(density > 0.0 ? density : 0.0);
    }

    // Re-normalise so that the densities times the monthly bin width add up to 1
    double factor = 0.0;
    for (const double density : monthly) factor += density;
    factor *= monthly.getBinWidth();
    for (std::int32_t i = 0; i < monthly.size(); i++) monthly.set(i, monthly.get(i) / factor);
    return monthly;
}

/// Expected households per monthly age band: target population x density x bin width, rounded;
/// plus a last band, past the data, that expects none (its households all die).
std::vector<std::int32_t> computeExpectedHouseholdsPerAgeBand(const BinnedDataDouble& ageDistribution,
                                                              std::int32_t targetPopulation) {
    std::vector<std::int32_t> expected(static_cast<std::size_t>(ageDistribution.size()) + 1, 0);
    for (std::int32_t i = 0; i < ageDistribution.size(); i++) {
        expected[static_cast<std::size_t>(i)] = static_cast<std::int32_t>(
            std::llround(targetPopulation * ageDistribution.get(i) * ageDistribution.getBinWidth(i)));
    }
    return expected;  // the last band stays 0
}

}  // namespace

Demographics::Demographics(const config::Config& config)
    : monthlyAgeDistribution_(transformAgeDistributionToMonthly(BinnedDataDouble(config.DATA_AGE_DISTRIBUTION),
                                                                config.constants.MONTHS_IN_YEAR)),
      expectedHouseholdsPerAgeBand_(
          computeExpectedHouseholdsPerAgeBand(monthlyAgeDistribution_, config.TARGET_POPULATION)) {}

std::int32_t Demographics::getExpectedHouseholdsForAgeBand(std::int32_t i) const {
    if (i < 0 || static_cast<std::size_t>(i) >= expectedHouseholdsPerAgeBand_.size()) {
        throw std::out_of_range("Demographics: no age band " + std::to_string(i));
    }
    return expectedHouseholdsPerAgeBand_[static_cast<std::size_t>(i)];
}

double Demographics::getMonthlyAgeDistributionMinimum() const noexcept {
    return monthlyAgeDistribution_.getSupportLowerBound();
}

double Demographics::getMonthlyAgeDistributionBinWidth() const noexcept { return monthlyAgeDistribution_.getBinWidth(); }

std::int32_t Demographics::getMonthlyAgeDistributionSize() const noexcept { return monthlyAgeDistribution_.size(); }

}  // namespace housing::data
