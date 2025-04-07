#pragma once

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

#include "algos/SearchContext.h"
#include "algos/destroy/DestroyAlgo.h"
#include "data/EchelonData.h"
#include "data/Solution.h"
#include "data/Vertex.h"
#include "util/RNG.h"

/**
 * @brief A destroy algorithm that removes n related vertices based on their distances
 *
 * The algorithm works by:
 * 1. Selecting a random vertex from all destinations in the echelon, regardless of whether
 *    the vertex is present in the current solution or not
 * 2. Finding its n-1 closest neighbors from all destinations, where n = ceil(vertexRatio * nbDestinations)
 * 3. For each selected vertex:
 *    - If the vertex is not present in any route of the solution, it is skipped
 *    - If present, the vertex is removed from its route
 * 4. After removal, any routes that become empty are removed from the solution
 *
 * For example, if vertexRatio is 0.2 and there are 10 destinations:
 * - We would select 2 vertices in total (ceil(0.2 * 10) = 2)
 * - First vertex is randomly selected from all destinations
 * - Second vertex is its closest neighbor from all destinations
 * - Only those vertices that are actually present in the solution are removed
 */
struct RelatedVertexRemoval : public DestroyAlgo {
    RelatedVertexRemoval(RNG& rng, double vertexRatio)
        : rng(rng)
        , vertexRatio(vertexRatio) {
        if (vertexRatio <= 0.0 || vertexRatio > 1.0) {
            throw std::invalid_argument("vertexRatio must be between 0 and 1");
        }
    }

    RNG& rng;            ///< Random number generator
    double vertexRatio;  ///< Ratio of vertices to be removed

    template <typename V>
    std::vector<V> destroy(const EchelonData& data, EchelonSolution<V>& solution) {
        // for each vertex, we will store the route it belongs to
        std::vector<int> vertexRoute(data.destinations.back() + 1, -1);
        for (size_t r = 0; r < solution.size(); ++r) {
            for (const auto& vertex : solution[r]) {
                vertexRoute[VertexTraits<V>::id(vertex)] = r;
            }
        }

        // Select a random vertex and get its closest neighbors
        const int selectedVertex = rng.getRandomElement(data.destinations);
        const auto& neighbors = data.neighborsByDistance[selectedVertex];

        // get vertices to remove
        const int nbToRemove = static_cast<int>(std::ceil(data.nbDestinations * vertexRatio));
        std::vector<V> removedVertices;
        removedVertices.reserve(nbToRemove);

        // remove vertices
        for (int i = 0; i < nbToRemove; ++i) {
            const int vertexId = neighbors[i];
            const auto r = vertexRoute[vertexId];
            if (r == -1) continue;  // vertex not in any route

            for (size_t i = 0; i < solution[r].size(); ++i) {
                const auto& vertex = solution[r][i];
                if (VertexTraits<V>::id(vertex) == vertexId) {
                    removedVertices.push_back(vertex);
                    solution[r].erase(solution[r].begin() + i);
                    break;  // Exit loop after erasing
                }
            }
        }

        // Remove the routes that are now empty
        solution.erase(
            std::remove_if(solution.begin(), solution.end(), [](const auto& route) { return route.empty(); }),
            solution.end()
        );

        return removedVertices;
    }

    std::vector<FeVertex> destroy(const EchelonData& d, SearchContext&, EchelonSolution<FeVertex>& s) override {
        return destroy<FeVertex>(d, s);
    }

    std::vector<int> destroy(const EchelonData& d, SearchContext&, EchelonSolution<int>& s) override {
        return destroy<int>(d, s);
    }
};
