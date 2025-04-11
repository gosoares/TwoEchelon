#pragma once

#include <util/RNG.h>

#include "algos/destroy/DestroyAlgo.h"

/**
 * @brief Implementation of the ruin phase of the Slack Induction by String Removals (SISRs) method.
 *
 * SISRs destroy operator removes strings (sequences) of consecutive vertices from routes
 * to create slack (capacity/spatial). The method operates in two modes:
 * 1. String procure: removes a single contiguous string of vertices
 * 2. Split string: removes two segments of vertices while preserving vertices between them
 *
 * The operator starts from a random seed vertex and processes its neighbors by distance,
 * removing strings from their routes until the desired number of strings is removed.
 * This proximity-based approach helps maintain some spatial relationships in the solution.
 */
struct AdjacentStringRemoval : public DestroyAlgo {
    RNG& rng;
    const int maxStringCardinality;
    const int avgRemovedVertices;
    const double nbPreserveMaintainProbability;

    const int minNbStrings = 1;
    const int minStringCardinality = 1;

    AdjacentStringRemoval(
        RNG& rng, int maxStringCardinality, int avgRemovedVertices, double nbPreserveMaintainProbability
    )
        : rng(rng)
        , maxStringCardinality(maxStringCardinality)
        , avgRemovedVertices(avgRemovedVertices)
        , nbPreserveMaintainProbability(nbPreserveMaintainProbability) {}

    template <typename V>
    std::vector<V> destroy(const EchelonData& data, EchelonSolution<V>& solution) {
        if (solution.empty()) return std::vector<V>();

        std::vector<V> removedVertices;
        std::vector<bool> routeRuined(solution.size(), false);

        // 1. Calculate max string cardinality
        int sumRouteCardinality = 0;
        for (const auto& route : solution) {
            sumRouteCardinality += route.size();
        }
        const int averageRouteCardinality = sumRouteCardinality / solution.size();
        const int maxStringCardinality = std::min(averageRouteCardinality, this->maxStringCardinality);

        // 2. Calculate number of strings to remove
        const int maxNbStrings = std::min(
            static_cast<int>(std::round(4 * avgRemovedVertices / (1 + maxStringCardinality)) - 1),
            static_cast<int>(solution.size())
        );
        int nbStrings = rng.getRandomInt(minNbStrings, std::floor(maxNbStrings + 1));

        // 3. Pre calculate each vertex route and position in route
        std::vector<int> vertexRoute(data.destinations.back() + 1);
        std::vector<int> vertexPos(data.destinations.back() + 1);  // vertex position in route
        for (auto v : data.destinations) vertexRoute[v] = -1;
        for (size_t r = 0; r < solution.size(); r++) {
            for (size_t pos = 0; pos < solution[r].size(); pos++) {
                vertexRoute[solution[r].id(pos)] = static_cast<int>(r);
                vertexPos[solution[r].id(pos)] = static_cast<int>(pos);
            }
        }

        // 4. Select a random seed vertex
        const int seedVertex = rng.getRandomElement(data.destinations);

        // 5. Remove strings
        int nbRemoved = 0;
        for (int v : data.neighborsByDistance[seedVertex]) {
            if (vertexRoute[v] == -1) continue;         // vertex not in any route
            if (routeRuined[vertexRoute[v]]) continue;  // route already ruined

            auto& route = solution[vertexRoute[v]];
            const auto& pos = vertexPos[v];

            const int maxRouteStringCardinality = std::min(maxStringCardinality, static_cast<int>(route.size()));
            const int stringCardinality = rng.getRandomInt(minStringCardinality, maxRouteStringCardinality);

            if (rng.draw(0.5)) {  // string procure
                // 1. get string start position
                const int minStartPos = std::max(0, pos - stringCardinality + 1);
                const int maxStartPos =
                    std::min(static_cast<int>(route.size()) - stringCardinality, minStartPos + stringCardinality - 1);
                const int startPos = rng.getRandomInt(minStartPos, maxStartPos);

                // 2. add vertices to removed list and update position tracker
                for (size_t i = startPos; i < startPos + stringCardinality; i++) {
                    removedVertices.push_back(route[i]);
                }

                // 3. remove vertices from route and update positions
                route.erase(route.begin() + startPos, route.begin() + startPos + stringCardinality);

                // 4. update positions for remaining vertices in the route
                for (size_t i = startPos; i < route.size(); i++) {
                    vertexPos[route.id(i)] = i;
                }
            } else {  // split string procedure
                // 1. calculate number of vertices to preserve and total cardinality
                const int nbPreserve = this->nbPreserveSize(static_cast<int>(route.size()) - stringCardinality);
                const int totalCardinality = stringCardinality + nbPreserve;

                // 2. get total string start position
                const int minStartPos = std::max(0, pos - totalCardinality + 1);
                const int maxStartPos =
                    std::min(static_cast<int>(route.size()) - totalCardinality, minStartPos + totalCardinality - 1);
                const int startPos = rng.getRandomInt(minStartPos, maxStartPos);

                // 3. get preserve string start position
                const int maxPreservePos = startPos + totalCardinality - 1 - nbPreserve;
                const int preservePos =
                    rng.getRandomInt(startPos, std::min(maxPreservePos, startPos + stringCardinality - 1));

                // 4. add vertices to removed list and update position tracker
                // First segment: [startPos, preservePos)
                for (size_t i = startPos; i < preservePos; i++) {
                    removedVertices.push_back(route[i]);
                }
                // Second segment: [preservePos + nbPreserve, startPos + totalCardinality)
                for (size_t i = preservePos + nbPreserve; i < startPos + totalCardinality; i++) {
                    removedVertices.push_back(route[i]);
                }

                // 5. remove vertices from route (remove second segment first to maintain valid indices)
                route.erase(route.begin() + preservePos + nbPreserve, route.begin() + startPos + totalCardinality);
                route.erase(route.begin() + startPos, route.begin() + preservePos);

                // 6. update positions for remaining vertices in the route
                for (size_t i = startPos; i < route.size(); i++) {
                    vertexPos[route.id(i)] = i;
                }
            }

            nbRemoved++;
            if (++nbRemoved >= nbStrings) break;  // stop if enough strings removed
            routeRuined[vertexRoute[v]] = true;   // mark route as ruined before changing vertexRoute
            vertexRoute[v] = -1;                  // mark vertex as removed
        }

        // 6. Clean up empty routes
        for (int i = solution.size() - 1; i >= 0; i--) {
            if (solution[i].empty()) {
                solution.removeRoute(i);
            }
        }

        return removedVertices;
    }

    int nbPreserveSize(int maxNbPreserve) {
        int nbPreserve = std::min(1, maxNbPreserve);
        while (nbPreserve < maxNbPreserve && !rng.draw(nbPreserveMaintainProbability)) {
            nbPreserve++;
        }
        return nbPreserve;
    }

    std::vector<FeVertex> destroy(
        const EchelonData& data, SearchContext&, EchelonSolution<FeVertex>& solution
    ) override {
        return destroy<FeVertex>(data, solution);
    }
    std::vector<int> destroy(const EchelonData& data, SearchContext&, EchelonSolution<int>& solution) override {
        return destroy<int>(data, solution);
    }
};
