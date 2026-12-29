#pragma once

/// @file
/// HousePayments: a household's houses and their payment agreements, in house id order (Java's
/// TreeMap<House, PaymentAgreement>).
///
/// A household holds a handful of houses (its home, perhaps a few investment properties, or a debt
/// left on a house it sold), and every month several loops walk all of them. A std::map puts each
/// entry in its own heap node, so those walks follow a pointer per entry; here the entries sit in
/// one sorted vector. It offers the part of std::map's interface the model uses, with the same
/// order and the same results. One difference: inserting or erasing invalidates every iterator
/// (std::map only invalidates the erased one). Erase inside a loop through erase(iterator), which
/// returns the next entry, as the model's loops do, and do not insert while iterating.
///
/// std::flat_map (C++23) would do this, but the project is C++20 and GCC 13 lacks it.

#include <algorithm>
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

#include "housing/house.hpp"
#include "housing/payment_agreement.hpp"

namespace housing {

class HousePayments {
public:
    using value_type = std::pair<House*, std::shared_ptr<PaymentAgreement>>;
    using iterator = std::vector<value_type>::iterator;
    using const_iterator = std::vector<value_type>::const_iterator;

    [[nodiscard]] iterator begin() noexcept { return entries_.begin(); }
    [[nodiscard]] iterator end() noexcept { return entries_.end(); }
    [[nodiscard]] const_iterator begin() const noexcept { return entries_.begin(); }
    [[nodiscard]] const_iterator end() const noexcept { return entries_.end(); }
    [[nodiscard]] bool empty() const noexcept { return entries_.empty(); }
    [[nodiscard]] std::size_t size() const noexcept { return entries_.size(); }

    /// The entry for the house, or end().
    [[nodiscard]] iterator find(const House* house) noexcept {
        const auto it = lowerBound(house);
        return it != entries_.end() && it->first->id == house->id ? it : entries_.end();
    }
    /// As above, read-only.
    [[nodiscard]] const_iterator find(const House* house) const noexcept {
        return const_cast<HousePayments*>(this)->find(house);
    }
    /// True if the house has an entry.
    [[nodiscard]] bool contains(const House* house) const noexcept { return find(house) != entries_.end(); }

    /// The house's agreement; throws std::out_of_range if it has none (as std::map::at).
    [[nodiscard]] std::shared_ptr<PaymentAgreement>& at(const House* house) {
        const auto it = find(house);
        if (it == entries_.end()) throw std::out_of_range("HousePayments::at: no agreement for this house");
        return it->second;
    }
    /// As above, read-only.
    [[nodiscard]] const std::shared_ptr<PaymentAgreement>& at(const House* house) const {
        return const_cast<HousePayments*>(this)->at(house);
    }

    /// The house's agreement, inserted empty (in id order) if it has none, as std::map::operator[].
    std::shared_ptr<PaymentAgreement>& operator[](House* house) {
        auto it = lowerBound(house);
        if (it == entries_.end() || it->first->id != house->id) it = entries_.emplace(it, house, nullptr);
        return it->second;
    }

    /// Erase an entry; returns the entry after it.
    iterator erase(const_iterator position) { return entries_.erase(position); }
    /// Erase the house's entry, if any; returns the number erased (0 or 1).
    std::size_t erase(const House* house) {
        const auto it = find(house);
        if (it == entries_.end()) return 0;
        entries_.erase(it);
        return 1;
    }

private:
    [[nodiscard]] iterator lowerBound(const House* house) noexcept {
        return std::ranges::lower_bound(entries_, house->id, {}, [](const value_type& e) { return e.first->id; });
    }

    std::vector<value_type> entries_;  ///< sorted by house id, ids unique
};

}  // namespace housing
