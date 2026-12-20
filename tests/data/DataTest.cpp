#include <data/Data.h>
#include <gtest/gtest.h>

#include <string>
#include <vector>

class DataTest : public ::testing::Test {
   protected:
    std::string testInstancePath = std::string(PROJECT_ROOT) + "/instances/Set2a/E-n22-k4-s6-17.dat";

    void SetUp() override {}
    void TearDown() override {}
};

TEST_F(DataTest, LoadsInstanceCorrectly) {
    // Load the instance data
    Data data = Data::fromFile(testInstancePath);

    // Test first echelon data
    EXPECT_EQ(data.fe.nbSources, 1);
    EXPECT_EQ(data.fe.nbDestinations, 2);
    EXPECT_EQ(data.fe.nbVehicles, 3);
    EXPECT_EQ(data.fe.vehicleCapacity, 15000);

    // Test second echelon data
    EXPECT_EQ(data.se.nbSources, 2);
    EXPECT_EQ(data.se.nbDestinations, 21);
    EXPECT_EQ(data.se.nbVehicles, 4);
    EXPECT_EQ(data.se.maxVehiclesPerSource, 4);
    EXPECT_EQ(data.se.vehicleCapacity, 6000);

    // Test satellites count
    EXPECT_EQ(data.nbSatellites, 2);
    EXPECT_EQ(data.nbCustomers, 21);

    // Test a few customer demands
    EXPECT_EQ(data.se.demands[3], 1100);  // First customer (index 3)
    EXPECT_EQ(data.se.demands[4], 700);   // Second customer (index 4)
    EXPECT_EQ(data.se.demands[5], 800);   // Third customer (index 5)
    EXPECT_EQ(data.se.demands[23], 700);  // Last customer (index 23)

    // Test distance calculations
    // Verify coordinates were properly read by testing some distance values
    // Distance from depot (0) to first satellite (1)
    double depotToSat1Dist = data.fe.distances[0][1];
    EXPECT_NEAR(depotToSat1Dist, 31.0, 0.5);

    // Distance between two customers (indices 3 and 4)
    double customerDist = data.se.distances[3][4];
    EXPECT_NEAR(customerDist, 8.5, 0.5);
}

TEST_F(DataTest, Set7DropsLastTwoCustomerRecords) {
    // The Set7 files list 101, 201 and 301 customer records; the last two are not part of the instance
    const std::string root = std::string(PROJECT_ROOT) + "/instances/Set7/";
    EXPECT_EQ(Data::fromFile(root + "2e-100-5-1c.dat").nbCustomers, 99);
    EXPECT_EQ(Data::fromFile(root + "2e-200-10-1c.dat").nbCustomers, 199);
    EXPECT_EQ(Data::fromFile(root + "2e-300-10-1a.dat").nbCustomers, 299);
}

TEST_F(DataTest, OtherSetsKeepAllCustomerRecords) {
    // Only Set7 is trimmed: E-n22-k4-s6-17 (Set2a) keeps its 21 customers
    EXPECT_EQ(Data::fromFile(testInstancePath).nbCustomers, 21);
}

TEST_F(DataTest, ThrowsOnInvalidFilePath) {
    // Attempt to load a non-existent file
    std::string invalidPath = "invalid/path/to/file.dat";
    EXPECT_THROW(Data::fromFile(invalidPath), std::runtime_error);
}
