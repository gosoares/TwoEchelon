#include <gtest/gtest.h>

#include <cmath>

#include "algos/AnnealingAcceptance.h"

namespace {
constexpr double BEST_COST = 1000.0;
constexpr int LONG_AFTER_RESET = 1000;

/** @brief Share of 20000 decisions that accept a local optimum of the given cost over an incumbent of cost 1000. */
double acceptanceRate(double candidateCost, double progress, int iterationsSinceReset) {
    constexpr int DRAWS = 20000;
    RNG rng(42);
    AnnealingAcceptance acceptance(rng);

    int accepted = 0;
    for (int i = 0; i < DRAWS; ++i) {
        accepted += acceptance.accepts({candidateCost, 0}, {BEST_COST, 0}, BEST_COST, progress, iterationsSinceReset);
    }
    return static_cast<double>(accepted) / DRAWS;
}
}  // namespace

TEST(AnnealingAcceptance, ViolationDominatesCost) {
    RNG rng(42);
    AnnealingAcceptance acceptance(rng);

    // The hottest state of the rule, where a worse cost alone would often be accepted
    for (int i = 0; i < 1000; ++i) {
        EXPECT_TRUE(acceptance.accepts({9999.0, 1}, {1000.0, 2}, BEST_COST, 0.0, 0));
        EXPECT_FALSE(acceptance.accepts({500.0, 2}, {1000.0, 1}, BEST_COST, 0.0, 0));
    }
}

TEST(AnnealingAcceptance, AlwaysAcceptsACostThatIsNotWorse) {
    // The coldest state of the rule
    EXPECT_DOUBLE_EQ(acceptanceRate(999.0, 1.0, LONG_AFTER_RESET), 1.0);
    EXPECT_DOUBLE_EQ(acceptanceRate(BEST_COST, 1.0, LONG_AFTER_RESET), 1.0);
}

TEST(AnnealingAcceptance, DrawsOnlyForAWorseCost) {
    RNG rng(42);
    RNG untouched(42);
    AnnealingAcceptance acceptance(rng);

    acceptance.accepts({900.0, 0}, {1000.0, 0}, BEST_COST, 0.5, LONG_AFTER_RESET);
    acceptance.accepts({1000.0, 0}, {1000.0, 0}, BEST_COST, 0.5, LONG_AFTER_RESET);
    acceptance.accepts({1100.0, 0}, {1000.0, 1}, BEST_COST, 0.5, LONG_AFTER_RESET);
    EXPECT_EQ(rng.getRandomInt(1000000), untouched.getRandomInt(1000000));
}

TEST(AnnealingAcceptance, CoolsFromTheInitialToTheFinalTemperature) {
    EXPECT_DOUBLE_EQ(AnnealingAcceptance::temperature(BEST_COST, 0.0, LONG_AFTER_RESET), 4.0);
    EXPECT_NEAR(AnnealingAcceptance::temperature(BEST_COST, 1.0, LONG_AFTER_RESET), 0.01, 1e-12);

    double previous = AnnealingAcceptance::temperature(BEST_COST, 0.0, LONG_AFTER_RESET);
    for (const double progress : {0.1, 0.3, 0.5, 0.7, 0.9, 1.0}) {
        const double current = AnnealingAcceptance::temperature(BEST_COST, progress, LONG_AFTER_RESET);
        EXPECT_LT(current, previous);
        previous = current;
    }
}

TEST(AnnealingAcceptance, ReheatsForAFewIterationsAfterAReset) {
    const double normal = AnnealingAcceptance::temperature(BEST_COST, 0.5, 20);
    EXPECT_DOUBLE_EQ(AnnealingAcceptance::temperature(BEST_COST, 0.5, 0), 2.0 * normal);
    EXPECT_DOUBLE_EQ(AnnealingAcceptance::temperature(BEST_COST, 0.5, 7), 2.0 * normal);
    EXPECT_DOUBLE_EQ(AnnealingAcceptance::temperature(BEST_COST, 0.5, 8), 1.5 * normal);
    EXPECT_DOUBLE_EQ(AnnealingAcceptance::temperature(BEST_COST, 0.5, 19), 1.5 * normal);
}

TEST(AnnealingAcceptance, AcceptsAWorseCostWithTheAnnealingProbability) {
    // T is 4 at the start of the run, so an increase of 4 is accepted with probability exp(-1)
    EXPECT_NEAR(acceptanceRate(1004.0, 0.0, LONG_AFTER_RESET), std::exp(-1.0), 0.015);
    EXPECT_NEAR(acceptanceRate(1004.0, 0.0, 0), std::exp(-0.5), 0.015);
    EXPECT_DOUBLE_EQ(acceptanceRate(1004.0, 1.0, LONG_AFTER_RESET), 0.0);
}
