#pragma once

/// @file
/// Numbers written the way the Java model writes its output files, so the C++ files are identical
/// in format: java.util.Formatter with Locale.ROOT, for the conversions the collectors use.
///
/// std::format differs from Java in two ways, so it is not used for doubles:
///   * Java rounds Double.toString's decimal (the shortest that identifies the double, with at
///     least two digits) half up; std::format rounds the exact binary value. So String.format("%.2f", 1.005) is
///     "1.01" (the double is 1.00499999999999989...) where std::format gives "1.00".
///   * Java writes NaN, Infinity and -Infinity; std::format writes nan, inf and -inf.
/// Here that decimal comes from std::to_chars and is rounded half up as Java does.

#include <cstdint>
#include <string>
#include <string_view>

namespace housing::collectors {

/// Java's "%.<decimals>f".
[[nodiscard]] std::string formatFixed(double x, int decimals);

/// Java's "%.<decimals>e": one digit before the point, and an exponent of at least two digits.
[[nodiscard]] std::string formatScientific(double x, int decimals);

/// Java's "%b" of a boolean.
[[nodiscard]] constexpr std::string_view formatBool(bool b) noexcept { return b ? "true" : "false"; }

/// A line of values separated by "; ", as the Java format strings write them.
class FieldWriter {
public:
    // Each appends one field, after a "; " separator unless it is the first, and returns *this.

    /// An integer, as Java's "%d".
    FieldWriter& integer(std::int64_t value);
    /// A double, as Java's "%.<decimals>f".
    FieldWriter& fixed(double value, int decimals);
    /// A double, as Java's "%.<decimals>e".
    FieldWriter& scientific(double value, int decimals);
    /// "true" or "false".
    FieldWriter& boolean(bool value);
    /// Text written as it is (Java's literal parts of a format string).
    FieldWriter& text(std::string_view value);

    /// The line so far.
    [[nodiscard]] const std::string& str() const noexcept { return line_; }

private:
    /// Write "; " before every field but the first.
    void separate();

    std::string line_;
    bool first_ = true;
};

}  // namespace housing::collectors
