#include <data/Data.h>
#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <vector>

class DataTest : public ::testing::Test {
   protected:
    std::string testInstancePath = "/home/gosoares/dev/2EVRP/instances/Set2a/E-n22-k4-s6-17.dat";

    void SetUp() override {}
    void TearDown() override {}
};

TEST_F(DataTest, LoadsInstanceCorrectly) {
    // Load the instance data
    Data data = Data::fromFile(testInstancePath);

    // Test first echelon data
    EXPECT_EQ(data.feData.nbSources, 1);
    EXPECT_EQ(data.feData.nbDestinations, 2);
    EXPECT_EQ(data.feData.nbVehicles, 3);
    EXPECT_EQ(data.feData.vehicleCapacity, 15000);

    // Test second echelon data
    EXPECT_EQ(data.seData.nbSources, 2);
    EXPECT_EQ(data.seData.nbDestinations, 21);
    EXPECT_EQ(data.seData.nbVehicles, 4);
    EXPECT_EQ(data.seData.maxVehiclesPerSource, 4);
    EXPECT_EQ(data.seData.vehicleCapacity, 6000);

    // Test satellites count
    EXPECT_EQ(data.nbSatellites, 2);
    EXPECT_EQ(data.nbCustomers, 21);

    // Test a few customer demands
    EXPECT_EQ(data.seData.demands[3], 1100);  // First customer (index 3)
    EXPECT_EQ(data.seData.demands[4], 700);   // Second customer (index 4)
    EXPECT_EQ(data.seData.demands[5], 800);   // Third customer (index 5)
    EXPECT_EQ(data.seData.demands[23], 700);  // Last customer (index 23)

    // Test distance calculations
    // Verify coordinates were properly read by testing some distance values
    // Distance from depot (0) to first satellite (1)
    double depotToSat1Dist = data.feData.distances[0][1];
    EXPECT_NEAR(depotToSat1Dist, 31.0, 0.5);

    // Distance between two customers (indices 3 and 4)
    double customerDist = data.seData.distances[3][4];
    EXPECT_NEAR(customerDist, 8.5, 0.5);
}

TEST_F(DataTest, ThrowsOnInvalidFilePath) {
    // Attempt to load a non-existent file
    std::string invalidPath = "invalid/path/to/file.dat";
    EXPECT_THROW(Data::fromFile(invalidPath), std::runtime_error);
}
