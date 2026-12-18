#pragma once

// Access to the Java reference dumps (tests/fixtures/java-reference.tar.xz, extracted by CMake
// into the build tree) and helpers to compare C++ results with them, exactly or to a tolerance.
//
// Every dump file is CSV with the columns case,index,type,bits,value, where:
//   case   identifies the inputs, e.g. "config=<path>;field=SEED" or
//          "seed=1;op=add;price=<bits>;yield=<bits>"; it may itself contain commas, so rows are
//          split from the right;
//   type   int, double, boolean, string or throws;
//   bits   the exact result: hex two's complement for int, hex raw IEEE bits for double;
//   value  Java's toString of the result, for humans only (never compared).

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace housing::test {

struct ReferenceRow {
    std::string caseName;
    int index = 0;
    std::string type;
    std::string bits;
    std::string value;
};

/// Directory the fixture archive was extracted to.
[[nodiscard]] std::filesystem::path referenceDir();

/// The repository root (the Java dumps name config and data files relative to it).
[[nodiscard]] std::filesystem::path repoRoot();

/// All rows of a dump file, e.g. readReference("config/config_values.csv"). Throws if the file is
/// missing or a row is malformed, so a broken fixture fails loudly instead of testing nothing.
[[nodiscard]] std::vector<ReferenceRow> readReference(const std::string& relativePath);

/// Split "a=1;b=x;c=2" into {a:1, b:x, c:2}.
[[nodiscard]] std::map<std::string, std::string> parseCase(std::string_view caseName);

/// The value of `key` in a parsed case; throws if the case has no such part.
[[nodiscard]] std::string field(const std::map<std::string, std::string>& parts, const std::string& key);

[[nodiscard]] double doubleFromBits(std::string_view hex);
[[nodiscard]] std::int32_t intFromBits(std::string_view hex);
[[nodiscard]] std::string bitsHex(double value);

/// Bit-exact equality, except that any NaN equals any NaN: NaN payload bits differ between CPUs
/// (x86 produces a negative default NaN, ARM a positive one) and Java code never looks at them.
[[nodiscard]] bool sameDouble(double expected, double actual);

/// Collects mismatches so a test reports how many rows failed and the first few in full, rather
/// than stopping at the first or flooding the output.
class MismatchLog {
public:
    void check(const ReferenceRow& row, bool ok, const std::string& actual);
    void checkDouble(const ReferenceRow& row, double actual);
    void checkInt(const ReferenceRow& row, std::int64_t actual);
    /// Equal to within a relative tolerance (and an absolute one near zero), for results that
    /// depend on floating-point evaluation order or the maths library.
    void checkClose(const ReferenceRow& row, double actual, double relative, double absolute = 0.0);

    [[nodiscard]] std::size_t checked() const noexcept { return checked_; }
    [[nodiscard]] std::size_t failures() const noexcept { return failures_; }
    /// Text for the test report: the count and the first mismatches.
    [[nodiscard]] std::string summary() const;

private:
    static constexpr std::size_t kMaxReported = 10;
    std::size_t checked_ = 0;
    std::size_t failures_ = 0;
    std::vector<std::string> reported_;
};

}  // namespace housing::test
