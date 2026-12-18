// BinnedDataDouble, Pdf and PriorityQueue2D against the Java dumps (utilities/*.csv), plus unit
// tests of the EXCEL-format CSV reader against behaviour observed in commons-csv 1.1.
//
// These classes are deterministic, so they are compared with Java value by value: exactly where
// the result is read from the data, to a tight tolerance where it is computed (the compiler may
// evaluate a*b + c with one rounding instead of Java's two).

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "support/reference_data.hpp"
#include "utilities/binned_data_double.hpp"
#include "utilities/csv.hpp"
#include "utilities/pdf.hpp"
#include "utilities/priority_queue_2d.hpp"

using jint = std::int32_t;
using namespace housing::utilities;
using namespace housing::test;

//----- BinnedDataDouble and Pdf -----//

namespace {
constexpr double kComputed = 1e-13;    ///< relative tolerance for a few floating-point operations
constexpr double kIntegrated = 1e-9;   ///< for the Pdf's numerically integrated inverse CDF
}  // namespace

TEST_CASE("BinnedDataDouble and Pdf built from the model's data files match Java", "[utilities][java-reference]") {
    struct Loaded {
        std::unique_ptr<BinnedDataDouble> data;
        std::unique_ptr<Pdf> pdf;
    };
    std::map<std::string, Loaded> files;
    std::map<std::string, MismatchLog> logs;
    std::size_t expectedThrows = 0;

    for (const ReferenceRow& row : readReference("utilities/binned_data.csv")) {
        const auto parts = parseCase(row.caseName);
        const std::string file = field(parts, "file");
        Loaded& loaded = files[file];
        if (!loaded.data) {
            loaded.data = std::make_unique<BinnedDataDouble>(repoRoot() / file);
            loaded.pdf = std::make_unique<Pdf>(*loaded.data);
        }
        const BinnedDataDouble& data = *loaded.data;
        const Pdf& pdf = *loaded.pdf;

        if (const auto fn = parts.find("fn"); fn != parts.end()) {
            MismatchLog& log = logs[fn->second];
            const jint i = row.index;
            if (fn->second == "lower") {
                log.checkDouble(row, data.getSupportLowerBound());  // read from the file: exact
            } else if (fn->second == "upper") {
                log.checkClose(row, data.getSupportUpperBound(), kComputed);
            } else if (fn->second == "width") {
                log.checkDouble(row, data.getBinWidth());
            } else if (fn->second == "size") {
                log.checkInt(row, data.size());
            } else if (fn->second == "value") {
                log.checkDouble(row, data.get(i));
            } else if (fn->second == "binLowerEdge") {
                log.checkClose(row, data.getBinLowerEdge(i), kComputed);
            } else if (fn->second == "binUpperEdge") {
                log.checkClose(row, data.getBinUpperEdge(i), kComputed);
            } else if (fn->second == "binCenter") {
                log.checkClose(row, data.getBinCenter(i), kComputed);
            } else if (fn->second == "getBinAt") {
                const double x = doubleFromBits(field(parts, "xbits"));
                if (row.type == "throws") {
                    // Java's off-by-one at the upper bound (see binned_data.hpp). Whether a value
                    // equals the computed upper bound depends on its last bit, so C++ may instead
                    // see it as just above the bound and return the last bin; both are accepted.
                    ++expectedThrows;
                    bool ok = false;
                    try {
                        ok = data.getBinAt(x) == data.get(data.size() - 1);
                    } catch (const std::out_of_range&) {
                        ok = true;
                    }
                    log.check(row, ok, "a bin other than the last");
                } else {
                    log.checkDouble(row, data.getBinAt(x));
                }
            } else {
                FAIL("unknown fn " << fn->second);
            }
        } else {
            const std::string fnName = field(parts, "pdf");
            MismatchLog& log = logs["pdf." + fnName];
            if (fnName == "start") {
                log.checkClose(row, pdf.getSupportLowerBound(), kComputed);
            } else if (fnName == "end") {
                log.checkClose(row, pdf.getSupportUpperBound(), kComputed);
            } else if (fnName == "density") {
                log.checkClose(row, pdf.density(doubleFromBits(field(parts, "xbits"))), kComputed);
            } else if (fnName == "icdf") {
                // 262144 integration steps accumulate rounding differences
                log.checkClose(row, pdf.inverseCumulativeProbability(doubleFromBits(field(parts, "pbits"))),
                               kIntegrated, kIntegrated);
            } else {
                FAIL("unknown pdf fn " << fnName);
            }
        }
    }
    CHECK(files.size() == 12);  // 4 kinds of binned file in each of v0, v4.0 and v4.26
    CHECK(expectedThrows > 0);
    CHECK(logs.size() == 13);
    std::size_t checked = 0;
    for (const auto& [fn, log] : logs) {
        INFO(fn << ": " << log.summary());
        CHECK(log.failures() == 0);
        checked += log.checked();
    }
    CHECK(checked == 35904);  // every row of the dump
}

