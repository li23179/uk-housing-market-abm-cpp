#include "collectors/output_format.hpp"

#include <charconv>
#include <cmath>
#include <cstdlib>
#include <stdexcept>
#include <system_error>

namespace housing::collectors {

namespace {

/// The decimal Java's Double.toString gives for |x| (x finite, not zero): the shortest that
/// identifies it, with at least two digits. Its significant digits and the position of the
/// decimal point, so that |x| = 0.d1d2d3... * 10^point.
struct Decimal {
    std::string digits;
    int point = 0;
};

/// The Decimal of a finite, non-zero x, from std::to_chars's shortest round-trip form.
Decimal shortestDecimal(double x) {
    char buffer[64];
    auto result = std::to_chars(buffer, buffer + sizeof(buffer), std::fabs(x), std::chars_format::scientific);
    if (result.ec != std::errc()) throw std::logic_error("formatFixed: to_chars failed");
    // Java's Double.toString gives at least two significant digits: when one is enough, the
    // two-digit decimal nearest the double (d.0 for a normal number; 4.9e-324 for the smallest)
    if (std::string_view(buffer, static_cast<std::size_t>(result.ptr - buffer)).find('.') == std::string_view::npos) {
        result = std::to_chars(buffer, buffer + sizeof(buffer), std::fabs(x), std::chars_format::scientific, 1);
        if (result.ec != std::errc()) throw std::logic_error("formatFixed: to_chars failed");
    }
    // d.ddddde[+-]XX
    const std::string_view text(buffer, static_cast<std::size_t>(result.ptr - buffer));
    const std::size_t e = text.find('e');
    Decimal d;
    for (const char c : text.substr(0, e)) {
        if (c != '.') d.digits += c;
    }
    int exponent = 0;
    std::string_view exponentText = text.substr(e + 1);
    if (!exponentText.empty() && exponentText.front() == '+') exponentText.remove_prefix(1);
    std::from_chars(exponentText.data(), exponentText.data() + exponentText.size(), exponent);
    d.point = exponent + 1;
    return d;
}

/// Keep the first n digits, rounding half up on the next one (Java's RoundingMode.HALF_UP). A carry
/// out of the first digit adds a digit in front and moves the point. n may be 0 or negative, in
/// which case all digits go and the result is 0 or, if rounding up at the first digit, 1.
void roundHalfUp(Decimal& d, int n) {
    if (n >= static_cast<int>(d.digits.size())) return;
    const bool up = n >= 0 && d.digits[static_cast<std::size_t>(n)] >= '5';
    if (n <= 0) {
        // Rounding position at or before the first digit
        if (up) {
            d.digits = "1";
            d.point += 1 - n;  // the 1 sits at the rounding position
        } else {
            d.digits.clear();
        }
        return;
    }
    d.digits.resize(static_cast<std::size_t>(n));
    if (!up) return;
    int i = n - 1;
    while (i >= 0 && d.digits[static_cast<std::size_t>(i)] == '9') {
        d.digits[static_cast<std::size_t>(i)] = '0';
        --i;
    }
    if (i >= 0) {
        ++d.digits[static_cast<std::size_t>(i)];
    } else {
        d.digits.insert(d.digits.begin(), '1');
        ++d.point;
    }
}

/// NaN and infinities as Java writes them, or empty for a finite number.
std::string nonFinite(double x) {
    if (std::isnan(x)) return "NaN";
    if (std::isinf(x)) return x > 0 ? "Infinity" : "-Infinity";
    return {};
}

/// The i-th significant digit, '0' outside the digits held (so rounding can read past the end).
char digitAt(const Decimal& d, int i) {
    return i >= 0 && i < static_cast<int>(d.digits.size()) ? d.digits[static_cast<std::size_t>(i)] : '0';
}

}  // namespace

std::string formatFixed(double x, int decimals) {
    if (std::string special = nonFinite(x); !special.empty()) return special;
    std::string out = std::signbit(x) ? "-" : "";
    Decimal d;
    if (x != 0.0) {
        d = shortestDecimal(x);
        roundHalfUp(d, d.point + decimals);
    }
    if (d.digits.empty()) d.point = 0;
    // Integer part: digits before the point, at least one
    if (d.point <= 0) {
        out += '0';
    } else {
        for (int i = 0; i < d.point; ++i) out += digitAt(d, i);
    }
    if (decimals > 0) {
        out += '.';
        for (int i = d.point; i < d.point + decimals; ++i) out += digitAt(d, i);
    }
    return out;
}

std::string formatScientific(double x, int decimals) {
    if (std::string special = nonFinite(x); !special.empty()) return special;
    std::string out = std::signbit(x) ? "-" : "";
    Decimal d;
    int exponent = 0;
    if (x != 0.0) {
        d = shortestDecimal(x);
        roundHalfUp(d, decimals + 1);
        exponent = d.point - 1;
    }
    out += digitAt(d, 0);
    if (decimals > 0) {
        out += '.';
        for (int i = 1; i <= decimals; ++i) out += digitAt(d, i);
    }
    out += exponent < 0 ? "e-" : "e+";
    const int magnitude = std::abs(exponent);
    if (magnitude < 10) out += '0';
    out += std::to_string(magnitude);
    return out;
}

void FieldWriter::separate() {
    if (!first_) line_ += "; ";
    first_ = false;
}

FieldWriter& FieldWriter::integer(std::int64_t value) {
    separate();
    line_ += std::to_string(value);
    return *this;
}

FieldWriter& FieldWriter::fixed(double value, int decimals) {
    separate();
    line_ += formatFixed(value, decimals);
    return *this;
}

FieldWriter& FieldWriter::scientific(double value, int decimals) {
    separate();
    line_ += formatScientific(value, decimals);
    return *this;
}

FieldWriter& FieldWriter::boolean(bool value) {
    separate();
    line_ += formatBool(value);
    return *this;
}

FieldWriter& FieldWriter::text(std::string_view value) {
    separate();
    line_ += value;
    return *this;
}

}  // namespace housing::collectors
