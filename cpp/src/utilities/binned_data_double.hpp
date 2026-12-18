#pragma once

/// @file
/// utilities.BinnedDataDouble: BinnedData<double> read from a "{bin min, bin max, value}" CSV file.
///
/// Like Java, it keeps explicit per-bin edges only when the file really uses variable-width bins
/// (some lower edge differs by more than 1e-9 from first edge + i * first width); otherwise it
/// falls back to the first-edge-plus-width representation, ignoring the file's printed upper
/// edges, so old input files keep their historical interpretation. A file with a single record
/// keeps its explicit edges (Java's check needs two).
///
/// Differences from Java, all on inputs that break the Java model as well:
///   * a file that cannot be read throws std::runtime_error (Java prints the IOException and
///     continues with an empty object, which then fails on first use);
///   * an empty line, or a file of nothing but comment lines, throws std::runtime_error (Java
///     throws StringIndexOutOfBounds / NullPointerException);
///   * a record with fewer than three fields throws std::out_of_range, a non-number
///     std::invalid_argument (the same failures as Java, with C++ exception types).
/// Java also loses its place if a comment line is longer than BufferedReader.mark(1000) allows;
/// this reader has no such limit.

#include <filesystem>
#include <string_view>
#include <vector>

#include "utilities/binned_data.hpp"

namespace housing::utilities {

class BinnedDataDouble : public BinnedData<double> {
public:
    /// Load from a CSV file: leading lines starting with '#' are comments, then EXCEL-format CSV.
    explicit BinnedDataDouble(const std::filesystem::path& filename);

    /// No data yet: add values with add(). Uses the equal-width representation.
    BinnedDataDouble(double firstBinMin, double binWidth);

    /// Parse the text of such a file (what the file constructor does after reading it).
    [[nodiscard]] static BinnedDataDouble fromText(std::string_view text);

    [[nodiscard]] double getBinLowerEdge(std::int32_t index) const;
    [[nodiscard]] double getBinUpperEdge(std::int32_t index) const;
    /// The width of one bin; for equal-width data the same as getBinWidth().
    [[nodiscard]] double getBinWidth(std::int32_t index) const;
    [[nodiscard]] double getBinWidth() const noexcept { return BinnedData<double>::getBinWidth(); }
    [[nodiscard]] double getBinCenter(std::int32_t index) const;

    [[nodiscard]] double getSupportUpperBound() const override;
    [[nodiscard]] const double& getBinAt(double val) const override;

private:
    BinnedDataDouble() : BinnedData<double>(0.0, 0.0), hasExplicitBinEdges_(true) {}

    void preserveLegacyEqualWidthBehaviourWhenPossible();

    /// Java: binLowerEdges != null && binUpperEdges != null.
    bool hasExplicitBinEdges_;
    std::vector<double> binLowerEdges_;
    std::vector<double> binUpperEdges_;
};

}  // namespace housing::utilities
