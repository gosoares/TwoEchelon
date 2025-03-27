#pragma once

#include "local_search/IMove.h"

/**
 * @brief Represents a two-opt move within a single route
 *
 * Two-opt move reverses a route segment between positions i and j.
 * It removes edges (i-1,i) and (j,j+1), and adds (i-1,j) and (i,j+1).
 * The move maintains route feasibility since reversal preserves loads.
 */
struct IntraTwoOptMove : public IMove<IntraTwoOptMove> {
    friend struct IMove<IntraTwoOptMove>;

    size_t i;  // Start index of the first block
    size_t j;  // Start index of the second block

    IntraTwoOptMove(size_t i, size_t j)
        : i(i)
        , j(j) {}

    /**
     * @brief Evaluates reversing a route segment from i to j
     *
     * Replaces edges (i-1,i) and (j,j+1) with (i-1,j) and (i,j+1).
     * Note: Load remains unchanged since segment is only reversed.
     */
    template <typename V>
    inline CostViol evaluateImpl(const EchelonData& data, const Route<V>& route) const {
        // Get vertex indices
        const auto iPrev = route.getPrevId(i);
        const auto jNext = route.getNextId(j);

        // Remove edges (i-1,i) and (j,j+1)
        // Add edges (i-1,j) and (i+1,j+1)
        const auto oldDist = data.distance(iPrev, route[i]) + data.distance(route[j], jNext);
        const auto newDist = data.distance(iPrev, route[j]) + data.distance(route[i], jNext);
        const auto deltaCost = newDist - oldDist;

        // Load/violation doesn't change since we're just reversing vertices
        return CostViol(route.costViol.cost + deltaCost, route.costViol.violation);
    }

    /**
     * @brief Reverses route segment [i,j] in-place using std::reverse
     *
     * @param route Route being modified
     */
    template <typename V>
    inline void applyImpl(Route<V>& route) const {
        // Reverse the segment from i to j
        std::reverse(route.begin() + i, route.begin() + j + 1);
    }
};

template <>
struct MoveTraits<IntraTwoOptMove> {
    static constexpr MoveType type() { return MoveType::Intra; }
    static constexpr std::string name() { return "IntraTwoOpt"; }
    static constexpr ApplyType applyType() { return ApplyType::RouteOnly; }
};

std::ostream& operator<<(std::ostream& os, const IntraTwoOptMove& move) {
    return os << fmt::format("{}(i={}, j={})", MoveTraits<IntraTwoOptMove>::name(), move.i, move.j);
}
template <>
struct fmt::formatter<IntraTwoOptMove> : fmt::ostream_formatter {};
