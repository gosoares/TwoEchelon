#include "Data.h"

#include <cassert>
#include <cmath>
#include <fstream>
#include <limits>
#include <numeric>
#include <regex>
#include <sstream>
#include <stdexcept>

std::string extractSetName(const std::string& path) {
    std::regex setPattern(R"(instances/([^/]+)/)");
    std::smatch matches;
    if (std::regex_search(path, matches, setPattern) && matches.size() > 1) {
        return matches[1].str();
    }
    return "";
}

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

    // Read depot and satellites coordinates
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

    // Read all customers coordinates and demands from a single line
    std::istringstream customerStream(getCleanLine(file));
    while (customerStream >> data) {
        auto values = parseCommaLine(data);
        assert(values.size() == 3);
        coordsX.push_back(values[0]);
        coordsY.push_back(values[1]);
        demands.push_back(static_cast<int>(round(values[2])));
    }
    int nbVertices = demands.size();
    int nbCustomers = nbVertices - (nbSatellites + 1);
    int sumDemands = std::accumulate(demands.begin(), demands.end(), 0);

    std::string setName = extractSetName(path);
    if (setName == "Set4a" || setName == "Set4b") {
        for (size_t i = 0; i < coordsX.size(); ++i) {
            coordsX[i] = (coordsX[i] - 1000.0) / 100.0;
            coordsY[i] = (coordsY[i] - 1000.0) / 100.0;
        }
    }

    // Compute distance matrix for the first echelon
    std::vector<std::vector<double> > feDistances(nbSatellites + 1, std::vector<double>(nbSatellites + 1, 0.0));
    for (int i = 0; i <= nbSatellites; ++i) {
        for (int j = 0; j <= nbSatellites; ++j) {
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
        std::vector<int>(nbSatellites + 1, 0),
        std::ranges::iota_view<int, int>(0, 1),                    // sources
        std::ranges::iota_view<int, int>(1, nbSatellites + 1),     // destinations
        ceil(static_cast<double>(sumDemands) / feVehicleCapacity)  // minNbRoutes
    );

    // Compute distance matrix for the second echelon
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

    auto seData = EchelonData(
        nbSatellites,             // nbSources
        nbCustomers,              // nbDestinations
        nbL2Vehicles,             // nbVehicles
        maxVehiclesPerSatellite,  // maxVehiclesPerSource
        seVehicleCapacity,        // vehicleCapacity
        seDistances,
        demands,
        std::ranges::iota_view<int, int>(1, nbSatellites + 1),           // sources
        std::ranges::iota_view<int, int>(nbSatellites + 1, nbVertices),  // destinations
        ceil(static_cast<double>(sumDemands) / seVehicleCapacity)        // minNbRoutes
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
