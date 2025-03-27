#pragma once

#include "local_search/IMove.h"

template <size_t B>
struct NewRouteReinsertionMove : public IMove<NewRouteReinsertionMove<B>> {
    friend struct IMove<NewRouteReinsertionMove<B>>;

    Block<B> block;  // Positions of block to be removed from source route
    int source;      // the source vertex of the new route

    NewRouteReinsertionMove(size_t pos, int source)
        : block(pos)
        , source(source) {}

    template <typename V>
    inline CostViol evaluateImpl(const EchelonData& data, const Route<V>& route) const {
        const auto bPrev = route.getPrevId(block.first());  // Vertex before block
        const auto bNext = route.getNextId(block.last());   // Vertex after block
        const auto bFirst = route[block.first()];           // First vertex in block
        const auto bLast = route[block.last()];             // Last vertex in block

        const auto oldDist = data.distance(bPrev, bFirst) + data.distance(bLast, bNext);
        const auto newDist = data.distance(source, bFirst) + data.distance(bLast, source) + data.distance(bPrev, bNext);
        const auto deltaCost = newDist - oldDist;

        const auto blockLoad = route.getBlockLoad(block);
        const auto newRouteViol = std::max<int>(0, blockLoad - data.vehicleCapacity);
        const auto sourceRouteViol = std::max<int>(0, route.load() - blockLoad - data.vehicleCapacity);

        return CostViol(route.costViol.cost + deltaCost, newRouteViol + sourceRouteViol);
    }

    template <typename V>
    inline void applyImpl(const EchelonData& data, EchelonSolution<V>& sol, size_t r_index) const {
        const auto first = sol[r_index].begin() + block.pos;
        const auto last = first + B;

        // Create new route and insert block
        auto& newRoute = sol.newRoute(source);
        newRoute.insert(newRoute.begin(), first, last);
        sol[r_index].erase(first, last);

        // Update route statistics
        newRoute.syncStats(data);
        if (sol[r_index].empty()) {
            sol.erase(sol.begin() + r_index);
        } else {
            sol[r_index].syncStats(data);
        }
    }
};

template <size_t B>
struct MoveTraits<NewRouteReinsertionMove<B>> {
    static constexpr MoveType type() { return MoveType::Intra; }
    static const std::string name() { return fmt::format("NewRouteReinsertion<{}>", B); }
    static constexpr ApplyType applyType() { return ApplyType::SolutionModifying; }
};

template <size_t B>
std::ostream& operator<<(std::ostream& os, const NewRouteReinsertionMove<B>& move) {
    return os << fmt::format(
               "{}(pos={}, source={})", MoveTraits<NewRouteReinsertionMove<B>>::name(), move.block.pos, move.source
           );
}
template <size_t B>
struct fmt::formatter<NewRouteReinsertionMove<B>> : fmt::ostream_formatter {};
