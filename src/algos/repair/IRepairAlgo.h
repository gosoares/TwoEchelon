#pragma once

#include <vector>

#include "algos/repair/FirstEchelonSplit.h"
#include "data/Data.h"
#include "data/EchelonData.h"
#include "data/SearchContext.h"
#include "data/Solution.h"

struct IRepairAlgo {
    virtual ~IRepairAlgo() = default;

    /**
     * @brief Repairs a first echelon solution by inserting vertices based on remaining demands.
     * @param sol The solution to repair.
     * @param data The echelon data.
     * @param context The current search context (e.g., closed satellites).
     * @param demands Vector indicating the remaining demand for each destination vertex.
     */
    virtual void repair(
        EchelonSolution<FeVertex>& sol,
        const EchelonData& data,
        const SearchContext& context,
        const std::vector<int>& demands
    ) = 0;
    virtual void repair(
        EchelonSolution<int>& sol,
        const EchelonData& data,
        const SearchContext& context,
        const std::vector<int>& demands
    ) = 0;

    /**
     * @brief Constructs a new solution from scratch using cheapest insertion.
     */
    Solution construct(const Data& data, const SearchContext& context);

    /**
     * @brief Repairs an existing solution by inserting unassigned vertices.
     * First repairs second echelon routes, then rebuilds the first echelon.
     */
    void completeRepair(Solution& solution, const Data& data, const SearchContext& context);

    /**
     * @brief Rebuilds the first echelon routes for the current satellite demands with
     * FirstEchelonSplit. If the demand exceeds the fleet capacity, falls back to full-truckload
     * routes plus the general repair method, which minimises the violation.
     * @param solution Solution to be repaired
     * @param data Data specific to the echelon
     * @param context The current search context (e.g., closed satellites)
     */
    void reconstructFirstEchelon(Solution& solution, const Data& data, const SearchContext& context);

    /** @brief First echelon plans requested and how many of them were already known. */
    const MemoStatistics& firstEchelonStatistics() const { return firstEchelonSplit.statistics(); }

   private:
    FirstEchelonSplit firstEchelonSplit;

   protected:
    /**
     * @brief Calculates the cost of inserting a vertex at a specific position in a route.
     * @tparam V Type of vertex (int for second echelon, FeVertex for first echelon)
     * @param route The route to calculate insertion cost for
     * @param data The echelon-specific data
     * @param vertex The vertex to be inserted
     * @param position The position to insert at
     * @return The change in total distance when inserting the vertex
     */
    template <typename V>
    inline double getInsertionCost(const Route<V>& route, const EchelonData& data, V vertex, int position) const;

    /**
     * @brief Get the vertices from all destinations in `data` that still have demand to be delivered.
     * */
    std::vector<FeVertex> getMissingVertices(
        const EchelonSolution<FeVertex>& solution, const EchelonData& data, const std::vector<int>& demands
    ) const;

    /**
     * @brief Get the vertices from all destinations in `data` that are not visited in `solution`.
     * */
    std::vector<int> getMissingVertices(
        const EchelonSolution<int>& solution, const EchelonData& data, const std::vector<int>& demands
    ) const;
};

template <typename V>
inline double IRepairAlgo::getInsertionCost(
    const Route<V>& route, const EchelonData& data, V vertex, int position
) const {
    int prev = route.getPrevId(position);
    int next = route.getNextId(position - 1);
    return data.distance(prev, vertex) + data.distance(vertex, next) - data.distance(prev, next);
}
