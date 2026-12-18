#pragma once

/// @file
/// Strict text-to-number conversion for config values and CSV data fields.
///
/// Leading and trailing whitespace is ignored; anything else that is not part of the number is an
/// error (std::invalid_argument naming the text), so "1,5", "abc" or "3.0" for an integer are
/// rejected instead of being read as 1, 0 or 3.

#include <cstdint>
#include <string_view>

namespace housing::utilities {

/// Text without leading and trailing ASCII whitespace.
[[nodiscard]] std::string_view trim(std::string_view text) noexcept;

/// A decimal integer with an optional sign, in the int32 range.
[[nodiscard]] std::int32_t parseInt32(std::string_view text);

/// A decimal or hexadecimal floating-point number, "inf"/"infinity" or "nan" (any case), with an
/// optional sign. Correctly rounded; values beyond the double range become +-inf or 0.
[[nodiscard]] double parseDouble(std::string_view text);

}  // namespace housing::utilities
