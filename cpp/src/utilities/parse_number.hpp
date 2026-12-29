#pragma once

/// @file
/// Strict text-to-number conversion for config values and CSV fields: surrounding whitespace is
/// ignored, anything else that is not part of the number throws std::invalid_argument.

#include <cstdint>
#include <string_view>

namespace housing::utilities {

/// Text without leading and trailing ASCII whitespace.
[[nodiscard]] std::string_view trim(std::string_view text) noexcept;

/// A decimal integer with an optional sign, in the int32 range.
[[nodiscard]] std::int32_t parseInt32(std::string_view text);

/// A decimal or hex floating-point number, inf or nan, correctly rounded (overflow to +-inf or 0).
[[nodiscard]] double parseDouble(std::string_view text);

}  // namespace housing::utilities
