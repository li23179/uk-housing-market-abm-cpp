package reference;

import org.apache.commons.math3.random.MersenneTwister;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.io.TempDir;

import java.nio.file.Files;
import java.nio.file.Path;
import java.util.List;
import java.util.Set;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertTrue;

/**
 * Pins the properties of commons-math3's MersenneTwister that the C++ port relies on, and checks
 * that the reference dump tool runs.
 */
class RngReferenceDumpTest {

    @TempDir
    Path tempDir;

    @Test
    void intSeedMatchesStandardMt19937() {
        // The C++ standard ([rand.predef]) requires the 10000th output of a default-constructed
        // std::mt19937 (seed 5489) to be 4123659995. setSeed(int) must therefore be the standard
        // init_genrand seeding, so std::mt19937(seed) produces the same 32-bit stream -- for non-negative
        // seeds only. For a negative seed Java sign-extends it to a long, so the first (longMT >> 30) shifts
        // 1-bits into the low word and the state differs from std::mt19937(uint32_t(seed)) from index 0.
        MersenneTwister rng = new MersenneTwister(5489);
        assertEquals((int) 3499211612L, rng.nextInt(), "first output");
        for (int i = 2; i < 10_000; i++) rng.nextInt();
        assertEquals((int) 4123659995L, rng.nextInt(), "10000th output");
    }

    @Test
    void nextDoubleUsesFiftyTwoBits() {
        // commons-math3 3.3: ((next(26) << 26) | next(26)) * 2^-52, i.e. NOT the 53-bit Java/C++ convention.
        MersenneTwister rng = new MersenneTwister(1);
        for (int i = 0; i < 1000; i++) {
            double scaled = rng.nextDouble() * 0x1.0p52;
            assertEquals(Math.floor(scaled), scaled, "nextDouble must be a multiple of 2^-52");
        }
    }

    @Test
    void setSeedClearsPendingGaussian() {
        MersenneTwister used = new MersenneTwister(12345);
        used.nextGaussian(); // leaves the second Box-Muller value cached
        used.setSeed(7);
        MersenneTwister fresh = new MersenneTwister(7);
        for (int i = 0; i < 8; i++) assertEquals(fresh.nextGaussian(), used.nextGaussian());
    }

    @Test
    void dumpWritesEveryFileWithHeader() throws Exception {
        RngReferenceDump.dumpAll(tempDir, 5, Set.of("11.15,0.958"));
        List<String> expected = List.of("mt_next_int.csv", "mt_next_double.csv", "mt_next_gaussian.csv",
                "mt_next_int_bounded.csv", "mt_mixed_sequence.csv", "mt_reseed.csv", "lognormal_sample.csv",
                "lognormal_inverse_cdf.csv", "geometric_sample.csv", "math_functions.csv");
        for (String name : expected) {
            List<String> lines = Files.readAllLines(tempDir.resolve(name));
            assertEquals("case,index,type,bits,value", lines.get(0), name);
            assertTrue(lines.size() > 1, name + " has data");
        }
    }
}
