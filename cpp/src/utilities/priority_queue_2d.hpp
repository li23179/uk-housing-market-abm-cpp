#pragma once

/// @file
/// utilities.PriorityQueue2D: items with two orderings, X and Y; peek(p) returns the Y-greatest
/// item not X-greater than p. The markets use X = price, Y = quality or yield.
///
/// As Java, two sets: all items by X (then reverse Y, then id), and the "uncovered" items no other
/// item beats, by X. Java's set semantics on ties are kept (an equivalent insert is ignored), as
/// they decide which offers survive. Comparator provides three-way XYCompare, XCompare, YCompare;
/// E is normally a pointer to a market record.

#include <cstdint>
#include <iterator>
#include <optional>
#include <set>
#include <stdexcept>

namespace housing::utilities {

template <typename E, typename Comparator>
class PriorityQueue2D {
    /// std::set ordering from XYCompare.
    struct XYLess {
        Comparator comparator;
        bool operator()(const E& a, const E& b) const { return comparator.XYCompare(a, b) < 0; }
    };
    /// std::set ordering from XCompare.
    struct XLess {
        Comparator comparator;
        bool operator()(const E& a, const E& b) const { return comparator.XCompare(a, b) < 0; }
    };
    using XYSet = std::set<E, XYLess>;
    using XSet = std::set<E, XLess>;

public:
    /// An empty queue ordered by `comparator`.
    explicit PriorityQueue2D(Comparator comparator = Comparator())
        : comparator_(comparator), xySortedElements_(XYLess{comparator}), uncoveredElements_(XLess{comparator}) {}

    /// Java-style iterator over the XY-sorted elements; remove() takes the element out of both sets.
    class Iter {
    public:
        /// Elements left.
        [[nodiscard]] bool hasNext() const { return next_ != queue_->xySortedElements_.end(); }

        /// The next element; throws std::out_of_range at the end.
        const E& next() {
            if (!hasNext()) throw std::out_of_range("PriorityQueue2D iterator has no next element");
            last_ = next_++;
            hasLast_ = true;
            return *last_;
        }

        /// Remove the element next() returned from both sets; throws std::logic_error without one.
        void remove() {
            if (!hasLast_) throw std::logic_error("PriorityQueue2D iterator remove() without next()");
            E element = *last_;
            queue_->xySortedElements_.erase(last_);
            hasLast_ = false;
            queue_->removeFromUncovered(element);
        }

    private:
        friend class PriorityQueue2D;
        /// At the first XY-sorted element (PriorityQueue2D::iterator).
        explicit Iter(PriorityQueue2D* queue) : queue_(queue), next_(queue->xySortedElements_.begin()) {}

        PriorityQueue2D* queue_;
        typename XYSet::iterator next_;
        typename XYSet::iterator last_;
        bool hasLast_ = false;
    };

    /// Adds the new element to the XY-sorted set (it is not uncovered until sortPriorities).
    void add(const E& element) { xySortedElements_.insert(element); }

    /// Fill the uncovered set from the XY-sorted set.
    void sortPriorities() {
        uncoveredElements_.clear();
        auto it = xySortedElements_.begin();
        if (it == xySortedElements_.end()) return;
        // The X-least element, Y-greatest for equal X, is uncovered by definition
        E lastElementAdded = *it;
        uncoveredElements_.insert(lastElementAdded);
        // The rest are uncovered only if strictly Y-greater than the last element added
        for (++it; it != xySortedElements_.end(); ++it) {
            if (comparator_.YCompare(*it, lastElementAdded) > 0) {
                uncoveredElements_.insert(*it);
                lastElementAdded = *it;
            }
        }
    }

    /// The Y-greatest element that is not X-greater than xGreatestBoundary (TreeSet.floor).
    [[nodiscard]] std::optional<E> peek(const E& xGreatestBoundary) const {
        auto it = uncoveredElements_.upper_bound(xGreatestBoundary);
        if (it == uncoveredElements_.begin()) return std::nullopt;
        return *std::prev(it);
    }

    /// Removes element from both sets.
    void remove(const E& element) {
        xySortedElements_.erase(element);
        removeFromUncovered(element);
    }

    /// True if a comes before b in the XY order (the order of iterator() and begin()).
    [[nodiscard]] bool xyBefore(const E& a, const E& b) const { return xySortedElements_.key_comp()(a, b); }

    /// Number of elements.
    [[nodiscard]] std::int32_t size() const noexcept { return static_cast<std::int32_t>(xySortedElements_.size()); }

    /// Remove every element.
    void clear() {
        uncoveredElements_.clear();
        xySortedElements_.clear();
    }

    /// A Java-style iterator over the XY-sorted elements (see Iter).
    [[nodiscard]] Iter iterator() { return Iter(this); }

    /// Read-only range over the XY-sorted elements.
    [[nodiscard]] auto begin() const noexcept { return xySortedElements_.begin(); }
    /// End of that range.
    [[nodiscard]] auto end() const noexcept { return xySortedElements_.end(); }

private:
    /// Uncover the elements between a removed uncovered element and the next uncovered one.
    void removeFromUncovered(const E& element) {
        // If element is not uncovered, do nothing
        if (uncoveredElements_.erase(element) == 0) return;
        // If it was the last element within the queue, do nothing
        if (xySortedElements_.empty()) return;
        // The next uncovered element: the least uncovered element strictly greater (TreeSet.higher)
        std::optional<E> nextHigher;
        if (auto hi = uncoveredElements_.upper_bound(element); hi != uncoveredElements_.end()) nextHigher = *hi;
        // The previous uncovered element: the greatest strictly less (TreeSet.lower), or else the
        // first XY-sorted element, which is always uncovered
        E lastElementAdded = *xySortedElements_.begin();
        if (auto lo = uncoveredElements_.lower_bound(element); lo != uncoveredElements_.begin()) {
            lastElementAdded = *std::prev(lo);
        } else {
            uncoveredElements_.insert(lastElementAdded);
        }
        // Walk the XY-sorted elements after the removed one (tailSet(element, false)), up to the
        // next uncovered element if there is one (subSet(element, false, nextHigher, false))
        auto it = xySortedElements_.upper_bound(element);
        const auto stop = nextHigher ? xySortedElements_.lower_bound(*nextHigher) : xySortedElements_.end();
        for (; it != stop; ++it) {
            if (comparator_.YCompare(*it, lastElementAdded) > 0) {
                uncoveredElements_.insert(*it);
                lastElementAdded = *it;
            }
        }
    }

    Comparator comparator_;
    XYSet xySortedElements_;   ///< X-sorted set of elements with reverse Y-sorting for equal X
    XSet uncoveredElements_;   ///< X-sorted set of uncovered elements
};

}  // namespace housing::utilities
