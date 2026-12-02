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
        std::vector<int> vertexRoute(data.destinations.back() + 1, -1);
        std::vector<int> vertexPos(data.destinations.back() + 1, -1);  // vertex position in route
        for (size_t r = 0; r < solution.size(); r++) {
            for (size_t pos = 0; pos < solution[r].size(); pos++) {
                vertexRoute[solution[r].id(pos)] = static_cast<int>(r);
                vertexPos[solution[r].id(pos)] = static_cast<int>(pos);
            }
        }

        // 4. Select a seed vertex: half uniform, half detour + cross-satellite/cross-route boundary roulette
        int seedVertex;
        if (rng.draw(0.5)) {
            seedVertex = rng.getRandomElement(data.destinations);
        } else {
            const int nD = static_cast<int>(data.destinations.size());
            std::vector<long long> iw(std::max(1, nD), 1);
            long long tot = 0;
            const int vRouteSize = static_cast<int>(vertexRoute.size());
            for (int i = 0; i < nD; i++) {
                const int v = static_cast<int>(data.destinations[i]);
                const int r = vertexRoute[v];
                double w = 1.0;
                if (r >= 0) {
                    const int pos = vertexPos[v];
                    // Intra-route detour including endpoint/singleton stem connections via route.source.
                    const int p = static_cast<int>(solution[r].getPrevId(pos));
                    const int q = static_cast<int>(solution[r].getNextId(pos));
                    const double det = static_cast<double>(data.distances[p][v])
                                     + static_cast<double>(data.distances[v][q])
                                     - static_cast<double>(data.distances[p][q]);
                    if (det > 0.0) w += std::min(det, 100.0);

                    // Boundary boost: find closest routed neighbor nn != v.
                    const auto& nbs = data.neighborsByDistance[v];
                    const int maxScan = std::min(static_cast<int>(nbs.size()), 8);
                    for (int k = 0; k < maxScan; k++) {
                        const int nn = nbs[k];
                        if (nn == v || nn < 0 || nn >= vRouteSize) continue;
                        const int rn = vertexRoute[nn];
                        if (rn < 0) continue;
                        if (rn != r) {
                            if (solution[rn].source != solution[r].source) {
                                w *= 2.0;
                            } else {
                                w *= 1.4;
                            }
                        }
                        break;
                    }
                }
                long long wi = static_cast<long long>(w * 100.0);
                if (wi < 1) wi = 1;
                iw[i] = wi;
                tot += wi;
            }
            if (tot <= 0) {
                seedVertex = rng.getRandomElement(data.destinations);
            } else {
                const int pick = rng.getRandomInt(0, static_cast<int>(tot - 1));
                long long acc = 0;
                seedVertex = static_cast<int>(data.destinations[nD - 1]);
                for (int i = 0; i < nD; i++) {
                    acc += iw[i];
                    if (static_cast<long long>(pick) < acc) {
                        seedVertex = static_cast<int>(data.destinations[i]);
                        break;
                    }
                }
            }
        }

        // 4b. Occasionally perform adjacent whole-route removal (1 or 2 routes)
        // to free full vehicle capacity and enable cross-satellite reassignment.
        if (solution.size() >= 2 && rng.draw(0.15)) {
            const int nbRoutesToRemove = (solution.size() >= 4 && rng.draw(0.30)) ? 2 : 1;
            int nbRoutesRemoved = 0;
            int lastCandidate = -1;  // dedupe consecutive candidates from the neighbor walk
            for (int v : data.neighborsByDistance[seedVertex]) {
                const int r = vertexRoute[v];
                if (r == -1 || routeRuined[r] || r == lastCandidate) continue;

                // Size-biased tournament: compare against the previous candidate and
                // prefer the smaller (lower-utilization, easier-to-repair) route.
                int chosen = r;
                if (lastCandidate >= 0 &&
                    solution[lastCandidate].size() <= solution[r].size()) {
                    chosen = lastCandidate;
                }
                lastCandidate = r;

                auto& route = solution[chosen];
                for (size_t i = 0; i < route.size(); i++) {
                    removedVertices.push_back(route[i]);
                }
                route.erase(route.begin(), route.begin() + route.size());
                routeRuined[chosen] = true;
                if (++nbRoutesRemoved >= nbRoutesToRemove) break;
            }

            for (int i = solution.size() - 1; i >= 0; i--) {
                if (solution[i].empty()) {
                    solution.removeRoute(i);
                }
            }
            return removedVertices;
        }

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