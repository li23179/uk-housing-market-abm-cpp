#pragma once

/// @file
/// utilities.BinnedDataDouble: BinnedData<double> read from a "{bin min, bin max, value}" CSV file.
///
/// As Java, explicit bin edges are kept only if the bins really differ in width (by more than
/// 1e-9); otherwise first edge + width is used and the file's upper edges are ignored. Unreadable
/// files, empty lines and malformed records throw (Java fails later, less clearly).

#include <filesystem>
#include <string_view>
#include <vector>

#include "utilities/binned_data.hpp"

namespace housing::utilities {

/// Binned values read from a CSV file, with equal-width or (when the file needs them) explicit bin edges.
class BinnedDataDouble : public BinnedData<double> {
public:
    /// Load from a CSV file: leading lines starting with '#' are comments, then EXCEL-format CSV.
    explicit BinnedDataDouble(const std::filesystem::path& filename);

    /// No data yet: add values with add(). Uses the equal-width representation.
    BinnedDataDouble(double firstBinMin, double binWidth);

    /// Parse the text of such a file (what the file constructor does after reading it).
    [[nodiscard]] static BinnedDataDouble fromText(std::string_view text);

    /// Lower edge of a bin (explicit, or first edge + index x width).
    [[nodiscard]] double getBinLowerEdge(std::int32_t index) const;
    /// Upper edge of a bin (explicit, or first edge + (index + 1) x width).
    [[nodiscard]] double getBinUpperEdge(std::int32_t index) const;
    /// The width of one bin; for equal-width data the same as getBinWidth().
    [[nodiscard]] double getBinWidth(std::int32_t index) const;
    /// The first bin's width (BinnedData's common width).
    [[nodiscard]] double getBinWidth() const noexcept { return BinnedData<double>::getBinWidth(); }
    /// Midpoint of a bin.
    [[nodiscard]] double getBinCenter(std::int32_t index) const;

    /// Upper edge of the last bin (explicit, if the file has variable-width bins).
    [[nodiscard]] double getSupportUpperBound() const override;
    /// The value of the bin containing val (explicit edges if any); clamped like BinnedData::getBinAt.
    [[nodiscard]] const double& getBinAt(double val) const override;

private:
    /// Empty, with explicit edges, for fromText to fill.
    BinnedDataDouble() : BinnedData<double>(0.0, 0.0), hasExplicitBinEdges_(true) {}

    /// Drop the explicit edges when they are equal width (within 1e-9), as Java does for old files.
    void preserveLegacyEqualWidthBehaviourWhenPossible();

    /// Java: binLowerEdges != null && binUpperEdges != null.
    bool hasExplicitBinEdges_;
    std::vector<double> binLowerEdges_;
    std::vector<double> binUpperEdges_;
};

}  // namespace housing::utilities
