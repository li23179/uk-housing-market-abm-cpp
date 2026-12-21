#include "config/properties.hpp"

#include <cstdint>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <utility>
#include <vector>

#include "utilities/parse_number.hpp"

namespace housing::config {
namespace {

/// The format's whitespace: space, tab and form feed (line ends are handled separately).
constexpr bool isBlank(char c) noexcept { return c == ' ' || c == '\t' || c == '\f'; }

/// The index of the first non-blank character at or after i (s.size() if none).
std::size_t skipBlanks(std::string_view s, std::size_t i) noexcept {
    while (i < s.size() && isBlank(s[i])) ++i;
    return i;
}

/// Split into lines; "\n", "\r" and "\r\n" all end a line.
std::vector<std::string_view> splitLines(std::string_view text) {
    std::vector<std::string_view> lines;
    std::size_t start = 0;
    while (start < text.size()) {
        std::size_t end = start;
        while (end < text.size() && text[end] != '\n' && text[end] != '\r') ++end;
        lines.push_back(text.substr(start, end - start));
        if (end + 1 < text.size() && text[end] == '\r' && text[end + 1] == '\n') ++end;
        start = end + 1;
    }
    return lines;
}

/// A line continues on the next one if it ends in an odd number of backslashes.
bool continuesOnNextLine(std::string_view line) noexcept {
    std::size_t backslashes = 0;
    while (backslashes < line.size() && line[line.size() - 1 - backslashes] == '\\') ++backslashes;
    return backslashes % 2 == 1;
}

/// Append a code point below 0x10000 (all a \uXXXX escape can give) as UTF-8.
void appendUtf8(std::string& out, std::uint32_t codePoint) {
    if (codePoint < 0x80) {
        out.push_back(static_cast<char>(codePoint));
    } else if (codePoint < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (codePoint >> 6)));
        out.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xE0 | (codePoint >> 12)));
        out.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
    }
}

/// The value of a hexadecimal digit; throws std::invalid_argument for anything else.
std::uint32_t hexDigit(char c) {
    if (c >= '0' && c <= '9') return static_cast<std::uint32_t>(c - '0');
    if (c >= 'a' && c <= 'f') return static_cast<std::uint32_t>(10 + c - 'a');
    if (c >= 'A' && c <= 'F') return static_cast<std::uint32_t>(10 + c - 'A');
    throw std::invalid_argument("malformed \\uXXXX escape in properties file");
}

/// Undo the format's escapes: \t \n \r \f, \uXXXX, and a backslash before any other
/// character stands for that character.
std::string unescape(std::string_view raw) {
    std::string out;
    out.reserve(raw.size());
    for (std::size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] != '\\' || i + 1 == raw.size()) {
            out.push_back(raw[i]);
            continue;
        }
        const char c = raw[++i];
        switch (c) {
            case 't': out.push_back('\t'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 'f': out.push_back('\f'); break;
            case 'u': {
                if (i + 4 >= raw.size()) throw std::invalid_argument("malformed \\uXXXX escape in properties file");
                std::uint32_t unit = 0;
                for (int k = 0; k < 4; ++k) unit = (unit << 4) | hexDigit(raw[++i]);
                if (unit >= 0xD800 && unit <= 0xDFFF) {
                    throw std::invalid_argument("\\u escapes of UTF-16 surrogates are not supported");
                }
                appendUtf8(out, unit);
                break;
            }
            default: out.push_back(c); break;  // \= \: \# \! \\ \  and any other character
        }
    }
    return out;
}

/// Split a logical line into its (still escaped) key and value.
std::pair<std::string_view, std::string_view> splitKeyValue(std::string_view line) {
    std::size_t keyEnd = 0;
    bool escaped = false;
    for (; keyEnd < line.size(); ++keyEnd) {
        const char c = line[keyEnd];
        if (!escaped && (c == '=' || c == ':' || isBlank(c))) break;
        escaped = c == '\\' && !escaped;
    }
    std::size_t valueStart = keyEnd;
    if (valueStart < line.size()) {
        const bool keyEndedAtSeparator = line[valueStart] == '=' || line[valueStart] == ':';
        valueStart = skipBlanks(line, valueStart + 1);
        if (!keyEndedAtSeparator && valueStart < line.size() && (line[valueStart] == '=' || line[valueStart] == ':')) {
            valueStart = skipBlanks(line, valueStart + 1);
        }
    }
    return {line.substr(0, keyEnd), line.substr(valueStart)};
}

}  // namespace

Properties Properties::parse(std::string_view text) {
    Properties properties;
    const std::vector<std::string_view> lines = splitLines(text);
    for (std::size_t n = 0; n < lines.size(); ++n) {
        std::string_view part = lines[n].substr(skipBlanks(lines[n], 0));
        if (part.empty() || part.front() == '#' || part.front() == '!') continue;

        std::string logical;
        while (continuesOnNextLine(part)) {
            logical.append(part.substr(0, part.size() - 1));  // without the backslash
            if (++n == lines.size()) {
                part = {};
                break;
            }
            part = lines[n].substr(skipBlanks(lines[n], 0));
        }
        logical.append(part);

        const auto [key, value] = splitKeyValue(logical);
        properties.entries_[unescape(key)] = std::string(utilities::trim(unescape(value)));
    }
    return properties;
}

Properties Properties::load(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) throw std::runtime_error("cannot read properties file '" + file.string() + "'");
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return parse(buffer.str());
}

const std::string* Properties::get(const std::string& key) const {
    const auto it = entries_.find(key);
    return it == entries_.end() ? nullptr : &it->second;
}

}  // namespace housing::config
