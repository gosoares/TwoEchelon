#include <gtest/gtest.h>

#include "algos/destroy/DestroyAlgo.h"
#include "algos/perturbation/DestroyAndRepairAlgo.h"
#include "algos/repair/IRepairAlgo.h"
#include "data/Data.h"
#include "data/SearchContext.h"

// Mock classes
struct MockDestroyAlgo : public DestroyAlgo {
    std::vector<int> destroy(const EchelonData& data, SearchContext& context, EchelonSolution<int>& solution
    ) override {
        // Record call
        lastCalledEchelon = "SE";
        lastData = &data;
        lastSeSolution = &solution;

        // Return predefined vertices
        return seVerticesToReturn;
    }

    std::vector<FeVertex> destroy(
        const EchelonData& data, SearchContext& context, EchelonSolution<FeVertex>& solution
    ) override {
        // Record call
        lastCalledEchelon = "FE";
        lastData = &data;
        lastFeSolution = &solution;

        // Return predefined vertices
        return feVerticesToReturn;
    }

    // Inspection members
    std::string lastCalledEchelon;
    const EchelonData* lastData = nullptr;
    EchelonSolution<FeVertex>* lastFeSolution = nullptr;
    EchelonSolution<int>* lastSeSolution = nullptr;

    // Predefined return values
    std::vector<int> seVerticesToReturn;
    std::vector<FeVertex> feVerticesToReturn;
};

struct MockRepairAlgo : public IRepairAlgo {
    void repair(
        EchelonSolution<FeVertex>& solution,
        const EchelonData& data,
        const SearchContext& context,
        const std::vector<int>& demands
    ) override {
        // Record call
        lastCalledEchelon = "FE";
        lastFeSolution = &solution;
        lastData = &data;
        lastDemands = demands;  // Store copy of demands
    }

    void repair(
        EchelonSolution<int>& solution,
        const EchelonData& data,
        const SearchContext& context,
        const std::vector<int>& demands
    ) override {
        // Record call
        lastCalledEchelon = "SE";
        lastSeSolution = &solution;
        lastData = &data;
        lastDemands = demands;  // Store copy of demands
        lastBarredSatellite = context.barredSatellite;
    }

    // Required stub implementations (not virtual)
    Solution construct(const Data&, const SearchContext&) { return Solution(1); }
    void completeRepair(Solution&, const Data&, const SearchContext&) {}
    void reconstructFirstEchelon(Solution&, const Data&, const SearchContext&) {}

    // Inspection members
    std::string lastCalledEchelon;
    const EchelonData* lastData = nullptr;
    EchelonSolution<FeVertex>* lastFeSolution = nullptr;
    EchelonSolution<int>* lastSeSolution = nullptr;
    std::vector<int> lastDemands;  // Store full demands vector
    int lastBarredSatellite = -1;
};

class DestroyAndRepairAlgoTest : public ::testing::Test {
   protected:
    static EchelonData createSimpleData() {
        // Create minimal data just for testing
        std::vector<std::vector<double>> dist = {{0, 1}, {1, 0}};
        std::vector<int> demands = {0, 10};  // Only vertex 1 has demand
        auto sources = std::views::iota(0, 1);
        auto destinations = std::views::iota(1, 2);
        return EchelonData(1, 1, 1, 1, 20, std::move(dist), std::move(demands), sources, destinations, 1);
    }

    // Test instance members
    MockDestroyAlgo destroyAlgo;
    MockRepairAlgo repairAlgo;
    DestroyAndRepairAlgo perturbAlgo;
    SearchContext context;
    const EchelonData data;
    EchelonSolution<FeVertex> feSolution;
    EchelonSolution<int> seSolution;

    DestroyAndRepairAlgoTest()
        : destroyAlgo()
        , repairAlgo()
        , perturbAlgo(destroyAlgo, repairAlgo)
        , context(std::ranges::iota_view{1, 2}, 50)
        , data(createSimpleData())
        , feSolution()
        , seSolution() {}
};

TEST_F(DestroyAndRepairAlgoTest, FirstEchelonPerturbationPassesCorrectDemands) {
    // Setup return value for destroy
    destroyAlgo.feVerticesToReturn = {FeVertex(1, 15)};  // Vertex 1 with demand 15

    // Execute perturbation
    perturbAlgo.perturb(feSolution, context, data);

    // Verify destroy was called with right arguments
    EXPECT_EQ(destroyAlgo.lastCalledEchelon, "FE");
    EXPECT_EQ(destroyAlgo.lastData, &data);
    EXPECT_EQ(destroyAlgo.lastFeSolution, &feSolution);

    // Verify repair was called with right arguments and demands
    EXPECT_EQ(repairAlgo.lastCalledEchelon, "FE");
    EXPECT_EQ(repairAlgo.lastData, &data);
    EXPECT_EQ(repairAlgo.lastFeSolution, &feSolution);

    // Verify demands - should be updated with removed vertex's demand
    ASSERT_EQ(repairAlgo.lastDemands.size(), data.demands.size());
    EXPECT_EQ(repairAlgo.lastDemands[1], 15);  // Vertex 1 should have demand 15
}

TEST_F(DestroyAndRepairAlgoTest, SecondEchelonPerturbationPassesCorrectDemands) {
    // Setup return value for destroy
    destroyAlgo.seVerticesToReturn = {1};  // Remove vertex 1

    // Execute perturbation
    perturbAlgo.perturb(seSolution, context, data);

    // Verify destroy was called with right arguments
    EXPECT_EQ(destroyAlgo.lastCalledEchelon, "SE");
    EXPECT_EQ(destroyAlgo.lastData, &data);
    EXPECT_EQ(destroyAlgo.lastSeSolution, &seSolution);

    // Verify repair was called with right arguments and demands
    EXPECT_EQ(repairAlgo.lastCalledEchelon, "SE");
    EXPECT_EQ(repairAlgo.lastData, &data);
    EXPECT_EQ(repairAlgo.lastSeSolution, &seSolution);

    // Verify demands - should be updated with original demand from data
    ASSERT_EQ(repairAlgo.lastDemands.size(), data.demands.size());
    EXPECT_EQ(repairAlgo.lastDemands[1], 10);  // Vertex 1 should have original demand 10
}

TEST_F(DestroyAndRepairAlgoTest, BarsASatelliteForOneRepairOnly) {
    context.barredSatellite = 1;  // as set by the ruin
    perturbAlgo.perturb(seSolution, context, data);
    EXPECT_EQ(repairAlgo.lastBarredSatellite, 1);
    EXPECT_EQ(context.barredSatellite, -1);
}