TEST_CASE("BinnedDataDouble keeps explicit edges only for variable-width files", "[utilities]") {
    SECTION("equal widths: the printed upper edges are ignored, as in Java") {
        const auto data = BinnedDataDouble::fromText("# comment\n# another\n0,1,0.1\n1,2,0.2\n2,5,0.7\n");
        CHECK(data.size() == 3);
        CHECK(data.getSupportUpperBound() == 3.0);  // 0 + 3 bins x width 1, not the printed 5
        CHECK(data.getBinUpperEdge(2) == 3.0);
        CHECK(data.getBinAt(-10.0) == 0.1);
        CHECK(data.getBinAt(2.5) == 0.7);
        CHECK(data.getBinAt(99.0) == 0.7);
        CHECK_THROWS_AS(data.getBinAt(3.0), std::out_of_range);  // Java's off-by-one, kept
    }
    SECTION("variable widths: explicit edges and a linear search") {
        const auto data = BinnedDataDouble::fromText("0,1,0.1\r\n1,3,0.2\r\n3,10,0.7\r\n");
        CHECK(data.getSupportUpperBound() == 10.0);
        CHECK(data.getBinWidth(1) == 2.0);
        CHECK(data.getBinCenter(2) == 6.5);
        CHECK(data.getBinAt(2.999) == 0.2);
        CHECK(data.getBinAt(3.0) == 0.7);
        CHECK(data.getBinAt(10.0) == 0.7);
    }
    SECTION("inputs that make Java fail also fail here") {
        CHECK_THROWS(BinnedDataDouble::fromText("# only comments\n"));
        CHECK_THROWS(BinnedDataDouble::fromText("\n0,1,0.1\n"));
        CHECK_THROWS(BinnedDataDouble::fromText("0,1,0.1\n\n1,2,0.2\n"));  // blank line = record [""]
        CHECK_THROWS(BinnedDataDouble::fromText("0,1\n"));
        CHECK_THROWS_AS(BinnedDataDouble::fromText("0,1,abc\n"), std::invalid_argument);
        CHECK_THROWS(BinnedDataDouble(std::filesystem::path("/no/such/file.csv")));
    }
}

TEST_CASE("Pdf rejects all-zero data and probabilities outside [0, 1)", "[utilities]") {
    CHECK_THROWS_AS(Pdf(BinnedDataDouble::fromText("0,1,0\n1,2,0\n")), std::logic_error);
    const Pdf pdf(BinnedDataDouble::fromText("0,1,0\n1,2,1\n2,3,0\n"), 101);
    CHECK(pdf.getSupportLowerBound() == 1.0);  // leading and trailing zero bins are cut
    CHECK(pdf.getSupportUpperBound() == 2.0);
    CHECK(pdf.density(0.5) == 0.0);
    CHECK(pdf.density(1.5) == 1.0);
    CHECK(pdf.inverseCumulativeProbability(0.0) == 1.0);
    CHECK_THROWS_AS(pdf.inverseCumulativeProbability(1.0), std::invalid_argument);
    CHECK_THROWS_AS(pdf.inverseCumulativeProbability(-0.1), std::invalid_argument);
}

TEST_CASE("CSV reading follows commons-csv 1.1 EXCEL format", "[utilities][csv]") {
    // Expected values observed by running commons-csv 1.1 on the same inputs.
    using Records = std::vector<CsvRecord>;
    CHECK(parseExcelCsv("1,2,3\n\n4,5,6\n") == Records{{"1", "2", "3"}, {""}, {"4", "5", "6"}});
    CHECK(parseExcelCsv("1,2,3\n\n") == Records{{"1", "2", "3"}, {""}});
    CHECK(parseExcelCsv("1,2,3\r\n4,5,6") == Records{{"1", "2", "3"}, {"4", "5", "6"}});
    CHECK(parseExcelCsv("\"1\",2, 3 \n") == Records{{"1", "2", " 3 "}});
    CHECK(parseExcelCsv("1,\"a,b\",\"x\"\"y\"\n") == Records{{"1", "a,b", "x\"y"}});
    CHECK(parseExcelCsv("1,2,3\n \n") == Records{{"1", "2", "3"}, {" "}});
    CHECK(parseExcelCsv("a\rb\n") == Records{{"a"}, {"b"}});
    CHECK(parseExcelCsv("1,2,3,\n") == Records{{"1", "2", "3", ""}});
    CHECK(parseExcelCsv(",,\n") == Records{{"", "", ""}});
    CHECK(parseExcelCsv("") == Records{});
    CHECK(parseExcelCsv("\"a\nb\",c\n") == Records{{"a\nb", "c"}});
    CHECK(parseExcelCsv("\"a\"  ,b\n") == Records{{"a", "b"}});
    CHECK_THROWS(parseExcelCsv("\"ab\"c,d\n"));
    CHECK_THROWS(parseExcelCsv("\"never closed\n"));
}

