#include "Data.h"

#include <cassert>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <numeric>
#include <regex>
#include <sstream>
#include <stdexcept>

/**
 * Instance file format (lines starting with '!' and empty lines are comments and skipped).
 * Four data lines, in this order:
 *  1. First-echelon vehicles ("Trucks"): total number, capacity, cost per distance, fixed cost.
 *  2. Second-echelon vehicles ("CityFreighters"): max per satellite, total number, capacity, cost per distance,
 *     fixed cost.
 *  3. Depot followed by the satellites: whitespace-separated "x,y" tokens (depot first).
 *  4. Customers: whitespace-separated "x,y,demand" tokens.
 *
 * Cost per distance must be 1 and the fixed cost 0 on both echelons (checked with `assert`, so only in builds
 * without NDEBUG): the objective is plain total Euclidean distance. Distances are kept as unrounded doubles;
 * demands are rounded to integers. Vehicle capacities are truncated to int.
 *
 * Set7 files (read from a directory named "Set7") list 101, 201 or 301 customer records, but the published
 * reference solutions (Marques et al. 2020) leave the last two records unserved. Those two records are dropped
 * here, so the instances have 99, 199 and 299 customers and costs are comparable with the published values.
 * Every other set is read as is.
 *
 * Vertex numbering (shared by both echelons): depot 0, satellites 1..nbSatellites, customers after them.
 */
Data Data::fromFile(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        throw std::runtime_error("Could not open file: " + path);
    }

    // Next line that is neither empty nor a '!' comment ("" at end of file)
    auto getCleanLine = [](std::ifstream& f) -> std::string {
        std::string line;
        while (std::getline(f, line)) {
            if (line.empty() || line[0] == '!') continue;
            return line;
        }
        return "";
    };

    // Splits "a,b,c" into doubles
    auto parseCommaLine = [](const std::string& line) -> std::vector<double> {
        std::vector<double> values;
        std::istringstream stream(line);
        std::string item;
        while (std::getline(stream, item, ',')) {
            values.push_back(std::stod(item));
        }
        return values;
    };

    // Read L1 vehicles data
    auto l1Values = parseCommaLine(getCleanLine(file));
    assert(l1Values.size() == 4);
    int nbFeVehicles = static_cast<int>(l1Values[0]);
    int feVehicleCapacity = static_cast<int>(l1Values[1]);
    double l1CostPerDistance = l1Values[2];
    double l1FixedCost = l1Values[3];
    assert(l1CostPerDistance == 1.0 && l1FixedCost == 0.0);

    // Read L2 vehicles data
    auto l2Values = parseCommaLine(getCleanLine(file));
    assert(l2Values.size() == 5);
    int maxVehiclesPerSatellite = static_cast<int>(l2Values[0]);
    int nbL2Vehicles = static_cast<int>(l2Values[1]);
    int seVehicleCapacity = static_cast<int>(l2Values[2]);
    double l2CostPerDistance = l2Values[3];
    double l2FixedCost = l2Values[4];
    assert(l2CostPerDistance == 1.0 && l2FixedCost == 0.0);

    // Read network data
    std::vector<double> coordsX, coordsY;
    std::string data;

    // Read depot and satellites coordinates (the first token is the depot)
    std::istringstream depotStream(getCleanLine(file));
    while (depotStream >> data) {
        auto values = parseCommaLine(data);
        assert(values.size() == 2);
        coordsX.push_back(values[0]);
        coordsY.push_back(values[1]);
    }
    int nbSatellites = coordsX.size() - 1;  // -1 because of the depot

    // Initialize demands vector with zeros for depot and satellites
    std::vector<int> demands(nbSatellites + 1, 0);

    // Set7 files list two customer records beyond the instance size; the last two are not part of the instance
    constexpr int NB_TRAILING_SET7_RECORDS = 2;
    const bool isSet7 = std::filesystem::path(path).parent_path().filename() == "Set7";
    std::vector<std::string> customerRecords;

    // Read all customers coordinates and demands from a single line (demands rounded to the nearest integer)
    std::istringstream customerStream(getCleanLine(file));
    while (customerStream >> data) {
        customerRecords.push_back(data);
    }
    if (isSet7) {
        assert(customerRecords.size() > NB_TRAILING_SET7_RECORDS);
        customerRecords.resize(customerRecords.size() - NB_TRAILING_SET7_RECORDS);
    }
    for (const auto& record : customerRecords) {
        auto values = parseCommaLine(record);
        assert(values.size() == 3);
        coordsX.push_back(values[0]);
        coordsY.push_back(values[1]);
        demands.push_back(static_cast<int>(round(values[2])));
    }
    int nbVertices = demands.size();
    int nbCustomers = nbVertices - (nbSatellites + 1);
    int sumDemands = std::accumulate(demands.begin(), demands.end(), 0);

    // First echelon distance matrix: Euclidean distances over depot + satellites (indices 0..nbSatellites)
    std::vector<std::vector<double> > feDistances(nbSatellites + 1, std::vector<double>(nbSatellites + 1, 0.0));
    for (int i = 0; i <= nbSatellites; ++i) {
        for (int j = 0; j <= nbSatellites; ++j) {
            feDistances[i][j] = std::hypot(coordsX[i] - coordsX[j], coordsY[i] - coordsY[j]);
        }
    }

    // First echelon: one source (the depot) and the satellites as destinations. Any vehicle may serve any satellite
    // (maxVehiclesPerSource = nbVehicles); satellite demands are not fixed by the instance (they result from the
    // second-echelon routes), hence the zero demand vector.
    auto feData = EchelonData(
        1,                  // nbSources
        nbSatellites,       // nbDestinations
        nbFeVehicles,       // nbVehicles
        nbFeVehicles,       // maxVehiclesPerSource
        feVehicleCapacity,  // vehicleCapacity
        feDistances,
        std::vector<int>(nbSatellites + 1, 0),
        std::ranges::iota_view<int, int>(0, 1),                     // sources
        std::ranges::iota_view<int, int>(1, nbSatellites + 1),      // destinations
        ceil(static_cast<double>(sumDemands) / feVehicleCapacity),  // minNbRoutes
        true                                                        // Euclidean distances (metric)
    );

    // Compute distance matrix for the second echelon: Euclidean distances over all vertices. Row/column 0 (the depot)
    // stays at infinity, since second-echelon vehicles never visit it; satellites and customers are fully connected.
    std::vector<std::vector<double> > seDistances(
        nbVertices, std::vector<double>(nbVertices, std::numeric_limits<double>::infinity())
    );
    for (int i = 1; i < nbVertices; ++i) {
        seDistances[i][i] = 0.0;
        for (int j = i + 1; j < nbVertices; ++j) {
            auto distance = std::hypot(coordsX[i] - coordsX[j], coordsY[i] - coordsY[j]);
            seDistances[i][j] = distance;
            seDistances[j][i] = distance;
        }
    }

    // Second echelon: satellites are the sources and customers the destinations; demands are the customer demands.
    // minNbRoutes is a lower bound on the number of routes (total demand / vehicle capacity, rounded up).
    auto seData = EchelonData(
        nbSatellites,             // nbSources
        nbCustomers,              // nbDestinations
        nbL2Vehicles,             // nbVehicles
        maxVehiclesPerSatellite,  // maxVehiclesPerSource
        seVehicleCapacity,        // vehicleCapacity
        seDistances,
        demands,
        std::ranges::iota_view<int, int>(1, nbSatellites + 1),            // sources
        std::ranges::iota_view<int, int>(nbSatellites + 1, nbVertices),   // destinations
        ceil(static_cast<double>(sumDemands) / seVehicleCapacity),        // minNbRoutes
        true                                                              // Euclidean distances (metric)
    );

    return Data(feData, seData);
}

