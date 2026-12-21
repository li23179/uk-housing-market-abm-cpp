#include "utilities/parse_number.hpp"

#include <cerrno>
#include <charconv>
#include <cstdlib>
#include <stdexcept>
#include <string>

namespace housing::utilities {
namespace {

/// The characters std::isspace accepts in the "C" locale.
constexpr bool isSpace(char c) noexcept {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

[[noreturn]] void invalid(std::string_view text, const char* what) {
    throw std::invalid_argument("\"" + std::string(text) + "\" is not " + what);
}

}  // namespace

std::string_view trim(std::string_view text) noexcept {
    while (!text.empty() && isSpace(text.front())) text.remove_prefix(1);
    while (!text.empty() && isSpace(text.back())) text.remove_suffix(1);
    return text;
}

std::int32_t parseInt32(std::string_view text) {
    std::string_view t = trim(text);
    if (!t.empty() && t.front() == '+') {  // from_chars accepts '-' only
        t.remove_prefix(1);
        if (!t.empty() && t.front() == '-') invalid(text, "an integer");
    }
    if (t.empty() || (t.front() == '-' && t.size() == 1)) invalid(text, "an integer");
    std::int32_t value = 0;
    const auto [end, ec] = std::from_chars(t.data(), t.data() + t.size(), value);
    if (ec == std::errc::result_out_of_range) invalid(text, "an integer in the int32 range");
    if (ec != std::errc() || end != t.data() + t.size()) invalid(text, "an integer");
    return value;
}

double parseDouble(std::string_view text) {
    const std::string t(trim(text));  // strtod needs a terminated string
    if (t.empty()) invalid(text, "a number");
    // strtod accepts all the formats above, rounds correctly and, with the "C" locale this program
    // never changes, always uses '.' as the decimal point.
    char* end = nullptr;
    errno = 0;
    const double value = std::strtod(t.c_str(), &end);
    if (end != t.c_str() + t.size()) invalid(text, "a number");
    // ERANGE only signals overflow to +-inf or underflow towards 0; both results are wanted here.
    return value;
}

}  // namespace housing::utilities
