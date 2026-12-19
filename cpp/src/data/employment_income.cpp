#include "data/employment_income.hpp"

#include <cmath>
#include <stdexcept>
#include <string>

#include "utilities/csv.hpp"
#include "utilities/parse_number.hpp"

namespace housing::data {
namespace {

/// Field i of a record as a number (Java: Double.valueOf(record.get(i))).
double number(const utilities::CsvRecord& record, std::size_t i) {
    return utilities::parseDouble(utilities::csvField(record, i));
}

}  // namespace

//----- IncomeGivenAgeData -----//

void IncomeGivenAgeData::addAgePdf(double ageLowerEdge, double ageUpperEdge, const utilities::BinnedDataDouble& pdfData) {
    ageLowerEdges_.push_back(ageLowerEdge);
    ageUpperEdges_.push_back(ageUpperEdge);
    pdfs_.emplace_back(pdfData);
}

double IncomeGivenAgeData::getSupportLowerBound() const {
    if (ageLowerEdges_.empty()) throw std::logic_error("IncomeGivenAgeData has no age bands");
    return ageLowerEdges_.front();
}

double IncomeGivenAgeData::getSupportUpperBound() const {
    if (ageUpperEdges_.empty()) throw std::logic_error("IncomeGivenAgeData has no age bands");
    return ageUpperEdges_.back();
}

const utilities::Pdf& IncomeGivenAgeData::getPdfAt(double age) const {
    if (age < getSupportLowerBound()) return pdfs_.front();
    for (std::size_t i = 0; i < pdfs_.size(); i++) {
        if (age < ageUpperEdges_[i]) return pdfs_[i];
    }
    return pdfs_.back();
}

//----- EmploymentIncome -----//

EmploymentIncome::EmploymentIncome(const config::Config& config)
    : lnIncomeGivenAge_(loadGrossEmploymentIncomePdfGivenAge(config.DATA_INCOME_GIVEN_AGE)),
      minimumAnnualIncome_(config.GOVERNMENT_MONTHLY_INCOME_SUPPORT * config.constants.MONTHS_IN_YEAR) {}

IncomeGivenAgeData EmploymentIncome::loadGrossEmploymentIncomePdfGivenAge(const std::filesystem::path& file) {
    constexpr std::size_t kAgeMinCol = 0;
    constexpr std::size_t kAgeMaxCol = 1;
    constexpr std::size_t kIncomeMinCol = 2;
    constexpr std::size_t kIncomeMaxCol = 3;
    constexpr std::size_t kProbCol = 4;

    const std::vector<utilities::CsvRecord> records =
        utilities::parseExcelCsv(utilities::readTextFile(file, "income given age data"));
    // The first record is the header (CSVFormat.EXCEL.withHeader())
    if (records.size() < 2) throw std::runtime_error("No income given age data in " + file.string());

    IncomeGivenAgeData data;
    // The first record sets the first age band and the income bin minimum and width, shared by
    // every age band...
    const utilities::CsvRecord& first = records[1];
    double lastAgeBinMin = number(first, kAgeMinCol);
    double lastAgeBinMax = number(first, kAgeMaxCol);
    const double pdfBinMin = number(first, kIncomeMinCol);
    const double pdfBinWidth = number(first, kIncomeMaxCol) - pdfBinMin;
    utilities::BinnedDataDouble pdf(pdfBinMin, pdfBinWidth);
    pdf.add(number(first, kProbCol));
    // ...then each change of age band closes the current pdf and opens a new one
    for (std::size_t r = 2; r < records.size(); r++) {
        const utilities::CsvRecord& record = records[r];
        if (number(record, kAgeMinCol) != lastAgeBinMin) {
            data.addAgePdf(lastAgeBinMin, lastAgeBinMax, pdf);
            pdf = utilities::BinnedDataDouble(pdfBinMin, pdfBinWidth);
            lastAgeBinMin = number(record, kAgeMinCol);
            lastAgeBinMax = number(record, kAgeMaxCol);
        }
        pdf.add(number(record, kProbCol));
    }
    data.addAgePdf(lastAgeBinMin, lastAgeBinMax, pdf);
    return data;
}

double EmploymentIncome::getAnnualGrossEmploymentIncome(double boundAge, double incomePercentile) const {
    // Below the minimum age band use the minimum; at or above the maximum, just below the maximum
    if (boundAge < lnIncomeGivenAge_.getSupportLowerBound()) {
        boundAge = lnIncomeGivenAge_.getSupportLowerBound();
    } else if (boundAge >= lnIncomeGivenAge_.getSupportUpperBound()) {
        boundAge = lnIncomeGivenAge_.getSupportUpperBound() - 1e-7;
    }
    double income = std::exp(lnIncomeGivenAge_.getPdfAt(boundAge).inverseCumulativeProbability(incomePercentile));
    // Never below the government income support
    if (income < minimumAnnualIncome_) income = minimumAnnualIncome_;
    return income;
}

}  // namespace housing::data
