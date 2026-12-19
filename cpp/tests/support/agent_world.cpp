#include "support/agent_world.hpp"

#include <algorithm>

#include "support/reference_data.hpp"
#include "utilities/csv.hpp"

namespace housing::test {

config::Config versionConfig(const std::string& version) {
    const std::filesystem::path dir = repoRoot() / "input-data-versions" / version;
    std::string text = utilities::readTextFile(dir / "config.properties", "config");
    const std::string from = "\"src/main/resources/";
    const std::string to = "\"" + dir.generic_string() + "/";
    for (std::size_t pos = text.find(from); pos != std::string::npos; pos = text.find(from, pos + to.size())) {
        text.replace(pos, from.size(), to);
    }
    return config::Config::parse(text, version);
}

void Differences::add(const std::string& fn, double expected, double actual) {
    if (expected == actual) return;
    const double d = std::fabs(expected - actual) / std::fabs(expected);
    Worst& worst = worst_[fn];
    if (d > worst.relative) worst = Worst{d, expected};
}

std::string Differences::summary() const {
    std::ostringstream text;
    text << "largest relative differences from Java:";
    if (worst_.empty()) text << " none (all identical)";
    for (const auto& [fn, worst] : worst_) text << " " << fn << "=" << worst.relative << " (at " << worst.expected << ")";
    return text.str();
}

HouseOfferRecord& RecordingMarket::offer(House& house, double price, bool BTLOffer) {
    HouseOfferRecord& record = offers.emplace_back(nextId_++, house, price, BTLOffer, *time_, *yields_);
    if (isSaleMarket_) {
        house.putForSale(&record);
    } else {
        house.putForRent(&record);
    }
    return record;
}

void RecordingMarket::removeOffer(HouseOfferRecord& offer) {
    House& house = offer.getHouse();
    if (isSaleMarket_) {
        house.resetSaleRecord();
    } else {
        house.resetRentalRecord();
    }
    offers.remove_if([&offer](const HouseOfferRecord& r) { return &r == &offer; });
}

AgentWorld::AgentWorld(const std::string& version, std::uint64_t seed, Markets markets)
    : config(versionConfig(version)),
      governmentData(config),
      referencePrices(config),
      demographicsData(config),
      data(config),
      rng(seed),
      government(config, governmentData),
      centralBank(config),
      housingStats(referencePrices, config.derivedParams.N_QUALITIES),
      rentalStats(referencePrices),
      bank(config, centralBank, rentalStats, creditSupply),
      saleMarket(true, housingStats, time),
      rentalMarket(false, housingStats, time),
      clearingDraws(rng),
      realSaleMarket(config, recordIds, housingStats, time, clearingDraws, sales),
      realRentalMarket(config, recordIds, housingStats, time, clearingDraws, lettings),
      env{config,
          data,
          rng,
          government,
          centralBank,
          bank,
          markets == Markets::real ? static_cast<HousingMarketPort&>(realSaleMarket) : saleMarket,
          markets == Markets::real ? static_cast<HousingMarketPort&>(realRentalMarket) : rentalMarket,
          housingStats,
          rentalStats,
          householdStats,
          time} {}

}  // namespace housing::test