//----- PriorityQueue2D -----//

namespace {

/// Same record and comparator as UtilitiesReferenceDump.Rec / RecComparator, which copy the
/// PYComparator of HousingMarketRecord (price X, yield Y, id tie-break), Java arithmetic included.
struct Rec {
    jint id;
    double price;
    double yield;
};

struct RecComparator {
    static int sign(double diff) { return (diff > 0.0) - (diff < 0.0); }  // (int) Math.signum
    int XYCompare(const Rec* a, const Rec* b) const {
        double diff = a->price - b->price;
        if (diff == 0.0) {
            diff = b->yield - a->yield;
            if (diff == 0.0) diff = a->id - b->id;
        }
        return sign(diff);
    }
    int XCompare(const Rec* a, const Rec* b) const { return sign(a->price - b->price); }
    int YCompare(const Rec* a, const Rec* b) const { return sign(a->yield - b->yield); }
};

/// Replays one seed's operations from the dump: every row carries the operation and its inputs
/// (see UtilitiesReferenceDump.dumpPriorityQueue), and its bits hold Java's result.
void replayQueue(const std::vector<ReferenceRow>& rows, MismatchLog& log) {
    PriorityQueue2D<const Rec*, RecComparator> queue;
    std::deque<Rec> storage;                  // stable addresses, like Java object references
    std::map<jint, const Rec*> live;          // by id
    std::optional<PriorityQueue2D<const Rec*, RecComparator>::Iter> iteration;

    for (const ReferenceRow& row : rows) {
        const auto parts = parseCase(row.caseName);
        const std::string op = field(parts, "op");
        const jint expected = intFromBits(row.bits);
        if (op != "iterate" && op != "iterateRemove") iteration.reset();
        if (op == "add") {
            storage.push_back(Rec{expected, doubleFromBits(field(parts, "price")), doubleFromBits(field(parts, "yield"))});
            queue.add(&storage.back());
            live[expected] = &storage.back();
            log.check(row, true, "");
        } else if (op == "sort") {
            queue.sortPriorities();
            log.checkInt(row, queue.size());
        } else if (op == "peek") {
            const Rec boundary{-1, doubleFromBits(field(parts, "boundary")), 0.0};
            const std::optional<const Rec*> found = queue.peek(&boundary);
            log.checkInt(row, found ? (*found)->id : -1);
        } else if (op == "remove") {
            if (expected >= 0) {
                const auto it = live.find(expected);
                REQUIRE(it != live.end());
                queue.remove(it->second);
                live.erase(it);
            }
            log.check(row, true, "");
        } else if (op == "iterate" || op == "iterateRemove") {
            // Java walks the queue in XY order: the next element must be the one Java saw
            if (!iteration) iteration.emplace(queue.iterator());
            const bool hasNext = iteration->hasNext();
            const Rec* e = hasNext ? iteration->next() : nullptr;
            log.check(row, e != nullptr && e->id == expected, e ? std::to_string(e->id) : "end of queue");
            if (e != nullptr && op == "iterateRemove") {
                iteration->remove();
                live.erase(e->id);
            }
        } else if (op == "iterateEnd") {
            const bool finished = !iteration || !iteration->hasNext();
            iteration.reset();
            log.check(row, finished && queue.size() == expected,
                      finished ? "size " + std::to_string(queue.size()) : "more elements to iterate");
        } else if (op == "clear") {
            queue.clear();
            live.clear();
            log.check(row, true, "");
        } else {
            FAIL("unknown op " << op);
        }
    }
}

}  // namespace

TEST_CASE("PriorityQueue2D replays Java's operation sequence exactly", "[utilities][priority-queue][java-reference]") {
    std::map<jint, std::vector<ReferenceRow>> bySeed;
    for (ReferenceRow& row : readReference("utilities/priority_queue_2d.csv")) {
        bySeed[std::stoi(field(parseCase(row.caseName), "seed"))].push_back(std::move(row));
    }
    REQUIRE(bySeed.size() == 5);
    std::size_t checked = 0;
    for (const auto& [seed, rows] : bySeed) {
        MismatchLog log;
        replayQueue(rows, log);
        INFO("seed " << seed << ": " << log.summary());
        CHECK(log.failures() == 0);
        checked += log.checked();
    }
    CHECK(checked == 47761);  // every row of the dump
}
