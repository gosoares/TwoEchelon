#pragma once

#include <data/Data.h>
#include <ilcplex/ilocplex.h>

#include <memory>

#include "data/RoutePool.h"
#include "data/Solution.h"

struct SpData {
    const RoutePool<int>& pool;  ///< Second echelon route pool

    std::vector<PoolRoute> routes;
    std::vector<size_t> routeHashes;  ///< Hashes of the routes in the pool

    std::shared_ptr<Solution> bestSolution;

    // stores data necessary to recover the solution;
    const Data& data;
    const IloArray<IloArray<IloBoolVarArray>>& x;
    const IloBoolVarArray& y;
    const IloArray<IloNumVarArray>& W;

    // For recovering values from the model
    IloArray<IloArray<IloNumArray>> xValues;
    IloNumArray yValues;
    IloArray<IloNumArray> WValues;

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
        // Initialize variable values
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

    // Function to recover the solution from the CPLEX model
    std::shared_ptr<Solution> recoverSolution(
        const IloArray<IloArray<IloNumArray>>& xValues, const IloNumArray& yValues, const IloArray<IloNumArray>& WValues
    ) const {
        // ############ Build Solution ##############
        auto solution = std::make_shared<Solution>(data.nbSatellites);

        // Build first echelon routes
        for (int v = 0; v < data.fe.nbVehicles; v++) {
            std::vector<int> route;
            int current = 0;  // start from depot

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
