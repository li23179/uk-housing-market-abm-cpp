#pragma once

/// @file
/// utilities.Pdf: a 1-dimensional probability density, sampled through a pre-computed inverse CDF.
///
/// The inverse CDF is built as in Java (initInverseCDF: a fixed-step integration of the density,
/// 262144 steps, recording where the cumulative probability crosses each of nSamples equally
/// spaced levels), so it agrees with Java's to rounding error.
///
/// A Pdf built from binned data divides each bin's value by getBinWidth(), the FIRST bin's width,
/// and places start/end with that width too, even for variable-width data. That is what the Java
/// code does; it is kept so results match.

#include <cstdint>
#include <functional>
#include <vector>

#include "utilities/binned_data_double.hpp"

namespace housing::utilities {

/// A probability density with a pre-computed inverse CDF for sampling.
class Pdf {
public:
    static constexpr std::int32_t kDefaultCdfSamples = 100000;  ///< DEFAULT_CDF_SAMPLES
    static constexpr std::int32_t kIntegrationSteps = 262144;    ///< INTEGRATION_STEPS in initInverseCDF

    /// Read binned data from a CSV file (see BinnedDataDouble).
    explicit Pdf(const std::filesystem::path& filename, std::int32_t nSamples = kDefaultCdfSamples);

    /// From binned data. Throws std::logic_error if every bin is zero (Java: IllegalStateException).
    explicit Pdf(const BinnedDataDouble& data, std::int32_t nSamples = kDefaultCdfSamples);

    /// From a density defined on [start, end).
    Pdf(double start, double end, std::function<double(double)> pdf, std::int32_t nSamples = kDefaultCdfSamples);

    /// Lowest x with a non-zero density.
    [[nodiscard]] double getSupportLowerBound() const noexcept { return start; }
    /// Highest x with a non-zero density.
    [[nodiscard]] double getSupportUpperBound() const noexcept { return end; }

    /// The probability density P(x); 0 outside [start, end).
    [[nodiscard]] double density(double x) const;

    /// Linear interpolation in the pre-computed inverse CDF. Throws std::invalid_argument unless
    /// 0 <= p < 1 (Java: IllegalArgumentException).
    [[nodiscard]] double inverseCumulativeProbability(double p) const;

    double start = 0.0;  ///< lowest value of x that has a non-zero probability
    double end = 0.0;    ///< highest value of x that has a non-zero probability

private:
    /// Density = bin value / first bin width, on [first edge, last edge), then initInverseCDF.
    void setPdfFromBinnedData(const BinnedDataDouble& data, std::int32_t nSamples);
    /// Integrate the density and record the x at each of nSamples equally spaced CDF levels.
    void initInverseCDF();

    std::function<double(double)> pdf_;  ///< function that gives the pdf
    std::vector<double> inverseCDF_;     ///< equi-spaced points on the inverse CDF including 0 and 1
    std::int32_t nSamples_ = 0;            ///< number of sample points on the CDF
};

}  // namespace housing::utilities
