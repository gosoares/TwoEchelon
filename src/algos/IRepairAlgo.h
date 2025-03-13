#pragma once

#include <vector>

#include "data/Data.h"
#include "data/EchelonData.h"
#include "data/Solution.h"

struct IRepairAlgo {
    virtual ~IRepairAlgo() = default;

    virtual void repair(EchelonSolution<FeVertex>& sol, const EchelonData& data, const std::vector<int>& demands) = 0;
    virtual void repair(EchelonSolution<int>& sol, const EchelonData& data, const std::vector<int>& demands) = 0;

    /**
     * @brief Constructs a new solution from scratch using cheapest insertion.
     */
    Solution construct(const Data& data);

    /**
     * @brief Repairs an existing solution by inserting unassigned vertices.
     * First repairs second echelon routes, then creates full-truckload routes for
     * satellites with excess demand, and finally repairs first echelon routes.
     */
    void completeRepair(Solution& solution, const Data& data);

    /**
     * @brief Repairs the first echelon routes by first creating full-truckload routes for
     * satellites with excess demand, them calling the general repair method.
     * @param sol Solution to be repaired
     * @param data Data specific to the echelon
     */
    void reconstructFirstEchelon(Solution& solution, const Data& data);

   protected:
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
