#pragma once

/// @file
/// Reader for the .properties format (Java's Properties.load rules): key and value split at the
/// first '=', ':' or whitespace; '#' and '!' lines are comments; a trailing backslash continues a
/// line; the last of repeated keys wins. Values are trimmed (Java keeps trailing spaces).

#include <filesystem>
#include <map>
#include <string>
#include <string_view>

namespace housing::config {

class Properties {
public:
    /// Parse a .properties text; throws std::invalid_argument for a malformed \uXXXX escape.
    static Properties parse(std::string_view text);

    /// Read and parse a file. Throws std::runtime_error if it cannot be read.
    static Properties load(const std::filesystem::path& file);

    /// The value for key, or nullptr when the key is absent.
    [[nodiscard]] const std::string* get(const std::string& key) const;

    /// All keys and values, sorted by key.
    [[nodiscard]] const std::map<std::string, std::string>& entries() const noexcept { return entries_; }

private:
    std::map<std::string, std::string> entries_;
};

}  // namespace housing::config
