#include "utilities/pdf.hpp"

#include <cmath>
#include <stdexcept>
#include <utility>

namespace housing::utilities {
namespace {

/// Java's Double.compare(v, 0.0) != 0: true for -0.0 and NaN as well as for non-zero values.
bool isNonZeroBin(double v) { return std::isnan(v) || v != 0.0 || std::signbit(v); }

std::int32_t findFirstNonZeroBin(const BinnedDataDouble& data) {
    for (std::int32_t i = 0; i < data.size(); ++i) {
        if (isNonZeroBin(data.get(i))) return i;
    }
    return -1;
}

std::int32_t findLastNonZeroBin(const BinnedDataDouble& data) {
    for (std::int32_t i = data.size() - 1; i >= 0; --i) {
        if (isNonZeroBin(data.get(i))) return i;
    }
    return -1;
}

}  // namespace

Pdf::Pdf(const std::filesystem::path& filename, std::int32_t nSamples) {
    setPdfFromBinnedData(BinnedDataDouble(filename), nSamples);
}

Pdf::Pdf(const BinnedDataDouble& data, std::int32_t nSamples) { setPdfFromBinnedData(data, nSamples); }

Pdf::Pdf(double istart, double iend, std::function<double(double)> ipdf, std::int32_t nSamples)
    : start(istart), end(iend), pdf_(std::move(ipdf)), nSamples_(nSamples) {
    initInverseCDF();
}

void Pdf::setPdfFromBinnedData(const BinnedDataDouble& data, std::int32_t nSamples) {
    const std::int32_t firstNonZeroBin = findFirstNonZeroBin(data);
    const std::int32_t lastNonZeroBin = findLastNonZeroBin(data);
    if (firstNonZeroBin < 0 || lastNonZeroBin < 0) {
        throw std::logic_error("Binned data must contain at least one non-zero bin");
    }
    // Java captures the data object; a shared copy keeps the Pdf valid after `data` goes away.
    auto shared = std::make_shared<const BinnedDataDouble>(data);
    pdf_ = [shared](double operand) { return shared->getBinAt(operand) / shared->getBinWidth(); };
    start = data.getSupportLowerBound() + firstNonZeroBin * data.getBinWidth();
    end = data.getSupportLowerBound() + (lastNonZeroBin + 1) * data.getBinWidth();
    nSamples_ = nSamples;
    initInverseCDF();
}

double Pdf::density(double x) const {
    if (x < start || x >= end) return 0.0;
    return pdf_(x);
}

double Pdf::inverseCumulativeProbability(double p) const {
    if (p < 0.0 || p >= 1.0) throw std::invalid_argument("p must be in the interval [0,1)");
    const auto i = static_cast<std::int32_t>(p * (nSamples_ - 1));  // 0 <= p < 1, so in range
    const double remainder = p * (nSamples_ - 1) - i;
    return (1.0 - remainder) * inverseCDF_.at(static_cast<std::size_t>(i)) +
           remainder * inverseCDF_.at(static_cast<std::size_t>(i) + 1);
}

double Pdf::nextDouble(std::mt19937_64& rand) const {
    // Some standard libraries can round a draw up to exactly 1.0 (LWG issue 2524), which
    // inverseCumulativeProbability rejects: redraw.
    std::uniform_real_distribution<double> uniform(0.0, 1.0);
    double p = uniform(rand);
    while (p >= 1.0) p = uniform(rand);
    return inverseCumulativeProbability(p);
}

void Pdf::initInverseCDF() {
    // Integrates pdf over kIntegrationSteps steps, from start + dx/2 up to end - dx/2, recording
    // the values of x at which the cumulative probability hits quantiles. Statement for statement
    // the Java loop.
    if (nSamples_ < 1) throw std::invalid_argument("Pdf needs at least one CDF sample");
    inverseCDF_.assign(static_cast<std::size_t>(nSamples_), 0.0);
    const double dx = (end - start) / kIntegrationSteps;
    double x = start + dx / 2.0;  // x in P(x)
    double cp = 0.0;              // cumulative probability
    double dcp_dx = 0.0;
    inverseCDF_[0] = start;
    inverseCDF_[static_cast<std::size_t>(nSamples_ - 1)] = end;
    for (std::int32_t i = 1; i < (nSamples_ - 1); ++i) {
        const double targetcp = i / (nSamples_ - 1.0);  // target cumulative probability
        while (cp < targetcp && x < end) {
            dcp_dx = density(x);
            cp += dcp_dx * dx;
            x += dx;
        }
        if (x < end) {
            x += (targetcp - cp) / dcp_dx;
            cp = targetcp;
        } else {
            x = end;
        }
        inverseCDF_[static_cast<std::size_t>(i)] = x;
    }
}

}  // namespace housing::utilities
