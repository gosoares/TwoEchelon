#pragma once

#include <algorithm>
#include <vector>

#include "IntraNeighborhood.h"
#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/Solution.h"
#include "local_search/intra_moves/IntraTwoOptMove.h"

/**
 * @brief Explores two-opt moves within a single route
 *
 * Evaluates reversing segments between pairs of edges for improvement.
 * Uses std::reverse for efficient segment reversal and O(1) distance updates.
 */
class IntraTwoOptNeigh : public IntraNeighborhood {
   public:
    /**
     * @brief Constructs the neighborhood
     */
    IntraTwoOptNeigh() = default;

    /**
     * @brief Explores the neighborhood for an improving move
     *
     * For each pair of edges, evaluates the two-opt move that would remove
     * those edges and reconnect the tour segments by reversing the segment
     * between them.
     *
     * @param route Route to explore
     * @param data Problem instance data
     * @return true if an improving move was found and applied
     */
    template <typename V>
    inline bool explore(const EchelonData& data, EchelonSolution<V>& sol, size_t r) const {
        Route<V>& route = sol[r];
        CostViol bestCost = route.costViol;  // Initialize with current cost
        std::unique_ptr<IntraTwoOptMove> bestMove = nullptr;

        // For each first edge
        for (size_t pos1 = 0; pos1 < route.size(); pos1++) {
            // For each second edge
            for (size_t pos2 = pos1 + 3; pos2 < route.size(); pos2++) {
                auto move = std::make_unique<IntraTwoOptMove>(pos1, pos2);
                auto eval = move->evaluate(data, route);  // Evaluate the move
                if (eval < bestCost) {
                    bestCost = eval;
                    bestMove = std::move(move);  // Store the best move
                }
            }
        }

        // Apply the best move if it improves the solution
        if (bestMove != nullptr) {
            bestMove->apply(data, sol, r);
            return true;  // Move was applied
        }

        return false;
    }

    bool explore(const EchelonData& data, EchelonSolution<int>& sol, size_t r_index) const override {
        return explore<int>(data, sol, r_index);
    }
    bool explore(const EchelonData& data, EchelonSolution<FeVertex>& sol, size_t r_index) const override {
        return explore<FeVertex>(data, sol, r_index);
    };
};
