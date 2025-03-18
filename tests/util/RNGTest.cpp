#include <gtest/gtest.h>

#include <algorithm>
#include <ranges>
#include <set>
#include <vector>

#include "util/RNG.h"

class RNGTest : public ::testing::Test {
   protected:
    void SetUp() override {}
    void TearDown() override {}
};

TEST_F(RNGTest, SeedConstructorAndGetter) {
    const unsigned int seed = 42;
    RNG rng(seed);
    EXPECT_EQ(rng.getSeed(), seed);
}

TEST_F(RNGTest, RandomIntInRange) {
    RNG rng(42);
    const int min = -10;
    const int max = 10;

    // Test multiple random numbers are within range
    for (int i = 0; i < 1000; ++i) {
        int value = rng.getRandomInt(min, max);
        EXPECT_GE(value, min);
        EXPECT_LE(value, max);
    }
}

TEST_F(RNGTest, RandomIntMaxOnly) {
    RNG rng(42);
    const int max = 10;

    // Test multiple random numbers are within range [0, max]
    for (int i = 0; i < 1000; ++i) {
        int value = rng.getRandomInt(max);
        EXPECT_GE(value, 0);
        EXPECT_LE(value, max);
    }
}

TEST_F(RNGTest, RandomDouble) {
    RNG rng(42);

    // Test multiple random doubles are within [0.0, 1.0)
    for (int i = 0; i < 1000; ++i) {
        double value = rng.getRandomDouble();
        EXPECT_GE(value, 0.0);
        EXPECT_LT(value, 1.0);
    }
}

TEST_F(RNGTest, IntGeneratorFunction) {
    RNG rng(42);
    const int min = -5;
    const int max = 5;

    auto generator = rng.createIntGenerator(min, max);

    // Test multiple generated values are within range
    for (int i = 0; i < 1000; ++i) {
        int value = generator();
        EXPECT_GE(value, min);
        EXPECT_LE(value, max);
    }
}

TEST_F(RNGTest, WeightedIndexBasic) {
    RNG rng(42);
    std::vector<double> weights = {1.0, 1.0, 1.0};

    // Test multiple selections
    std::vector<int> counts(3, 0);
    const int trials = 3000;

    for (int i = 0; i < trials; ++i) {
        int index = rng.getWeightedIndex(weights);
        EXPECT_GE(index, 0);
        EXPECT_LT(index, 3);
        counts[index]++;
    }

    // With equal weights, each index should be selected roughly equally
    // Allow for some statistical variation (within 20% of expected)
    const int expected = trials / 3;
    for (int count : counts) {
        EXPECT_GE(count, expected * 0.8);
        EXPECT_LE(count, expected * 1.2);
    }
}

TEST_F(RNGTest, WeightedIndexWithZeroWeights) {
    RNG rng(42);
    std::vector<double> weights = {1.0, 0.0, 2.0};

    // Index 1 (with weight 0.0) should never be selected
    for (int i = 0; i < 1000; ++i) {
        int index = rng.getWeightedIndex(weights);
        EXPECT_NE(index, 1);
    }
}

TEST_F(RNGTest, WeightedIndexEmptyWeights) {
    RNG rng(42);
    std::vector<double> weights;

    EXPECT_THROW(rng.getWeightedIndex(weights), std::invalid_argument);
}

TEST_F(RNGTest, WeightedIndexNegativeWeights) {
    RNG rng(42);
    std::vector<double> weights = {1.0, -1.0, 2.0};

    EXPECT_THROW(rng.getWeightedIndex(weights), std::invalid_argument);
}

TEST_F(RNGTest, ShuffleVector) {
    RNG rng(42);
    std::vector<int> vec = {1, 2, 3, 4, 5};
    const std::vector<int> original = vec;

    // Test that shuffle changes the order
    rng.shuffle(vec.begin(), vec.end());

    // Verify all elements are still present
    std::vector<int> sorted_vec = vec;
    std::sort(sorted_vec.begin(), sorted_vec.end());
    EXPECT_EQ(sorted_vec, original);

    // Verify the order has changed (this could theoretically fail with very small probability)
    EXPECT_NE(vec, original);
}

TEST_F(RNGTest, ConsistentRandomWithSameSeed) {
    const unsigned int seed = 42;
    RNG rng1(seed);
    RNG rng2(seed);

    // Test random ints are consistent
    for (int i = 0; i < 100; ++i) {
        EXPECT_EQ(rng1.getRandomInt(-100, 100), rng2.getRandomInt(-100, 100));
    }

    // Test random doubles are consistent
    for (int i = 0; i < 100; ++i) {
        EXPECT_EQ(rng1.getRandomDouble(), rng2.getRandomDouble());
    }
}

TEST_F(RNGTest, RandomElementFromIotaView) {
    RNG rng(42);
    auto range = std::views::iota(0, 5);  // Range [0,1,2,3,4]

    // Test multiple selections are within range
    for (int i = 0; i < 1000; ++i) {
        int value = rng.getRandomElement(range);
        EXPECT_GE(value, 0);
        EXPECT_LE(value, 4);
    }

    // Verify all elements can be selected (may fail with very small probability)
    std::set<int> selected;
    for (int i = 0; i < 1000; ++i) {
        selected.insert(rng.getRandomElement(range));
    }
    EXPECT_EQ(selected.size(), 5);
}

TEST_F(RNGTest, RandomElementFromSingleElementRange) {
    RNG rng(42);
    auto range = std::views::iota(42, 43);  // Single element range [42]

    // Should always return 42
    for (int i = 0; i < 100; ++i) {
        EXPECT_EQ(rng.getRandomElement(range), 42);
    }
}

TEST_F(RNGTest, RandomElementFromEmptyRange) {
    RNG rng(42);
    auto range = std::views::iota(0, 0);  // Empty range

    // Should throw when range is empty
    EXPECT_THROW(rng.getRandomElement(range), std::invalid_argument);
}
