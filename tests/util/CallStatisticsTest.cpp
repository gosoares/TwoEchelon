#include "util/CallStatistics.h"

#include <gtest/gtest.h>

#include <chrono>

TEST(CallStatistics, CountsEveryCallAndTimesASample) {
    CallStatistics statistics;
    const int nbCalls = 2 * CallStatistics::SAMPLE_PERIOD + 1;
    int executed = 0;
    for (int i = 0; i < nbCalls; ++i) {
        const bool success = i % 2 == 0;
        EXPECT_EQ(statistics.measure([&] { ++executed; return success; }), success);
    }
    EXPECT_EQ(executed, nbCalls);
    EXPECT_EQ(statistics.calls, nbCalls);
    EXPECT_EQ(statistics.successes, CallStatistics::SAMPLE_PERIOD + 1);
    EXPECT_EQ(statistics.timedCalls, 3);  // calls 0, 61 and 122
}

TEST(CallStatistics, EstimatesTheTimeOfAllCallsFromTheTimedOnes) {
    CallStatistics statistics;
    EXPECT_DOUBLE_EQ(statistics.estimatedMs(), 0.0);

    statistics.calls = 610;
    statistics.timedCalls = 10;
    statistics.timed = std::chrono::milliseconds(5);
    EXPECT_DOUBLE_EQ(statistics.estimatedMs(), 305.0);
}

TEST(CallStatistics, KeepsTheEchelonsApart) {
    EchelonCallStatistics statistics;
    statistics.of<int>().calls = 3;
    statistics.of<FeVertex>().calls = 5;
    EXPECT_EQ(statistics.se.calls, 3);
    EXPECT_EQ(statistics.fe.calls, 5);
}

TEST(MemoStatistics, RecordReturnsWhetherTheEntryWasFound) {
    MemoStatistics statistics;
    EXPECT_TRUE(statistics.record(true));
    EXPECT_FALSE(statistics.record(false));
    EXPECT_FALSE(statistics.record(false));
    EXPECT_EQ(statistics.lookups, 3);
    EXPECT_EQ(statistics.hits, 1);
}
