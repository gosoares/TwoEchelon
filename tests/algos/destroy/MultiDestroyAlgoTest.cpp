#include <gtest/gtest.h>

#include "algos/destroy/MultiDestroyAlgo.h"
#include "data/Data.h"
#include "util/RNG.h"

/**
 * Mock destroy algorithm that returns a predefined set of vertices
 */
struct MockDestroyAlgo : public DestroyAlgo {
    std::vector<int> seResult;       // Result for second echelon
    std::vector<FeVertex> feResult;  // Result for first echelon

    explicit MockDestroyAlgo(std::vector<int> seResult = {}, std::vector<FeVertex> feResult = {})
        : seResult(std::move(seResult))
        , feResult(std::move(feResult)) {}

    std::vector<int> destroy(
        [[maybe_unused]] const EchelonData& data,
        [[maybe_unused]] SearchContext& context,
        [[maybe_unused]] EchelonSolution<int>& solution
    ) override {
        return seResult;
    }

    std::vector<FeVertex> destroy(
        [[maybe_unused]] const EchelonData& data,
        [[maybe_unused]] SearchContext& context,
        [[maybe_unused]] EchelonSolution<FeVertex>& solution
    ) override {
        return feResult;
    }
};

class MultiDestroyAlgoTest : public ::testing::Test {
   protected:
    // Initialize test data in the constructor
    MultiDestroyAlgoTest()
        : data(initData())
        , context(std::ranges::iota_view{1, 6}, 50) {}

    static EchelonData initData() {
        // Simple data with 1 depot (0), 2 satellites (1-2), and 3 customers (3-5)
        const int nbSources = 1;
        const int nbDestinations = 5;
        const int nbVehicles = 3;
        const int maxVehiclesPerSource = 2;
        const int vehicleCapacity = 100;

        // Simple distance matrix
        std::vector<std::vector<double>> distances(6, std::vector<double>(6, 1.0));

        // Simple demands (0 for depot and satellites, 10 for customers)
        std::vector<int> demands(6, 0);
        demands[3] = demands[4] = demands[5] = 10;

        return EchelonData(
            nbSources,
            nbDestinations,
            nbVehicles,
            maxVehiclesPerSource,
            vehicleCapacity,
            std::move(distances),
            std::move(demands),
            std::views::iota(0, nbSources),
            std::views::iota(1, nbDestinations + 1)
        );
    }

    const EchelonData data;
    SearchContext context;
};

TEST_F(MultiDestroyAlgoTest, EmptySolution) {
    // Create mock destroy algorithms that return empty results
    MockDestroyAlgo algo1;
    MockDestroyAlgo algo2;

    std::vector<std::reference_wrapper<DestroyAlgo>> algos{algo1, algo2};
    MultiDestroyAlgo multiDestroy(std::move(algos));

    EchelonSolution<int> solution;

    auto removed = multiDestroy.destroy(data, context, solution);
    EXPECT_TRUE(removed.empty());
}

TEST_F(MultiDestroyAlgoTest, CombinesResults) {
    // First mock returns vertices 1,2
    MockDestroyAlgo algo1({1, 2});
    // Second mock returns vertices 3,4
    MockDestroyAlgo algo2({3, 4});

    std::vector<std::reference_wrapper<DestroyAlgo>> algos{algo1, algo2};
    MultiDestroyAlgo multiDestroy(std::move(algos));

    EchelonSolution<int> solution;
    auto removed = multiDestroy.destroy(data, context, solution);

    // Should combine results from both algorithms
    EXPECT_EQ(removed.size(), 4);
    EXPECT_TRUE(std::find(removed.begin(), removed.end(), 1) != removed.end());
    EXPECT_TRUE(std::find(removed.begin(), removed.end(), 2) != removed.end());
    EXPECT_TRUE(std::find(removed.begin(), removed.end(), 3) != removed.end());
    EXPECT_TRUE(std::find(removed.begin(), removed.end(), 4) != removed.end());
}

TEST_F(MultiDestroyAlgoTest, AppliesInOrder) {
    // Create mock algorithms that return different results
    MockDestroyAlgo algo1({1});
    MockDestroyAlgo algo2({2});
    MockDestroyAlgo algo3({3});

    // Test different orderings
    std::vector<std::reference_wrapper<DestroyAlgo>> order1{algo1, algo2, algo3};
    std::vector<std::reference_wrapper<DestroyAlgo>> order2{algo3, algo2, algo1};

    MultiDestroyAlgo multiDestroy1(std::move(order1));
    MultiDestroyAlgo multiDestroy2(std::move(order2));

    EchelonSolution<int> solution;

    // Results should preserve the order of operations
    auto removed1 = multiDestroy1.destroy(data, context, solution);
    ASSERT_EQ(removed1.size(), 3);
    EXPECT_EQ(removed1[0], 1);  // First algo's result
    EXPECT_EQ(removed1[1], 2);  // Second algo's result
    EXPECT_EQ(removed1[2], 3);  // Third algo's result

    auto removed2 = multiDestroy2.destroy(data, context, solution);
    ASSERT_EQ(removed2.size(), 3);
    EXPECT_EQ(removed2[0], 3);  // First algo's result
    EXPECT_EQ(removed2[1], 2);  // Second algo's result
    EXPECT_EQ(removed2[2], 1);  // Third algo's result
}

