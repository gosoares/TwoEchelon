#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <vector>

#include "util/FlatU64Set.h"

namespace {
uint64_t mixKey(uint64_t x) {
    x ^= x >> 33;
    x *= 0xff51afd7ed558ccdULL;
    x ^= x >> 33;
    x *= 0xc4ceb9fe1a85ec53ULL;
    x ^= x >> 33;
    return x;
}
}  // namespace

TEST(FlatU64Set, EmptySetContainsNothing) {
    FlatU64Set set;
    EXPECT_EQ(set.count, 0u);
    EXPECT_FALSE(set.contains(0));
    EXPECT_FALSE(set.contains(42));
    EXPECT_FALSE(set.contains(std::numeric_limits<uint64_t>::max()));
}

TEST(FlatU64Set, InsertContainsAndDuplicates) {
    FlatU64Set set;
    set.insert(0);
    set.insert(1);
    set.insert(123456789ULL);
    set.insert(123456789ULL);

    EXPECT_EQ(set.count, 3u);
    EXPECT_TRUE(set.contains(0));
    EXPECT_TRUE(set.contains(1));
    EXPECT_TRUE(set.contains(123456789ULL));
    EXPECT_FALSE(set.contains(999999ULL));
}

TEST(FlatU64Set, WrapKeyUint64MaxIsStoredAndFound) {
    FlatU64Set set;
    const uint64_t maxKey = std::numeric_limits<uint64_t>::max();
    set.insert(maxKey);
    EXPECT_EQ(set.count, 1u);
    EXPECT_TRUE(set.contains(maxKey));
    EXPECT_FALSE(set.contains(42));
}

TEST(FlatU64Set, GrowPreservesAllKeysAcrossRehashes) {
    FlatU64Set set;
    constexpr size_t N = 10000;
    std::vector<uint64_t> keys;
    keys.reserve(N);
    for (size_t i = 0; i < N; ++i) {
        uint64_t k = mixKey(static_cast<uint64_t>(i + 1));
        keys.push_back(k);
        set.insert(k);
    }

    EXPECT_EQ(set.count, N);
    for (uint64_t k : keys) {
        EXPECT_TRUE(set.contains(k));
    }
    EXPECT_FALSE(set.contains(mixKey(N + 1000)));
}

TEST(FlatU64Set, ClearResetsSet) {
    FlatU64Set set;
    for (uint64_t i = 1; i <= 50; ++i) set.insert(mixKey(i));
    EXPECT_EQ(set.count, 50u);

    set.clear();
    EXPECT_EQ(set.count, 0u);
    EXPECT_EQ(set.mask, 0u);
    EXPECT_FALSE(set.contains(mixKey(1)));

    set.insert(mixKey(7));
    EXPECT_EQ(set.count, 1u);
    EXPECT_TRUE(set.contains(mixKey(7)));
}
