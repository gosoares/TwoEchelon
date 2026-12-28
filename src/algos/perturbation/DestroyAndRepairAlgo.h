#pragma once

#include <vector>

#include "algos/destroy/DestroyAlgo.h"
#include "algos/perturbation/IPerturbationAlgo.h"
#include "algos/repair/IRepairAlgo.h"
#include "data/EchelonData.h"
#include "data/SearchContext.h"
#include "data/Solution.h"
#include "data/Vertex.h"

/**
 * @brief Implementation of a perturbation algorithm that combines destroy and repair operations
 *
 * This algorithm first destroys part of a solution using a destroy algorithm,
 * then repairs it using a repair algorithm. This approach allows the search to
 * explore different areas of the solution space by partially reconstructing solutions.
 */
struct DestroyAndRepairAlgo : public IPerturbationAlgo {
    DestroyAlgo& destroyAlgo;
    IRepairAlgo& repairAlgo;

    /**
     * @brief Construct a new Destroy And Repair Algorithm
     *
     * @param destroyAlgo The algorithm used to destroy parts of the solution
     * @param repairAlgo The algorithm used to repair the destroyed solution
     */
    DestroyAndRepairAlgo(DestroyAlgo& destroyAlgo, IRepairAlgo& repairAlgo)
        : destroyAlgo(destroyAlgo)
        , repairAlgo(repairAlgo) {}

    /**
     * @brief Template implementation for both echelon types
     */
    template <typename V>
    void perturb(EchelonSolution<V>& solution, SearchContext& context, const EchelonData& data) {
        auto removedVertices = this->destroyAlgo.destroy(data, context, solution);

        // Calculate demands for removed vertices
        std::vector<int> demands(data.demands);
        for (const auto& vertex : removedVertices) {
            demands[VertexTraits<V>::id(vertex)] = data.getDeliveredDemand(vertex);
        }

        // Repair solution with updated demands and context
        for (auto& route : solution) route.syncStats(data);
        this->repairAlgo.repair(solution, data, context, demands);
        context.barredSatellite = -1;  // the restriction holds for one repair only
    }

    /**
     * @brief Perturbs a first echelon solution by destroying and repairing it
     *
     * @param solution The first echelon solution to be perturbed
     * @param context The current search context
     * @param data The echelon data
     */
    void perturb(EchelonSolution<FeVertex>& solution, SearchContext& context, const EchelonData& data) override {
        perturb<FeVertex>(solution, context, data);
    }

    /**
     * @brief Perturbs a second echelon solution by destroying and repairing it
     *
     * @param solution The second echelon solution to be perturbed
     * @param data The echelon data
     * @param context The current search context
     */
    void perturb(EchelonSolution<int>& solution, SearchContext& context, const EchelonData& data) override {
        perturb<int>(solution, context, data);
    }
};