#include <iostream>

/** @brief Prints the instance summary (vehicles, capacities, sizes, customer demands) to stdout. */
void Data::print() const {
    auto feData = this->fe;
    auto seData = this->se;

    std::cout << "Instance information:" << std::endl;
    std::cout << "First echelon:" << std::endl;
    std::cout << "- Number of vehicles: " << feData.nbVehicles << std::endl;
    std::cout << "- Vehicle capacity: " << feData.vehicleCapacity << std::endl;
    std::cout << "\nSecond echelon:" << std::endl;
    std::cout << "- Number of vehicles: " << seData.nbVehicles << std::endl;
    std::cout << "- Vehicle capacity: " << seData.vehicleCapacity << std::endl;
    std::cout << "- Max vehicles per satellite: " << seData.maxVehiclesPerSource << std::endl;

    std::cout << "\nNetwork information:" << std::endl;
    std::cout << "- Number of satellites: " << this->nbSatellites << std::endl;
    std::cout << "- Number of clients: " << this->nbCustomers << std::endl;

    std::cout << "\nSatellite indices: ";
    for (auto satIdx : feData.destinations) {
        std::cout << satIdx << " ";
    }
    std::cout << std::endl;

    std::cout << "\nClient demands:" << std::endl;
    for (auto clientIdx : seData.destinations) {
        std::cout << "Client " << clientIdx << ": " << seData.demands[clientIdx] << std::endl;
    }
}
