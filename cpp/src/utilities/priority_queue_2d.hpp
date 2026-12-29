#pragma once

/// @file
/// utilities.PriorityQueue2D: a 2-dimensional priority queue. Items have two unrelated orderings,
/// X and Y; for a given boundary p, peek(p) returns the Y-greatest item that is not X-greater
/// than p. Used by the housing markets with X = price and Y = quality or yield.
///
/// As in Java it holds two ordered sets (std::set in place of TreeSet):
///   * xySorted: all items, ascending X, then descending Y for equal X, then by id;
///   * uncovered: the items no other item beats (X-less while Y-greater or equal), ordered by X.
/// Every operation follows the Java code step by step, including the set semantics that decide
/// which items survive ties: an insert into a set that already holds an equivalent item (same X
/// in `uncovered`) is ignored, and erasing by value removes whichever item is equivalent.
///
/// The Comparator type supplies three three-way comparisons (results of operator<=>, or any
/// value that compares with 0), like PriorityQueue2D.XYComparator:
///   XYCompare(const E&, const E&)  // X, then reverse Y, then id; never equal for distinct items
///   XCompare(const E&, const E&)
///   YCompare(const E&, const E&)
/// E is copied into both sets, so it is normally a pointer to the market record.
///
/// Java's iterator throws ConcurrentModificationException if the queue is changed other than
/// through the iterator during iteration; here that is undefined, as for any std::set iterator.

#include <cstdint>
#include <iterator>
#include <optional>
#include <set>
#include <stdexcept>
#include <utility>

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

    /// Iterator through the XY-sorted elements, Java style, whose remove() also takes the element
    /// out of the uncovered set.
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
    /// Removing an uncovered element may uncover others: those lying in the XY-sorted set strictly
    /// between the removed element and the next uncovered element.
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
