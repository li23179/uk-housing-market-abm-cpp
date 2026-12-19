#pragma once

/// @file
/// CSV parsing as commons-csv 1.1 CSVFormat.EXCEL does it, the format the Java data loaders use.
///
/// The rules (checked against commons-csv 1.1 itself):
///   * records end at "\n", "\r" or "\r\n"; a final record needs no terminator;
///   * fields are separated by ','; nothing is trimmed (" 3 " stays " 3 ");
///   * a field that starts with '"' is quoted: it may contain ',', line breaks and "" (one '"');
///     after the closing quote only whitespace may come before the next ',' or line end;
///   * a '"' that is not at the start of a field is an ordinary character;
///   * empty lines are NOT skipped: an empty line is a record with one empty field.
/// Malformed input (text after a closing quote, or a quoted field never closed) throws
/// std::runtime_error, where commons-csv throws an IOException wrapped in a RuntimeException.

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace housing::utilities {

using CsvRecord = std::vector<std::string>;

/// Parse all records of `text` with CSVFormat.EXCEL rules.
[[nodiscard]] std::vector<CsvRecord> parseExcelCsv(std::string_view text);

/// CSVRecord.get(i): field i of the record. Throws std::out_of_range if it has no such field.
[[nodiscard]] const std::string& csvField(const CsvRecord& record, std::size_t i);

/// The whole content of a file, unchanged. Throws std::runtime_error naming the file (and `what`,
/// the data it was meant to hold) if it cannot be read.
[[nodiscard]] std::string readTextFile(const std::filesystem::path& file, std::string_view what);

}  // namespace housing::utilities
