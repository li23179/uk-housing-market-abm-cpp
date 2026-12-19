#include "collectors/micro_data_recorder.hpp"

#include <utility>

#include "collectors/output_format.hpp"
#include "collectors/transaction_recorder.hpp"

namespace housing::collectors {

namespace {

/// File name stems, in the order of MicroDataRecorder::Variable.
constexpr std::array<const char*, MicroDataRecorder::kVariables> kFileNames = {
    "HouseholdID",   "MonthlyGrossEmploymentIncome", "MonthlyGrossRentalIncome", "BankBalance",
    "HousingWealth", "TotalDebt",                    "NHousesOwned",             "HousingStatus",
    "Age",           "NonHousingConsumption",        "SavingRate"};

}  // namespace

MicroDataRecorder::MicroDataRecorder(const config::Config& config, std::string outputFolder)
    : outputFolder_(std::move(outputFolder)),
      enabled_{config.recordHouseholdID, config.recordEmploymentIncome, config.recordRentalIncome,
               config.recordBankBalance, config.recordHousingWealth,    config.recordTotalDebt,
               config.recordNHousesOwned, config.recordHousingStatus,   config.recordAge,
               config.recordConsumption, config.recordSavingRate} {}

void MicroDataRecorder::openSingleRunSingleVariableFiles(std::int32_t nRun) {
    for (std::size_t v = 0; v < kVariables; ++v) {
        if (enabled_[v]) {
            files_[v] = openOutputFile(outputFolder_ + kFileNames[v] + "-run" + std::to_string(nRun) + ".csv");
        }
    }
}

void MicroDataRecorder::timeStampSingleRunSingleVariableFiles(std::int32_t time) {
    if (!isSampled(time)) return;
    for (std::size_t v = 0; v < kVariables; ++v) {
        if (!enabled_[v]) continue;
        if (time != kTimeToStartMicroPrinting) files_[v] << '\n';
        files_[v] << time;
    }
}

void MicroDataRecorder::writeInteger(Variable variable, std::int32_t time, std::int64_t value) {
    if (isSampled(time)) files_[static_cast<std::size_t>(variable)] << "; " << value;
}

void MicroDataRecorder::writeFixed(Variable variable, std::int32_t time, double value, int decimals) {
    if (isSampled(time)) files_[static_cast<std::size_t>(variable)] << "; " << formatFixed(value, decimals);
}

void MicroDataRecorder::recordHouseholdID(std::int32_t time, std::int32_t id) {
    writeInteger(Variable::householdID, time, id);
}
void MicroDataRecorder::recordEmploymentIncome(std::int32_t time, double value) {
    writeFixed(Variable::employmentIncome, time, value, 2);
}
void MicroDataRecorder::recordRentalIncome(std::int32_t time, double value) {
    writeFixed(Variable::rentalIncome, time, value, 2);
}
void MicroDataRecorder::recordBankBalance(std::int32_t time, double value) {
    writeFixed(Variable::bankBalance, time, value, 2);
}
void MicroDataRecorder::recordHousingWealth(std::int32_t time, double value) {
    writeFixed(Variable::housingWealth, time, value, 2);
}
void MicroDataRecorder::recordTotalDebt(std::int32_t time, double value) {
    writeFixed(Variable::totalDebt, time, value, 2);
}
void MicroDataRecorder::recordNHousesOwned(std::int32_t time, std::int32_t value) {
    writeInteger(Variable::nHousesOwned, time, value);
}
void MicroDataRecorder::recordHousingStatus(std::int32_t time, std::int32_t value) {
    writeInteger(Variable::housingStatus, time, value);
}
void MicroDataRecorder::recordAge(std::int32_t time, double value) {
    writeFixed(Variable::age, time, value, 2);
}
void MicroDataRecorder::recordConsumption(std::int32_t time, double value) {
    writeFixed(Variable::consumption, time, value, 2);
}
void MicroDataRecorder::recordSavingRate(std::int32_t time, double value) {
    writeFixed(Variable::savingRate, time, value, 4);
}

void MicroDataRecorder::finishRun() {
    for (std::size_t v = 0; v < kVariables; ++v) {
        if (enabled_[v]) files_[v].close();
    }
}

}  // namespace housing::collectors
