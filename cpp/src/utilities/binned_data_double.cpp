#include "utilities/binned_data_double.hpp"

#include <cmath>
#include <fstream>
#include <sstream>
#include <stdexcept>

#include "utilities/csv.hpp"
#include "utilities/parse_number.hpp"

namespace housing::utilities {
namespace {

/// Lower edges further than this from the equal-width position mean the file has variable widths.
constexpr double kEqualWidthTolerance = 1.0e-9;

/// CSVRecord.get(i): throws when the record has no such field.
const std::string& field(const CsvRecord& record, std::size_t i) {
    if (i >= record.size()) {
        throw std::out_of_range("Index " + std::to_string(i) + " out of bounds for length " +
                                std::to_string(record.size()));
    }
    return record[i];
}

/// Where the data starts: skip the leading comment lines the way BinnedDataDouble's
/// BufferedReader loop does (lines end at "\n", "\r" or "\r\n").
std::size_t skipCommentLines(std::string_view text) {
    std::size_t pos = 0;
    while (true) {
        if (pos >= text.size()) throw std::runtime_error("binned data file has no data after its comment lines");
        std::size_t eol = pos;
        while (eol < text.size() && text[eol] != '\n' && text[eol] != '\r') ++eol;
        if (eol == pos) throw std::runtime_error("binned data file has an empty line before its data");
        if (text[pos] != '#') return pos;
        pos = eol;
        if (pos < text.size()) {
            if (text[pos] == '\r' && pos + 1 < text.size() && text[pos + 1] == '\n') ++pos;
            ++pos;
        }
    }
}

}  // namespace

BinnedDataDouble::BinnedDataDouble(const std::filesystem::path& filename) : BinnedDataDouble() {
    std::ifstream in(filename, std::ios::binary);
    if (!in) {
        throw std::runtime_error("Problem while loading data from " + filename.string() +
                                 " for creating a BinnedDataDouble object");
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    *this = fromText(buffer.str());
}

BinnedDataDouble::BinnedDataDouble(double firstBinMin, double binWidth)
    : BinnedData<double>(firstBinMin, binWidth), hasExplicitBinEdges_(false) {}

BinnedDataDouble BinnedDataDouble::fromText(std::string_view text) {
    BinnedDataDouble data;
    const std::vector<CsvRecord> records = parseExcelCsv(text.substr(skipCommentLines(text)));
    if (records.empty()) return data;

    // Use the first record to set the first bin minimum and the bin width...
    const CsvRecord& first = records.front();
    const double lowerEdge = parseDouble(field(first, 0));
    const double upperEdge = parseDouble(field(first, 1));
    data.setFirstBinMin(lowerEdge);
    data.setBinWidth(upperEdge - data.getSupportLowerBound());
    // ...before recording the explicit edges and actually adding it to the array
    data.binLowerEdges_.push_back(lowerEdge);
    data.binUpperEdges_.push_back(upperEdge);
    data.add(parseDouble(field(first, 2)));
    for (std::size_t r = 1; r < records.size(); ++r) {
        // Next records keep their own edges in case the CSV uses variable-width bins
        data.binLowerEdges_.push_back(parseDouble(field(records[r], 0)));
        data.binUpperEdges_.push_back(parseDouble(field(records[r], 1)));
        data.add(parseDouble(field(records[r], 2)));
    }
    data.preserveLegacyEqualWidthBehaviourWhenPossible();
    return data;
}

double BinnedDataDouble::getBinLowerEdge(std::int32_t index) const {
    if (hasExplicitBinEdges_) return binLowerEdges_.at(static_cast<std::size_t>(index));
    return getSupportLowerBound() + index * getBinWidth();
}

double BinnedDataDouble::getBinUpperEdge(std::int32_t index) const {
    if (hasExplicitBinEdges_) return binUpperEdges_.at(static_cast<std::size_t>(index));
    return getSupportLowerBound() + (index + 1) * getBinWidth();
}

double BinnedDataDouble::getBinWidth(std::int32_t index) const {
    return getBinUpperEdge(index) - getBinLowerEdge(index);
}

double BinnedDataDouble::getBinCenter(std::int32_t index) const {
    return (getBinLowerEdge(index) + getBinUpperEdge(index)) / 2.0;
}

double BinnedDataDouble::getSupportUpperBound() const {
    // Variable-width CSVs must use the final explicit upper edge rather than size()*firstBinWidth
    if (hasExplicitBinEdges_ && !binUpperEdges_.empty()) return binUpperEdges_.back();
    return BinnedData<double>::getSupportUpperBound();
}

const double& BinnedDataDouble::getBinAt(double val) const {
    // Equal-width data keeps the original BinnedData lookup path
    if (!hasExplicitBinEdges_) return BinnedData<double>::getBinAt(val);
    // Variable-width data is searched against explicit upper edges, out-of-support values clamped to the ends
    if (val < getSupportLowerBound()) return get(0);
    for (std::int32_t i = 0; i < size(); i++) {
        if (val < getBinUpperEdge(i)) return get(i);
    }
    return get(size() - 1);
}

void BinnedDataDouble::preserveLegacyEqualWidthBehaviourWhenPossible() {
    if (binLowerEdges_.size() < 2) return;
    const double width = getBinWidth();
    // Legacy files: lower edges advance by the first bin width (a wider final upper edge is ignored)
    for (std::size_t i = 1; i < binLowerEdges_.size(); i++) {
        const double expectedLowerEdge = getSupportLowerBound() + static_cast<double>(i) * width;
        if (std::fabs(binLowerEdges_[i] - expectedLowerEdge) > kEqualWidthTolerance) return;
    }
    hasExplicitBinEdges_ = false;
    binLowerEdges_.clear();
    binUpperEdges_.clear();
}

}  // namespace housing::utilities
