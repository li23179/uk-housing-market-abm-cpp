#include "support/reference_data.hpp"

#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace housing::test {
namespace {

std::uint64_t parseHex(std::string_view hex) {
    std::uint64_t v = 0;
    const auto [end, ec] = std::from_chars(hex.data(), hex.data() + hex.size(), v, 16);
    if (ec != std::errc() || end != hex.data() + hex.size()) {
        throw std::runtime_error("bad hex in reference data: '" + std::string(hex) + "'");
    }
    return v;
}

}  // namespace

std::filesystem::path referenceDir() { return HOUSING_JAVA_REFERENCE_DIR; }

std::filesystem::path repoRoot() { return HOUSING_REPO_ROOT; }

std::vector<ReferenceRow> readReference(const std::string& relativePath) {
    const std::filesystem::path file = referenceDir() / relativePath;
    std::ifstream in(file);
    if (!in) throw std::runtime_error("missing reference dump " + file.string() + " (re-run CMake configure)");
    std::vector<ReferenceRow> rows;
    std::string line;
    std::getline(in, line);
    if (line != "case,index,type,bits,value") throw std::runtime_error("unexpected header in " + file.string());
    while (std::getline(in, line)) {
        // case may contain commas: the last four commas delimit the other columns
        std::size_t cut[4];
        std::size_t pos = line.size();
        for (int k = 3; k >= 0; --k) {
            pos = line.rfind(',', pos - 1);
            if (pos == std::string::npos || pos == 0) throw std::runtime_error("malformed row in " + file.string() + ": " + line);
            cut[k] = pos;
        }
        ReferenceRow row;
        row.caseName = line.substr(0, cut[0]);
        row.index = std::stoi(line.substr(cut[0] + 1, cut[1] - cut[0] - 1));
        row.type = line.substr(cut[1] + 1, cut[2] - cut[1] - 1);
        row.bits = line.substr(cut[2] + 1, cut[3] - cut[2] - 1);
        row.value = line.substr(cut[3] + 1);
        rows.push_back(std::move(row));
    }
    if (rows.empty()) throw std::runtime_error("reference dump " + file.string() + " has no rows");
    return rows;
}

std::map<std::string, std::string> parseCase(std::string_view caseName) {
    std::map<std::string, std::string> parts;
    std::size_t start = 0;
    while (start <= caseName.size()) {
        std::size_t end = caseName.find(';', start);
        if (end == std::string_view::npos) end = caseName.size();
        const std::string_view item = caseName.substr(start, end - start);
        const std::size_t eq = item.find('=');
        if (eq == std::string_view::npos) throw std::runtime_error("bad case part '" + std::string(item) + "'");
        parts.emplace(std::string(item.substr(0, eq)), std::string(item.substr(eq + 1)));
        start = end + 1;
    }
    return parts;
}

std::string field(const std::map<std::string, std::string>& parts, const std::string& key) {
    const auto it = parts.find(key);
    if (it == parts.end()) throw std::runtime_error("case has no '" + key + "'");
    return it->second;
}

double doubleFromBits(std::string_view hex) { return std::bit_cast<double>(parseHex(hex)); }

std::int32_t intFromBits(std::string_view hex) {
    return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(parseHex(hex)));
}

std::string bitsHex(double value) {
    char buffer[17];
    std::snprintf(buffer, sizeof buffer, "%016llx",
                  static_cast<unsigned long long>(std::bit_cast<std::uint64_t>(value)));
    return buffer;
}

bool sameDouble(double expected, double actual) {
    if (std::isnan(expected) || std::isnan(actual)) return std::isnan(expected) && std::isnan(actual);
    return std::bit_cast<std::uint64_t>(expected) == std::bit_cast<std::uint64_t>(actual);
}

void MismatchLog::check(const ReferenceRow& row, bool ok, const std::string& actual) {
    ++checked_;
    if (ok) return;
    ++failures_;
    if (reported_.size() < kMaxReported) {
        reported_.push_back(row.caseName + " [" + std::to_string(row.index) + "]: Java " + row.type + " " + row.bits +
                            " (" + row.value + "), C++ " + actual);
    }
}

void MismatchLog::checkDouble(const ReferenceRow& row, double actual) {
    if (row.type != "double") throw std::runtime_error("row is not a double: " + row.caseName);
    std::ostringstream text;
    text.precision(17);
    text << bitsHex(actual) << " (" << actual << ")";
    check(row, sameDouble(doubleFromBits(row.bits), actual), text.str());
}

void MismatchLog::checkInt(const ReferenceRow& row, std::int64_t actual) {
    if (row.type != "int") throw std::runtime_error("row is not an int: " + row.caseName);
    check(row, intFromBits(row.bits) == actual, std::to_string(actual));
}

void MismatchLog::checkClose(const ReferenceRow& row, double actual, double relative, double absolute) {
    if (row.type != "double") throw std::runtime_error("row is not a double: " + row.caseName);
    const double expected = doubleFromBits(row.bits);
    const bool ok = sameDouble(expected, actual) ||
                    std::fabs(expected - actual) <= std::max(absolute, relative * std::fabs(expected));
    std::ostringstream text;
    text.precision(17);
    text << actual;
    check(row, ok, text.str());
}

std::string MismatchLog::summary() const {
    std::ostringstream out;
    out << failures_ << " of " << checked_ << " values differ from Java";
    for (const std::string& r : reported_) out << "\n  " << r;
    if (failures_ > reported_.size()) out << "\n  ...";
    return out.str();
}

}  // namespace housing::test
