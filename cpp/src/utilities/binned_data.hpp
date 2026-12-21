#pragma once

/// @file
/// utilities.BinnedData<D>: a list of values, one per bin, plus the first bin's lower edge and a
/// common bin width.
///
/// getBinAt keeps a quirk of the Java code on purpose: it clamps values below the support to the
/// first bin and values ABOVE the upper bound to the last bin, but a value exactly equal to the
/// upper bound computes the index size() and throws std::out_of_range (Java throws
/// IndexOutOfBoundsException). The model never asks for that value; keeping Java's behaviour
/// means a change in how the model uses this class shows up as an error, not a silent shift.
/// A NaN value, or a zero bin width, also throws (Java would return the first bin).

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace housing::utilities {

template <typename D>
class BinnedData {
public:
    /// No bins yet: add values with add().
    BinnedData(double firstBinMin, double binWidth) : firstBinMin_(firstBinMin), binWidth_(binWidth) {}
    BinnedData(const BinnedData&) = default;
    BinnedData(BinnedData&&) noexcept = default;
    BinnedData& operator=(const BinnedData&) = default;
    BinnedData& operator=(BinnedData&&) noexcept = default;
    virtual ~BinnedData() = default;

    /// Lower edge of the first bin.
    [[nodiscard]] double getSupportLowerBound() const noexcept { return firstBinMin_; }
    /// Upper edge of the last bin: first edge + number of bins x width.
    [[nodiscard]] virtual double getSupportUpperBound() const {
        return firstBinMin_ + static_cast<double>(size()) * binWidth_;
    }
    /// The common bin width.
    [[nodiscard]] double getBinWidth() const noexcept { return binWidth_; }

    /// The value of the bin containing val, clamped to the first/last bin outside the support
    /// (but see the file comment for val == upper bound).
    [[nodiscard]] virtual const D& getBinAt(double val) const {
        if (val < firstBinMin_) return get(0);
        if (val > getSupportUpperBound()) return get(size() - 1);
        const double index = (val - firstBinMin_) / binWidth_;
        if (!(index >= 0.0 && index < static_cast<double>(size()))) {
            throw std::out_of_range("BinnedData::getBinAt: no bin for value " + std::to_string(val));
        }
        return get(static_cast<std::int32_t>(index));
    }

    /// Set the common bin width (the loaders set it from the first record).
    void setBinWidth(double width) noexcept { binWidth_ = width; }
    /// Set the first bin's lower edge (the loaders set it from the first record).
    void setFirstBinMin(double min) noexcept { firstBinMin_ = min; }

    // The ArrayList part of the Java class.

    /// Number of bins.
    [[nodiscard]] std::int32_t size() const noexcept { return static_cast<std::int32_t>(values_.size()); }

    /// ArrayList.get: throws std::out_of_range for an index outside [0, size()).
    [[nodiscard]] const D& get(std::int32_t index) const {
        checkIndex(index);
        return values_[static_cast<std::size_t>(index)];
    }
    /// As above, for changing the value.
    [[nodiscard]] D& get(std::int32_t index) {
        checkIndex(index);
        return values_[static_cast<std::size_t>(index)];
    }
    /// Replace a bin's value; throws std::out_of_range like get.
    void set(std::int32_t index, D value) {
        checkIndex(index);
        values_[static_cast<std::size_t>(index)] = std::move(value);
    }
    /// Append a bin.
    void add(D value) { values_.push_back(std::move(value)); }

    /// Iterate over the bins' values, first bin first.
    [[nodiscard]] auto begin() const noexcept { return values_.begin(); }
    /// End of the bins' values.
    [[nodiscard]] auto end() const noexcept { return values_.end(); }

private:
    /// Throw std::out_of_range, with Java's message, unless 0 <= index < size().
    void checkIndex(std::int32_t index) const {
        if (index < 0 || index >= size()) {
            throw std::out_of_range("Index " + std::to_string(index) + " out of bounds for length " +
                                    std::to_string(size()));
        }
    }

    double firstBinMin_;  ///< Minimum edge of the first bin
    double binWidth_;     ///< Bin width
    std::vector<D> values_;
};

}  // namespace housing::utilities
