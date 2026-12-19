#include "data/wealth.hpp"

#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

#include "utilities/binned_data_double.hpp"
#include "utilities/csv.hpp"
#include "utilities/parse_number.hpp"

namespace housing::data {
namespace {

/// Field i of a record as a number (Java: Double.valueOf(record.get(i))).
double number(const utilities::CsvRecord& record, std::size_t i) {
    return utilities::parseDouble(utilities::csvField(record, i));
}

}  // namespace

Wealth::Wealth(const config::Config& config)
    : lnWealthGivenLnIncome_(loadLnWealthPdfGivenLnIncome(config.DATA_WEALTH_GIVEN_INCOME)) {}

utilities::BinnedData<utilities::Pdf> Wealth::loadLnWealthPdfGivenLnIncome(const std::filesystem::path& file) {
    constexpr std::size_t kIncomeMinCol = 0;
    constexpr std::size_t kIncomeMaxCol = 1;
    constexpr std::size_t kWealthMinCol = 2;
    constexpr std::size_t kWealthMaxCol = 3;
    constexpr std::size_t kProbCol = 4;

    const std::vector<utilities::CsvRecord> records =
        utilities::parseExcelCsv(utilities::readTextFile(file, "wealth given income data"));
    // The first record is the header (CSVFormat.EXCEL.withHeader())
    if (records.size() < 2) throw std::runtime_error("No wealth given income data in " + file.string());

    utilities::BinnedData<utilities::Pdf> data(0.0, 0.0);
    std::vector<utilities::BinnedDataDouble> pdfData;
    // The first record sets the first income bin and the income bin width, and the wealth bin
    // minimum and width shared by every income bin...
    const utilities::CsvRecord& first = records[1];
    data.setFirstBinMin(number(first, kIncomeMinCol));
    data.setBinWidth(number(first, kIncomeMaxCol) - data.getSupportLowerBound());
    const double pdfBinMin = number(first, kWealthMinCol);
    const double pdfBinWidth = number(first, kWealthMaxCol) - pdfBinMin;
    pdfData.emplace_back(pdfBinMin, pdfBinWidth);
    pdfData.back().add(number(first, kProbCol));
    double lastBinMin = data.getSupportLowerBound();
    // ...then each change of income bin opens a new wealth distribution
    for (std::size_t r = 2; r < records.size(); r++) {
        const utilities::CsvRecord& record = records[r];
        if (number(record, kIncomeMinCol) != lastBinMin) {
            pdfData.emplace_back(pdfBinMin, pdfBinWidth);
            lastBinMin = number(record, kIncomeMinCol);
        }
        pdfData.back().add(number(record, kProbCol));
    }
    for (const utilities::BinnedDataDouble& d : pdfData) data.add(utilities::Pdf(d));
    return data;
}

double Wealth::getDesiredBankBalance(double annualGrossTotalIncome, double propensityToSave) const {
    double lnAnnualGrossTotalIncome = std::log(annualGrossTotalIncome);
    // Below the minimum income bin use the minimum; ABOVE the maximum, just below the maximum
    // (Java tests > here, where EmploymentIncome tests >=; kept as in Java)
    if (lnAnnualGrossTotalIncome < lnWealthGivenLnIncome_.getSupportLowerBound()) {
        lnAnnualGrossTotalIncome = lnWealthGivenLnIncome_.getSupportLowerBound();
    } else if (lnAnnualGrossTotalIncome > lnWealthGivenLnIncome_.getSupportUpperBound()) {
        lnAnnualGrossTotalIncome = lnWealthGivenLnIncome_.getSupportUpperBound() - 1e-7;
    }
    return std::exp(
        lnWealthGivenLnIncome_.getBinAt(lnAnnualGrossTotalIncome).inverseCumulativeProbability(propensityToSave));
}

}  // namespace housing::data
