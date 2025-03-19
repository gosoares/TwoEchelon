#pragma once

#include <algorithm>
#include <vector>

#include "InterNeighborhood.h"
#include "data/CostViol.h"
#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/Solution.h"
#include "data/Vertex.h"

/**
 * @brief Inter-route two-opt neighborhood for the 2EVRP
 *
 * This neighborhood performs two-opt moves between two different routes. After removing
 * two edges (one from each route), it evaluates two possible ways to reconnect:
 *
 * 1. Forward connection:
 *    Given positions i in route1 and j in route2, splits the routes into segments:
 *    Initial routes:
 *      route1: [0..i] -> [i+1..end]
 *      route2: [0..j] -> [j+1..end]
 *
 *    After move:
 *      route1: [0..i] -> [j+1..end of route2]
 *      route2: [0..j] -> [i+1..end of route1]
 *
 * 2. Crossed connection:
 *    Given positions i in route1 and j in route2, splits and reverses segments:
 *    Initial routes:
 *      route1: [0..i] -> [i+1..end]
 *      route2: [0..j] -> [j+1..end]
 *
 *    After move:
 *      route1: [0..i] -> reverse([0..j] from route2)
 *      route2: reverse([i+1..end] from route1) -> [j+1..end]
 *
 * The implementation evaluates both possibilities and chooses the best one if it
 * improves the solution, considering both cost and capacity violations.
 *
 * Example:
 * Initial routes:
 *   route1: 3 -> 5 -> 7 -> 9 -> 4
 *   route2: 6 -> 8 -> 10
 *
 * After forward move at i=1, j=1:
 *   route1: 3 -> 5 -> 10         (kept [3,5], added [10])
 *   route2: 6 -> 8 -> 7 -> 9 -> 4  (kept [6,8], added [7,9,4])
 *
 * After crossed move at i=2, j=1:
 *   route1: 3 -> 5 -> 7 -> 8 -> 6  (kept [3,5,7], added reversed [8,6])
 *   route2: 4 -> 9 -> 10           (added reversed [4,9], kept [10])
 */
class InterTwoOptNeigh : public InterNeighborhood {
   public:
    InterTwoOptNeigh() = default;

    template <typename V>
    inline bool explore(const EchelonData& data, Route<V>& route1, Route<V>& route2) {
        if (route1.source != route2.source) return false;  // Only consider routes from the same source

        CostViol bestCost = route1.costViol + route2.costViol;
        size_t bestPos1 = -1, bestPos2 = -1;
        bool bestCrossed = false;

        // For each edge in first route
        for (size_t i = 0; i < route1.size(); i++) {
            // For each edge in second route
            for (size_t j = 0; j < route2.size(); j++) {
                // Try both reconnection possibilities
                auto [eval, crossed] = this->evaluate(data, route1, route2, i, j);

                if (eval < bestCost) {
                    bestCost = eval;
                    bestPos1 = i;
                    bestPos2 = j;
                    bestCrossed = crossed;
                }
            }
        }

        // Apply the best move if found
        if (bestPos1 != -1 && bestPos2 != -1) {
            this->apply(data, route1, route2, bestPos1, bestPos2, bestCrossed);
            return true;
        }

        return false;
    }

    template <typename V>
    inline std::pair<CostViol, bool> evaluate(
        const EchelonData& data, Route<V>& route1, Route<V>& route2, int i, int j
    ) {
        // Cache edge endpoints
        const auto i1 = route1[i];
        const auto i1Next = route1.getNextId(i);
        const auto j1 = route2[j];
        const auto j1Next = route2.getNextId(j);

        // Calculate distance change
        const auto oldDist = data.distance(i1, i1Next) + data.distance(j1, j1Next);
        const auto forwardNewDist = data.distance(i1, j1Next) + data.distance(j1, i1Next);
        const auto crossedNewDist = data.distance(i1, j1) + data.distance(i1Next, j1Next);

        // calculate forward CostViol
        const auto load1 = route1.getBlockLoad(0, i) + route2.getBlockLoad(j + 1, route2.size() - 1);
        const auto load2 = route2.getBlockLoad(0, j) + route1.getBlockLoad(i + 1, route1.size() - 1);
        const auto forwardViol1 = std::max(0, load1 - data.vehicleCapacity);
        const auto forwardViol2 = std::max(0, load2 - data.vehicleCapacity);
        const auto forwardCostViol = CostViol(
            route1.costViol.cost + route2.costViol.cost + forwardNewDist - oldDist, forwardViol1 + forwardViol2
        );

        // calculate crossed CostViol
        const auto crossedLoad1 = route1.getBlockLoad(0, i) + route2.getBlockLoad(0, j);
        const auto crossedLoad2 =
            route1.getBlockLoad(i + 1, route1.size() - 1) + route2.getBlockLoad(j + 1, route2.size() - 1);
        const auto crossedViol1 = std::max(0, crossedLoad1 - data.vehicleCapacity);
        const auto crossedViol2 = std::max(0, crossedLoad2 - data.vehicleCapacity);
        const auto crossedCostViol = CostViol(
            route1.costViol.cost + route2.costViol.cost + crossedNewDist - oldDist, crossedViol1 + crossedViol2
        );

        // Choose the best option
        if (forwardCostViol < crossedCostViol) {
            return std::make_pair(forwardCostViol, false);
        } else {
            return std::make_pair(crossedCostViol, true);
        }
    }

    template <typename V>
    inline void apply(const EchelonData& data, Route<V>& route1, Route<V>& route2, int i, int j, bool crossed) {
        if (crossed) {
            route1.insert(
                route1.begin() + i + 1,
                std::make_reverse_iterator(route2.begin() + j + 1),
                std::make_reverse_iterator(route2.begin())
            );
            route2.erase(route2.begin(), route2.begin() + j + 1);  // 19 .. 35
            route2.insert(
                route2.begin(),
                std::make_reverse_iterator(route1.end()),
                std::make_reverse_iterator(route1.begin() + i + j + 2)
            );
            route1.erase(route1.begin() + i + j + 2, route1.end());

        } else {
            const auto nElementsMoved2 = route2.size() - j - 1;
            route1.insert(route1.begin() + i + 1, route2.begin() + j + 1, route2.end());
            route2.erase(route2.begin() + j + 1, route2.end());
            route2.insert(route2.end(), route1.begin() + i + nElementsMoved2 + 1, route1.end());
            route1.erase(route1.begin() + i + nElementsMoved2 + 1, route1.end());
        }

        // Update route statistics
        route1.syncStats(data);
        route2.syncStats(data);
    }

    bool explore(const EchelonData& data, Route<int>& route1, Route<int>& route2) override {
        return explore<int>(data, route1, route2);
    }

    bool explore(const EchelonData& data, Route<FeVertex>& route1, Route<FeVertex>& route2) override {
        return explore<FeVertex>(data, route1, route2);
    }
};
