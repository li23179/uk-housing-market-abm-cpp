#pragma once

/// @file
/// CSV parsing as commons-csv 1.1 CSVFormat.EXCEL does it (the Java data loaders' format).
///
/// Records end at \n, \r or \r\n; fields are split on ',' and not trimmed; a field starting with
/// '"' is quoted ("" is one '"'); an empty line is a record with one empty field. Malformed quoting
/// throws std::runtime_error.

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

/// A file's whole content; throws std::runtime_error naming the file and `what` it holds.
[[nodiscard]] std::string readTextFile(const std::filesystem::path& file, std::string_view what);

}  // namespace housing::utilities
