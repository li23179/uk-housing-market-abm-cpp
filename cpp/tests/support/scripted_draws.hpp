#pragma once

// The choices a Java market's clearing made, recorded by the Java dumps (MarketReferenceDump,
// CollectorReferenceDump) and given back to a C++ market in the same order.

#include <boost/math/distributions/geometric.hpp>

#include <cstdint>
#include <deque>
#include <stdexcept>
#include <string>

#include "housing/markets/housing_market.hpp"
#include "support/reference_data.hpp"

namespace housing::test {

/// A request that does not match the next recorded draw (a bid-up count where Java chose a
/// winning bid, or a choice among a different number of bids) means the C++ clearing took another
/// path: it throws.
class ScriptedDraws : public ClearingDraws {
public:
    struct Draw {
        bool uniform = true;
        double u = 0.0;      ///< the uniform commons-math turned into a bid-up count
        std::int32_t n = 0;  ///< nextInt's bound
        std::int32_t result = 0;
    };

    std::int32_t nBidUps(double pSuccessfulBid) override {
        const Draw d = take();
        if (!d.uniform) throw std::runtime_error("C++ drew a bid-up count where Java chose among " + std::to_string(d.n) + " bids");
        // commons-math's GeometricDistribution.sample(): the smallest k >= 0 with P(X <= k) >= u
        if (pSuccessfulBid >= 1.0) return 0;
        const boost::math::geometric_distribution<double> geometric(pSuccessfulBid);
        std::int32_t k = 0;
        while (boost::math::cdf(geometric, k) < d.u) ++k;
        return k;
    }

    std::int32_t winningBid(std::int32_t n) override {
        const Draw d = take();
        if (d.uniform) throw std::runtime_error("C++ chose among " + std::to_string(n) + " bids where Java drew a bid-up count");
        if (d.n != n) {
            throw std::runtime_error("C++ chose among " + std::to_string(n) + " bids, Java among " + std::to_string(d.n));
        }
        return d.result;
    }

    /// Add a dump row op=clear;...;what=draw;kind=u|int;n= to the script.
    void add(const ReferenceRow& row) {
        const auto parts = parseCase(row.caseName);
        Draw d;
        d.uniform = field(parts, "kind") == "u";
        if (d.uniform) {
            d.u = doubleFromBits(row.bits);
        } else {
            d.n = std::stoi(field(parts, "n"));
            d.result = intFromBits(row.bits);
        }
        script.push_back(d);
    }

    std::deque<Draw> script;

private:
    Draw take() {
        if (script.empty()) throw std::runtime_error("C++ drew more than Java did");
        Draw d = script.front();
        script.pop_front();
        return d;
    }
};

}  // namespace housing::test