TEST_F(MultiDestroyAlgoTest, FirstEchelonDestroy) {
    // Create mock algorithms that return FeVertex objects
    MockDestroyAlgo algo1({}, {FeVertex{1, 10}, FeVertex{2, 20}});
    MockDestroyAlgo algo2({}, {FeVertex{3, 30}});

    std::vector<std::reference_wrapper<DestroyAlgo>> algos{algo1, algo2};
    MultiDestroyAlgo multiDestroy(std::move(algos));

    EchelonSolution<FeVertex> solution;
    auto removed = multiDestroy.destroy(data, context, solution);

    ASSERT_EQ(removed.size(), 3);
    EXPECT_EQ(removed[0].id, 1);
    EXPECT_EQ(removed[0].demand, 10);
    EXPECT_EQ(removed[1].id, 2);
    EXPECT_EQ(removed[1].demand, 20);
    EXPECT_EQ(removed[2].id, 3);
    EXPECT_EQ(removed[2].demand, 30);
}

TEST_F(MultiDestroyAlgoTest, SatelliteOperatorSuppressesCustomerDestroy) {
    // [0]=route, [1]=closeSat, [2]=openSat, [3]=string, [4]=redistribute
    MockDestroyAlgo routeOp({10});
    MockDestroyAlgo closeSatOp({20});
    MockDestroyAlgo openSatOp({});
    MockDestroyAlgo stringOp({30});
    MockDestroyAlgo redistributeOp({});

    std::vector<std::reference_wrapper<DestroyAlgo>> algos{routeOp, closeSatOp, openSatOp, stringOp, redistributeOp};
    MultiDestroyAlgo multiDestroy(std::move(algos));
    EchelonSolution<int> solution;

    // Low stagnation: satellite op fires => customer ops are suppressed.
    context.iterationsWithoutImprovement = 10;
    auto removedLow = multiDestroy.destroy(data, context, solution);
    ASSERT_EQ(removedLow.size(), 1);
    EXPECT_EQ(removedLow[0], 20);

    // High stagnation (>= 150): satellite op fires => string op [3] is appended as well.
    context.iterationsWithoutImprovement = 150;
    auto removedHigh = multiDestroy.destroy(data, context, solution);
    ASSERT_EQ(removedHigh.size(), 2);
    EXPECT_EQ(removedHigh[0], 20);
    EXPECT_EQ(removedHigh[1], 30);
}

TEST_F(MultiDestroyAlgoTest, GracePeriodForcesStringOnly) {
    // [0]=route, [1]=closeSat, [2]=openSat, [3]=string, [4]=redistribute
    MockDestroyAlgo routeOp({10});
    MockDestroyAlgo closeSatOp({});
    MockDestroyAlgo openSatOp({});
    MockDestroyAlgo stringOp({30});
    MockDestroyAlgo redistributeOp({});

    std::vector<std::reference_wrapper<DestroyAlgo>> algos{routeOp, closeSatOp, openSatOp, stringOp, redistributeOp};
    MultiDestroyAlgo multiDestroy(std::move(algos));
    EchelonSolution<int> solution;

    context.iterationsSinceGraceTrigger = 0;  // Inside grace period (grace = 50)
    context.iterationsWithoutImprovement = 5;
    for (int iter = 0; iter < 15; ++iter) {
        auto removed = multiDestroy.destroy(data, context, solution);
        ASSERT_EQ(removed.size(), 1);
        EXPECT_EQ(removed[0], 30);
    }
}

TEST_F(MultiDestroyAlgoTest, ExtraOperatorsAppendedAfterCoreFive) {
    MockDestroyAlgo routeOp({});
    MockDestroyAlgo closeSatOp({20});
    MockDestroyAlgo openSatOp({});
    MockDestroyAlgo stringOp({30});
    MockDestroyAlgo redistributeOp({});
    MockDestroyAlgo extraOp({40});

    std::vector<std::reference_wrapper<DestroyAlgo>> algos{
        routeOp, closeSatOp, openSatOp, stringOp, redistributeOp, extraOp
    };
    MultiDestroyAlgo multiDestroy(std::move(algos));
    EchelonSolution<int> solution;

    context.iterationsWithoutImprovement = 0;
    auto removed = multiDestroy.destroy(data, context, solution);
    ASSERT_EQ(removed.size(), 2);
    EXPECT_EQ(removed[0], 20);
    EXPECT_EQ(removed[1], 40);
}

TEST_F(MultiDestroyAlgoTest, RedistributionReplacesTheCustomerLevelRuin) {
    MockDestroyAlgo routeOp({10});
    MockDestroyAlgo closeSatOp({});
    MockDestroyAlgo openSatOp({});
    MockDestroyAlgo stringOp({30});
    MockDestroyAlgo redistributeOp({40});
    MultiDestroyAlgo multiDestroy({routeOp, closeSatOp, openSatOp, stringOp, redistributeOp});
    EchelonSolution<int> solution;
    context.iterationsSinceGraceTrigger = 100;

    for (const int stagnation : {0, 150}) {
        context.iterationsWithoutImprovement = stagnation;
        EXPECT_EQ(multiDestroy.destroy(data, context, solution), std::vector<int>{40});
        EXPECT_EQ(context.ruinOperators, 1u << 4);
    }

    // A satellite-level ruin leaves no room for it
    closeSatOp.seResult = {20};
    context.iterationsWithoutImprovement = 0;
    EXPECT_EQ(multiDestroy.destroy(data, context, solution), std::vector<int>{20});
}

TEST_F(MultiDestroyAlgoTest, MarksOnlyTheOperatorsThatRemovedVertices) {
    MockDestroyAlgo first({3});
    MockDestroyAlgo second({});
    MockDestroyAlgo third({4, 5});
    MultiDestroyAlgo algo({first, second, third});
    EchelonSolution<int> solution;

    context.ruinOperators = 1u << 7;  // left over from an earlier perturbation
    algo.destroy(data, context, solution);
    EXPECT_EQ(context.ruinOperators, (1u << 0) | (1u << 2));
}
