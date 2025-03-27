#pragma once

#include "local_search/IMove.h"

/**
 * @brief Inter-route 2-opt move implementation for 2EVRP local search
 *
 * This move performs route segment exchanges between two routes using two possible configurations:
 * 1. Forward swap: Exchanges route tails without reversal
 * 2. Crossed swap: Exchanges and reverses segments to eliminate route crossings
 *
 * The move evaluates both configurations and selects the option with better cost/violation improvement.
 * Implements CRTP pattern via IMove for efficient virtual dispatch. Key features:
 * - Maintains original route ordering when possible
 * - Uses reverse iterators for efficient crossed segment handling
 * - Performs load calculations using block load caching
 * - Optimizes distance calculations through endpoint caching
 *
 * @see IMove for interface requirements and CRTP documentation
 * @see InterTwoOptNeigh for the neighborhood generator using this move
 */
struct InterTwoOptMove : public IMove<InterTwoOptMove> {
    friend struct IMove<InterTwoOptMove>;

    size_t i, j;
    bool crossed;

    InterTwoOptMove(size_t i, size_t j, bool crossed = false)
        : i(i)
        , j(j)
        , crossed(crossed) {}

    template <typename V>
    inline CostViol evaluateImpl(const EchelonData& data, const Route<V>& route1, const Route<V>& route2) {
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
            this->crossed = false;
            return forwardCostViol;
        } else {
            this->crossed = true;
            return crossedCostViol;
        }
    }

    template <typename V>
    inline void applyImpl(Route<V>& route1, Route<V>& route2) const {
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
    }
};

template <>
struct MoveTraits<InterTwoOptMove> {
    static constexpr MoveType type() { return MoveType::Inter; }
    static constexpr std::string name() { return "InterTwoOpt"; }
    static constexpr ApplyType applyType() { return ApplyType::RouteOnly; }
};

inline std::ostream& operator<<(std::ostream& os, const InterTwoOptMove& move) {
    return os << fmt::format("{}(i={}, j={})", MoveTraits<InterTwoOptMove>::name(), move.i, move.j);
}
template <>
struct fmt::formatter<InterTwoOptMove> : fmt::ostream_formatter {};
