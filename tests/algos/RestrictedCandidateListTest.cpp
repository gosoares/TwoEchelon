#include <gtest/gtest.h>

#include <stdexcept>
#include <string>

#include "algos/RestrictedCandidateList.h"
#include "util/RNG.h"

class RestrictedCandidateListTest : public ::testing::Test {
   protected:
    RNG rng{42};  // Fixed seed for reproducibility
};

TEST_F(RestrictedCandidateListTest, ConstructorAndBasicOperations) {
    RestrictedCandidateList<int, std::string> rcl(this->rng, 0.2);
    EXPECT_TRUE(rcl.empty());
    EXPECT_EQ(rcl.size(), 0);

    rcl.reserve(5);
    rcl.push(1, "first");
    EXPECT_FALSE(rcl.empty());
    EXPECT_EQ(rcl.size(), 1);

    rcl.clear();
    EXPECT_TRUE(rcl.empty());
    EXPECT_EQ(rcl.size(), 0);
}

TEST_F(RestrictedCandidateListTest, SelectFromEmpty) {
    RestrictedCandidateList<int, std::string> rcl(this->rng, 0.2);
    EXPECT_THROW(rcl.select(), std::runtime_error);
}

TEST_F(RestrictedCandidateListTest, SelectSingleElement) {
    RestrictedCandidateList<int, std::string> rcl(this->rng, 0.2);
    rcl.push(1, "first");
    EXPECT_EQ(rcl.select(), "first");
}

TEST_F(RestrictedCandidateListTest, SelectFromMultipleElements) {
    RestrictedCandidateList<int, std::string> rcl(this->rng, 0.5);  // Consider top 50%

    // Add elements with different costs
    rcl.push(3, "third");
    rcl.push(1, "first");
    rcl.push(2, "second");
    rcl.push(4, "fourth");

    // With alpha = 0.5 and 4 elements, should only select from top 2 elements
    for (int i = 0; i < 10; i++) {  // Run multiple times to ensure consistency
        std::string selected = rcl.select();
        EXPECT_TRUE(selected == "first" || selected == "second")
            << "Selected value '" << selected << "' is not in the top 50%";
    }
}

TEST_F(RestrictedCandidateListTest, GreedySelection) {
    RestrictedCandidateList<int, std::string> rcl(this->rng, 0.0);  // Pure greedy

    // Add elements with different costs
    rcl.push(3, "third");
    rcl.push(1, "first");
    rcl.push(2, "second");

    // Should always select the best (lowest cost) element
    for (int i = 0; i < 10; i++) {  // Run multiple times to ensure consistency
        EXPECT_EQ(rcl.select(), "first") << "Greedy selection did not pick lowest cost element";
    }
}

TEST_F(RestrictedCandidateListTest, FullRandomSelection) {
    RestrictedCandidateList<int, std::string> rcl(this->rng, 1.0);  // Pure random

    rcl.push(3, "third");
    rcl.push(1, "first");
    rcl.push(2, "second");

    bool foundFirst = false, foundSecond = false, foundThird = false;

    // Run multiple times to ensure we get different selections
    for (int i = 0; i < 30; i++) {
        std::string selected = rcl.select();
        if (selected == "first") foundFirst = true;
        if (selected == "second") foundSecond = true;
        if (selected == "third") foundThird = true;
    }

    EXPECT_TRUE(foundFirst && foundSecond && foundThird)
        << "Full random selection did not select all possible elements";
}

TEST_F(RestrictedCandidateListTest, CustomType) {
    // Test with custom types for both Cost and Value
    struct CustomCost {
        int value;
        bool operator<(const CustomCost& other) const { return value < other.value; }
    };

    struct CustomValue {
        std::string data;
        bool operator==(const CustomValue& other) const { return data == other.data; }
    };

    RestrictedCandidateList<CustomCost, CustomValue> rcl(this->rng, 0.5);
    rcl.push({2}, {"second"});
    rcl.push({1}, {"first"});
    rcl.push({3}, {"third"});

    // Should select from top 50% (first and second)
    CustomValue selected = rcl.select();
    EXPECT_TRUE(selected == CustomValue{"first"} || selected == CustomValue{"second"})
        << "Selected value '" << selected.data << "' is not in the top 50%";
}

TEST_F(RestrictedCandidateListTest, AlphaBoundaryConditions) {
    RestrictedCandidateList<int, std::string> rcl(this->rng, 0.1);  // Very small alpha

    for (int i = 0; i < 10; i++) {
        rcl.push(i, "value" + std::to_string(i));
    }

    // With 10 elements and alpha = 0.1, should only select from first element
    EXPECT_EQ(rcl.select(), "value0") << "Did not select minimum cost element with small alpha";
}
