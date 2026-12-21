#include "utilities/csv.hpp"

#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace housing::utilities {
namespace {

constexpr char kDelimiter = ',';
constexpr char kQuote = '"';

/// A CR or LF.
constexpr bool isLineBreak(char c) noexcept { return c == '\n' || c == '\r'; }

/// commons-csv Lexer.isWhitespace: Character.isWhitespace and not the delimiter (ASCII subset).
constexpr bool isWhitespace(char c) noexcept {
    return c == ' ' || c == '\t' || c == '\f' || c == '\v' || (c >= '\x1c' && c <= '\x1f');
}

}  // namespace

std::vector<CsvRecord> parseExcelCsv(std::string_view text) {
    std::vector<CsvRecord> records;
    std::size_t i = 0;
    const std::size_t n = text.size();
    std::size_t line = 1;

    // Consume one line terminator at text[i] ("\r\n" counts as one).
    const auto consumeLineBreak = [&]() {
        if (text[i] == '\r' && i + 1 < n && text[i + 1] == '\n') ++i;
        ++i;
        ++line;
    };

    while (i < n) {
        CsvRecord record;
        bool endOfRecord = false;
        while (!endOfRecord) {
            std::string field;
            if (i < n && text[i] == kQuote) {
                // Quoted field
                const std::size_t startLine = line;
                ++i;
                while (true) {
                    if (i >= n) {
                        throw std::runtime_error("(startline " + std::to_string(startLine) +
                                                 ") EOF reached before encapsulated token finished");
                    }
                    const char c = text[i];
                    if (c == kQuote) {
                        if (i + 1 < n && text[i + 1] == kQuote) {  // doubled quote
                            field.push_back(kQuote);
                            i += 2;
                            continue;
                        }
                        ++i;
                        break;
                    }
                    if (c == '\n' || (c == '\r' && !(i + 1 < n && text[i + 1] == '\n'))) ++line;
                    field.push_back(c);
                    ++i;
                }
                // Only whitespace may follow the closing quote
                while (i < n && isWhitespace(text[i])) ++i;
                if (i < n && text[i] != kDelimiter && !isLineBreak(text[i])) {
                    throw std::runtime_error("(line " + std::to_string(line) +
                                             ") invalid char between encapsulated token and delimiter");
                }
            } else {
                // Simple field: everything up to the delimiter or line end, untrimmed
                while (i < n && text[i] != kDelimiter && !isLineBreak(text[i])) field.push_back(text[i++]);
            }
            record.push_back(std::move(field));

            if (i >= n) {
                endOfRecord = true;
            } else if (text[i] == kDelimiter) {
                ++i;
                // A delimiter at the very end still yields a trailing empty field
                if (i >= n) {
                    record.emplace_back();
                    endOfRecord = true;
                }
            } else {  // line break
                consumeLineBreak();
                endOfRecord = true;
            }
        }
        records.push_back(std::move(record));
    }
    return records;
}

const std::string& csvField(const CsvRecord& record, std::size_t i) {
    if (i >= record.size()) {
        throw std::out_of_range("Index " + std::to_string(i) + " out of bounds for length " +
                                std::to_string(record.size()));
    }
    return record[i];
}

std::string readTextFile(const std::filesystem::path& file, std::string_view what) {
    std::ifstream in(file, std::ios::binary);
    if (!in) throw std::runtime_error("Cannot read " + std::string(what) + " from " + file.string());
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

}  // namespace housing::utilities
