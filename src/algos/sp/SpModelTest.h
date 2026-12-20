#pragma once

#include <nlohmann/json.hpp>
#include <string>

#include "algos/IteratedLocalSearchAlgo.h"
#include "algos/sp/SetPartitioning.h"
#include "algos/sp/SetPartitioningFeRoutes.h"
#include "data/Data.h"
#include "data/RoutePool.h"
#include "data/Solution.h"

/**
 * @brief Comparison of first-echelon formulations of the set-partitioning model over one saved pool.
 *
 * Every arm solves the same second-echelon pool from the same starting solution, without callbacks, and reports
 * the LP relaxation bound, the status, objective, bound and gap at the limit, and the model size.
 */
namespace SpModelTest {

/**
 * @brief Runs the arc-flow model (`SetPartitioning`) without callbacks and measures it.
 *
 * @param data Problem data
 * @param pool Second-echelon pool
 * @param ils ILS object required by the model constructor (not used without callbacks)
 * @param start Starting solution used as MIP start
 * @param timeLimit MIP wall-clock limit, in seconds
 * @param lpTimeLimit LP relaxation wall-clock limit, in seconds
 * @return Figures of the run
 */
inline ModelTestResult runArcFlow(
    const Data& data,
    const RoutePool<int>& pool,
    IteratedLocalSearchAlgo& ils,
    const Solution& start,
    int timeLimit,
    int lpTimeLimit
) {
    SetPartitioning model(data, pool, ils, false);
    model.cplex.setOut(model.env.getNullStream());

    ModelTestResult result;
    {
        IloNumVarArray discrete(model.env);
        for (size_t r = 0; r < model.spData.routes.size(); ++r) discrete.add(model.y[r]);
        for (int i = 0; i <= data.nbSatellites; ++i) {
            for (int j = 0; j <= data.nbSatellites; ++j) {
                for (int v = 0; v < data.fe.nbVehicles; ++v) discrete.add(model.x[i][j][v]);
            }
        }
        IloConversion relax(model.env, discrete, ILOFLOAT);
        model.model.add(relax);
        model.cplex.setParam(IloCplex::Param::TimeLimit, lpTimeLimit);
        if (model.cplex.solve()) result.rootLpBound = model.cplex.getObjValue();
        result.rows = model.cplex.getNrows();
        model.model.remove(relax);
        relax.end();
        discrete.end();
    }

    const auto spResult = model.run(start, timeLimit);
    result.status = spResult.terminationStatus;
    result.solveSeconds = spResult.executionTime / 1000.0;
    result.columns = model.cplex.getNcols();
    if (spResult.terminationStatus == "Optimal" || spResult.terminationStatus == "TimeLimit:Feasible") {
        result.objective = model.cplex.getObjValue();
        result.gap = model.cplex.getMIPRelativeGap();
    }
    result.bestBound = model.cplex.getBestObjValue();
    return result;
}

/** @brief Runs the route-based first-echelon model with routes of at most `maxSatellites` satellites. */
inline ModelTestResult runFeRoutes(
    const Data& data,
    const RoutePool<int>& pool,
    const Solution& start,
    int maxSatellites,
    bool minTrucksCut,
    int timeLimit,
    int lpTimeLimit
) {
    SetPartitioningFeRoutes model(data, pool, maxSatellites, minTrucksCut);
    return model.run(start, timeLimit, lpTimeLimit);
}

/** @brief Serializes the figures of a model test. */
inline nlohmann::ordered_json toJson(const ModelTestResult& result) {
    nlohmann::ordered_json j;
    j["status"] = result.status;
    j["objective"] = result.objective;
    j["best_bound"] = result.bestBound;
    j["mip_gap"] = result.gap;
    j["solve_seconds"] = result.solveSeconds;
    j["root_lp_bound"] = result.rootLpBound;
    j["rows"] = result.rows;
    j["columns"] = result.columns;
    j["fe_route_variables"] = result.feRoutes;
    return j;
}

}  // namespace SpModelTest
