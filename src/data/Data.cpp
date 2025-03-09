#include "Data.h"

#include <cassert>
#include <cmath>
#include <fstream>
#include <limits>
#include <sstream>
#include <stdexcept>

Data Data::fromFile(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        throw std::runtime_error("Could not open file: " + path);
    }

    auto getCleanLine = [](std::ifstream& f) -> std::string {
        std::string line;
        while (std::getline(f, line)) {
            if (line.empty() || line[0] == '!') continue;
            return line;
        }
        return "";
    };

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
    int64_t nbFeVehicles = static_cast<int64_t>(l1Values[0]);
    int64_t feVehicleCapacity = static_cast<int64_t>(l1Values[1]);
    double l1CostPerDistance = l1Values[2];
    double l1FixedCost = l1Values[3];
    assert(l1CostPerDistance == 1.0 && l1FixedCost == 0.0);

    // Read L2 vehicles data
    auto l2Values = parseCommaLine(getCleanLine(file));
    assert(l2Values.size() == 5);
    int64_t maxVehiclesPerSatellite = static_cast<int64_t>(l2Values[0]);
    int64_t nbL2Vehicles = static_cast<int64_t>(l2Values[1]);
    int64_t l2VehicleCapacity = static_cast<int64_t>(l2Values[2]);
    double l2CostPerDistance = l2Values[3];
    double l2FixedCost = l2Values[4];
    assert(l2CostPerDistance == 1.0 && l2FixedCost == 0.0);

    // Read network data
    std::vector<double> coordsX, coordsY;
    std::string data;

    // Read depot and satellites coordinates
    std::istringstream depotStream(getCleanLine(file));
    while (depotStream >> data) {
        auto values = parseCommaLine(data);
        assert(values.size() == 2);
        coordsX.push_back(values[0]);
        coordsY.push_back(values[1]);
    }
    int64_t nbSatellites = coordsX.size() - 1;  // -1 because of the depot

    // Initialize demands vector with zeros for depot and satellites
    std::vector<int64_t> demands(nbSatellites + 1, 0);

    // Compute distance matrix for the first echelon
    std::vector<std::vector<double> > feDistances(nbSatellites + 1, std::vector<double>(nbSatellites + 1, 0.0));
    for (int64_t i = 0; i <= nbSatellites; ++i) {
        for (int64_t j = 0; j <= nbSatellites; ++j) {
            feDistances[i][j] = std::hypot(coordsX[i] - coordsX[j], coordsY[i] - coordsY[j]);
        }
    }

    auto feData = EchelonData(
        1,                  // nbSources
        nbSatellites,       // nbDestinations
        nbFeVehicles,       // nbVehicles
        nbFeVehicles,       // maxVehiclesPerSource
        feVehicleCapacity,  // vehicleCapacity
        feDistances,
        demands,
        std::ranges::iota_view<int64_t, int64_t>(0, 1),                // sources
        std::ranges::iota_view<int64_t, int64_t>(1, nbSatellites + 1)  // destinations
    );

    // Read all customers coordinates and demands from a single line
    std::istringstream customerStream(getCleanLine(file));
    while (customerStream >> data) {
        auto values = parseCommaLine(data);
        assert(values.size() == 3);
        coordsX.push_back(values[0]);
        coordsY.push_back(values[1]);
        demands.push_back(static_cast<int64_t>(values[2]));
    }
    int64_t nbVertices = demands.size();
    int64_t nbCustomers = nbVertices - (nbSatellites + 1);

    // Compute distance matrix for the second echelon
    std::vector<std::vector<double> > seDistances(
        nbVertices, std::vector<double>(nbVertices, std::numeric_limits<double>::infinity())
    );
    for (int64_t i = 1; i < nbVertices; ++i) {
        seDistances[i][i] = 0.0;
        for (int64_t j = i + 1; j < nbVertices; ++j) {
            auto distance = std::hypot(coordsX[i] - coordsX[j], coordsY[i] - coordsY[j]);
            seDistances[i][j] = distance;
            seDistances[j][i] = distance;
        }
    }

    auto seData = EchelonData(
        nbSatellites,             // nbSources
        nbCustomers,              // nbDestinations
        nbL2Vehicles,             // nbVehicles
        maxVehiclesPerSatellite,  // maxVehiclesPerSource
        l2VehicleCapacity,        // vehicleCapacity
        seDistances,
        demands,
        std::ranges::iota_view<int64_t, int64_t>(1, nbSatellites + 1),          // sources
        std::ranges::iota_view<int64_t, int64_t>(nbSatellites + 1, nbVertices)  // destinations
    );

    return Data(feData, seData);
}

#include <iostream>

void Data::print() const {
    auto feData = this->feData;
    auto seData = this->seData;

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
