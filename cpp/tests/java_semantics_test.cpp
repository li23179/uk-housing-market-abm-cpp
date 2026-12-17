// Guards for the language and compiler properties the port relies on to reproduce Java's
// arithmetic exactly. If any of these fails, bit-exact comparison with the Java golden master is
// impossible, whatever the model code does.

#include <catch2/catch_test_macros.hpp>

#include <climits>
#include <cmath>
#include <cstdint>
#include <limits>

// Java's double is IEEE 754 binary64, int is 32-bit and long is 64-bit two's complement.
static_assert(std::numeric_limits<double>::is_iec559, "double must be IEEE 754");
static_assert(sizeof(double) == 8 && std::numeric_limits<double>::digits == 53, "double must be binary64");
static_assert(sizeof(std::int32_t) == 4 && sizeof(std::int64_t) == 8);
static_assert(CHAR_BIT == 8);
// C++20 guarantees two's complement and arithmetic right shift of negative values, matching Java's >>.
static_assert((-8 >> 1) == -4);
// Integer division truncates toward zero and % takes the sign of the dividend, as in Java.
static_assert(-7 / 2 == -3 && -7 % 2 == -1);

namespace {

// volatile stops the compiler from evaluating the expressions at compile time.
volatile double gA = 1.0 + 0x1.0p-30;
volatile double gB = 1.0 - 0x1.0p-30;
volatile double gC = -1.0;

} // namespace

TEST_CASE("a*b + c is not fused into a single-rounding multiply-add (-ffp-contract=off)", "[java-semantics]") {
    const double a = gA;
    const double b = gB;
    const double c = gC;
    // a*b = 1 - 2^-60 exactly, which rounds to 1.0; Java computes (1.0) + (-1.0) = 0.0.
    // A fused multiply-add skips that rounding and gives -2^-60 instead.
    const double expression = a * b + c;
    const double fused = std::fma(a, b, c);
    REQUIRE(fused == -0x1.0p-60); // the inputs do distinguish the two behaviours
    CHECK(expression == 0.0);     // ...and the compiled expression behaves like Java
}

TEST_CASE("double arithmetic uses round-to-nearest-even like Java", "[java-semantics]") {
    volatile double one = 1.0;
    volatile double halfUlp = 0x1.0p-53;
    CHECK(one + halfUlp == 1.0); // tie rounds to even
    volatile double threeHalfUlp = 0x1.8p-52;
    CHECK(one + threeHalfUlp == 1.0 + 0x1.0p-51);
}
