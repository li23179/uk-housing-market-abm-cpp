#pragma once

/// @file
/// Reader for the .properties format the config files are written in (the format Java's
/// Properties.load reads, implemented here from its documented rules):
///   * a key ends at the first unescaped '=', ':' or whitespace; "KEY:1", "KEY 1" and "KEY = 1"
///     all mean the same;
///   * whitespace around the separator is skipped; the rest of the line is the value;
///   * lines whose first non-blank character is '#' or '!' are comments; blank lines are ignored;
///   * a line ending in an odd number of backslashes continues on the next line, whose leading
///     whitespace is skipped;
///   * \t \n \r \f and \uXXXX are escapes; a backslash before any other character stands for it;
///   * a key that appears twice keeps its last value.
/// Unlike Java, trailing whitespace is not kept in values here: Config trims values anyway.

#include <filesystem>
#include <map>
#include <string>
#include <string_view>

namespace housing::config {

class Properties {
public:
    /// Parse the text of a .properties file. Throws std::invalid_argument for a malformed \uXXXX
    /// escape (or one naming a UTF-16 surrogate, which config files have no use for).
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
