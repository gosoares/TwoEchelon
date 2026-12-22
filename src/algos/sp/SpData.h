#pragma once

#include <data/Data.h>
#include <ilcplex/ilocplex.h>

#include <memory>

#include "data/RoutePool.h"
#include "data/Solution.h"

/** @brief One incumbent of the set-partitioning MIP. */
struct SpIncumbent {
    int time;             ///< When its local search ended, in milliseconds since the start of the run
    double cost;          ///< Cost of the incumbent
    double improvedCost;  ///< Cost after the local search started from it
};

/**
 * @brief State shared between the set-partitioning model and its CPLEX callbacks.
 *
 * Holds a snapshot of the second-echelon route pool (one entry per `y` variable, same order), the best
 * solution known so far, and references to the model variables so that callbacks can read their values and
 * turn them back into a `Solution` (`recoverSolution`). The value buffers (`xValues`, `yValues`, `WValues`) are
 * allocated once and refilled by the incumbent callback.
 */
struct SpData {
    const RoutePool<int>& pool;  ///< Second echelon route pool

    std::vector<PoolRoute> routes;    ///< Snapshot of the pool taken at construction; routes[r] <-> y[r]
    std::vector<size_t> routeHashes;  ///< Hashes of the routes in the pool (routeHashes[r] is the hash of routes[r])

    /// Best solution found so far (ILS start, MIP incumbents and their ILS improvements). Used as cutoff by the
    /// callbacks, so it must be set (`addMipStart`) before the solve starts.
    std::shared_ptr<Solution> bestSolution;

    std::vector<SpIncumbent> incumbents;  ///< MIP incumbents in the order in which they were found

    // stores data necessary to recover the solution;
    const Data& data;
    const IloArray<IloArray<IloBoolVarArray>>& x;
    const IloBoolVarArray& y;
    const IloArray<IloNumVarArray>& W;

    // For recovering values from the model (filled by the incumbent callback)
    IloArray<IloArray<IloNumArray>> xValues;
    IloNumArray yValues;
    IloArray<IloNumArray> WValues;

    /**
     * @brief Snapshots the route pool and allocates the value buffers.
     *
     * @param env CPLEX environment owning the buffers
     * @param pool Second echelon route pool; copied into `routes`/`routeHashes`
     * @param data Problem data
     * @param x,y,W Model variables (only referenced, not copied: `SetPartitioning` builds them
     *              after this object, so they are not populated yet at construction)
     */
    SpData(
        IloEnv& env,
        const RoutePool<int>& pool,
        const Data& data,
        const IloArray<IloArray<IloBoolVarArray>>& x,
        const IloBoolVarArray& y,
        const IloArray<IloNumVarArray>& W
    )
        : pool(pool)
        , routes(pool.getRoutes())
        , routeHashes(pool.getHashes())
        , bestSolution(nullptr)
        , data(data)
        , x(x)
        , y(y)
        , W(W)
        , xValues(env, data.nbSatellites + 1)
        , yValues(env, routes.size())
        , WValues(env, data.nbSatellites + 1) {
        // Initialize variable values: xValues[i][j][v] over depot + satellites, WValues[s][v] per satellite
        for (int i = 0; i < data.nbSatellites + 1; ++i) {
            xValues[i] = IloArray<IloNumArray>(env, data.nbSatellites + 1);
            for (int j = 0; j < data.nbSatellites + 1; ++j) {
                xValues[i][j] = IloNumArray(env, data.fe.nbVehicles);
            }
        }
        for (int i : data.satellites) {
            WValues[i] = IloNumArray(env, data.fe.nbVehicles);
        }
    };

    /**
     * @brief Rebuilds a `Solution` from the values of the model variables.
     *
     * First echelon: for each vehicle, follows the arcs with x > 0.5 starting at the depot and creates a route
     * whose vertices carry the (rounded) demand `W` dropped there. Second echelon: every pool route with
     * y > 0.5 is added as a route from its source satellite. Vehicles with no arc out of the depot are skipped.
     *
     * @param xValues Arc values per vehicle, indexed [i][j][v]
     * @param yValues Pool route selection values
     * @param WValues Demand delivered to each satellite by each vehicle, indexed [satellite][v]
     * @return Solution with statistics synchronized
     */
    std::shared_ptr<Solution> recoverSolution(
        const IloArray<IloArray<IloNumArray>>& xValues, const IloNumArray& yValues, const IloArray<IloNumArray>& WValues
    ) const {
        // ############ Build Solution ##############
        auto solution = std::make_shared<Solution>(data.nbSatellites);

        // Build first echelon routes
        for (int v = 0; v < data.fe.nbVehicles; v++) {
            std::vector<int> route;
            int current = 0;  // start from depot
            // Follow the unique outgoing arc of each vertex until the route returns to the depot

            while (true) {
                int next = -1;
                for (int j = 0; j <= data.nbSatellites; j++) {
                    if (xValues[current][j][v] > 0.5) {
                        next = j;
                        break;
                    }
                }
                if (next == -1 || next == 0) break;  // back to depot or no next vertex

                route.push_back(next);
                current = next;
            }

            if (!route.empty()) {
                auto& feRoute = solution->fe.newRoute(0);
                for (int satellite : route) {
                    feRoute.push_back(FeVertex{satellite, static_cast<int>(std::round(WValues[satellite][v]))});
                }
                feRoute.syncStats(data.fe);
            }
        }

        // Build second echelon routes
        for (int r = 0; r < routes.size(); ++r) {
            if (yValues[r] > 0.5) {
                const auto& poolRoute = routes[r];
                auto& seRoute = solution->se.newRoute(poolRoute.source);
                seRoute.insert(seRoute.end(), poolRoute.vertices.begin(), poolRoute.vertices.end());
                seRoute.syncStats(data.se);
            }
        }
        solution->syncStats();

        return solution;
    }
};
