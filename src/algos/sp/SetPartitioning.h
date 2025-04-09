#pragma once

#include <ilcplex/ilocplex.h>

#include <ranges>

#include "data/Data.h"
#include "data/RoutePool.h"
#include "util/Logger.h"

struct SPResult {
    std::unique_ptr<Solution> solution = nullptr;
    std::string terminationStatus;
    int executionTime;  // in milliseconds
};

struct SetPartitioning {
    const Data& data;                   ///< Problem data
    const RoutePool<FeVertex>& fePool;  ///< First echelon route pool
    const RoutePool<int>& sePool;       ///< Second echelon route pool

    const size_t nbFeVertices;
    const std::ranges::iota_view<int, int> feVertices;
    const std::ranges::iota_view<int, int> feVehicles;

    IloEnv env;
    IloModel model;

    IloArray<IloArray<IloBoolVarArray>> x;  ///< First echelon route selection variables
    IloBoolVarArray y;                      ///< Second echelon route selection variables
    IloArray<IloNumVarArray> W;             ///< Load delivered to each satellite by each vehicle

    std::vector<PoolRoute> seRoutes;

    SetPartitioning(const Data& data, const RoutePool<FeVertex>& fePool, const RoutePool<int>& sePool)
        : data(data)
        , fePool(fePool)
        , sePool(sePool)
        , nbFeVertices(data.nbSatellites + 1)
        , feVertices(std::ranges::iota_view<int, int>(0, nbFeVertices))
        , feVehicles(std::ranges::iota_view<int, int>(0, data.fe.nbVehicles))
        , env()
        , model(env)
        , x(env, nbFeVertices)
        , y(IloAdd(model, IloBoolVarArray(env, sePool.routes.size())))  // y[r] = 1 if route r is selected
        , W(env, nbFeVertices)
        , seRoutes(sePool.routes | std::ranges::views::values | std::ranges::to<std::vector>()) {
        std::vector<std::vector<int>> vertexRoutes(data.customers.back() + 1, std::vector<int>());
        for (size_t r = 0; r < seRoutes.size(); ++r) {
            const auto& route = seRoutes[r];
            vertexRoutes[route.source].push_back(r);
            for (const auto& vertex : route.vertices) {
                vertexRoutes[vertex].push_back(r);
            }
        }

        // ############ CREATE VARIABLES ##############

        // x[i][j][v] = 1 if vehicle `v` traverses edge (i, j)
        // I[i,j,v] = load on vehicle v when leaving i for j
        IloArray<IloArray<IloNumVarArray>> I(env, nbFeVertices);
        for (int i : feVertices) {
            x[i] = IloArray<IloBoolVarArray>(env, nbFeVertices);
            I[i] = IloArray<IloNumVarArray>(env, nbFeVertices);
            for (int j : feVertices) {
                x[i][j] = IloAdd(model, IloBoolVarArray(env, data.fe.nbVehicles));
                I[i][j] = IloAdd(model, IloNumVarArray(env, data.fe.nbVehicles, 0, IloInfinity));
            }
        }

        // T[i] = total demand delivered to satellite i
        IloNumVarArray T(IloNumVarArray(env, nbFeVertices, 0, IloInfinity));
        for (int s : data.satellites) model.add(T[s]);

        // W[i,v] = total demand delivered to satellite i by vehicle v
        for (int i : data.satellites) {
            W[i] = IloAdd(model, IloNumVarArray(env, data.fe.nbVehicles, 0, IloInfinity));
        }

        // ############ Objective Function ##############
        IloExpr obj(env);
        for (int i : feVertices) {
            for (int j : feVertices) {
                for (int v : feVehicles) {
                    // first echelon costs
                    obj += data.fe.distance(i, j) * x[i][j][v];
                }
            }
        }
        for (size_t r = 0; r < seRoutes.size(); ++r) {
            // second echelon costs
            obj += seRoutes[r].routeCost * y[r];
        }
        model.add(IloMinimize(env, obj));
        obj.end();

        // ############ Constraints ##############

        // First echelon flow conservation
        for (int i : data.satellites) {
            for (int v : feVehicles) {
                IloExpr outFlow(env);
                IloExpr inFlow(env);
                for (int j : feVertices) {
                    outFlow += x[i][j][v];
                    inFlow += x[j][i][v];
                }
                model.add(outFlow == inFlow);
                outFlow.end();
                inFlow.end();
            }
        }

        // A vehicle serves a vertex at most once
        for (int i : feVertices) {
            for (int v : feVehicles) {
                IloExpr outEdges(env);
                for (int j : feVertices) {
                    outEdges += x[i][j][v];
                }
                model.add(outEdges <= 1);
                outEdges.end();
            }
        }

        // Load flow conservation with demand delivered at satellites
        for (int i : data.satellites) {
            for (int v : feVehicles) {
                IloExpr outFlow(env);
                IloExpr inFlow(env);
                for (int j : feVertices) {
                    outFlow += I[i][j][v];
                    inFlow += I[j][i][v];
                }
                model.add(outFlow == inFlow - W[i][v]);
                outFlow.end();
                inFlow.end();
            }
        }

        // Vehicle capacity constraint
        for (int i : feVertices) {
            for (int j : feVertices) {
                for (int v : feVehicles) {
                    model.add(I[i][j][v] <= data.fe.vehicleCapacity * x[i][j][v]);
                }
            }
        }

        // No incoming load to depot
        for (int v : feVehicles) {
            IloExpr depotInFlow(env);
            for (int j : feVertices) {
                depotInFlow += I[j][0][v];
            }
            model.add(depotInFlow <= 0);
            depotInFlow.end();
        }

        // Link total demand delivered to each satellite
        for (int i : data.satellites) {
            IloExpr totalDelivered(env);
            for (int v : feVehicles) {
                totalDelivered += W[i][v];
            }
            model.add(totalDelivered == T[i]);
            totalDelivered.end();
        }

        // Each customer must be visited exactly once
        for (int i : data.customers) {
            IloExpr visits(env);
            for (int r : vertexRoutes[i]) {
                visits += y[r];
            }
            model.add(visits == 1);
            visits.end();
        }

        // Link the demand delivered from satellites to second echelon routes
        for (int j : data.satellites) {
            IloExpr satelliteDemand(env);
            for (int r : vertexRoutes[j]) {
                satelliteDemand += seRoutes[r].load * y[r];
            }
            model.add(satelliteDemand == T[j]);
            satelliteDemand.end();
        }

        // Maximum number of vehicles per satellite
        for (int i : data.satellites) {
            IloExpr nbVehicles(env);
            for (int r : vertexRoutes[i]) {
                nbVehicles += y[r];
            }
            model.add(nbVehicles <= data.se.maxVehiclesPerSource);
            nbVehicles.end();
        }

        // Maximum total number of second echelon vehicles
        IloExpr totalVehicles(env);
        for (int r = 0; r < seRoutes.size(); ++r) {
            totalVehicles += y[r];
        }
        model.add(totalVehicles <= data.se.nbVehicles);
        totalVehicles.end();
    }

    SPResult run(int timeLimit) {
        // ############ Solve Model ##############
        SPDLOG_LOGGER_INFO(Logger::algo(), "Starting set partitioning. Using {} se routes.", this->seRoutes.size());

        IloCplex cplex(this->model);
        cplex.setOut(env.getNullStream());  // suppress output
        cplex.setParam(IloCplex::Param::Threads, 1);
        cplex.setParam(IloCplex::Param::TimeLimit, timeLimit);
        cplex.solve();

        SPResult result;
        result.executionTime = static_cast<int>(cplex.getTime() * 1000);

        const auto status = cplex.getStatus();
        if (cplex.getCplexStatus() == IloCplex::CplexStatus::AbortTimeLim) {
            SPDLOG_LOGGER_WARN(Logger::algo(), "SP Time limit reached.");
            if (status == IloAlgorithm::Feasible) {
                result.terminationStatus = "Feasible";  // reached time limit but has a feasible solution
            } else {
                result.terminationStatus = "TimeLimit";  // reached time limit without feasible solution
                SPDLOG_LOGGER_WARN(Logger::algo(), "SP: No feasible solution found.");
                return result;
            }
        } else {
            if (status != IloAlgorithm::Optimal)
                throw std::runtime_error("Unexpected status: " + std::to_string(status));

            result.terminationStatus = "Optimal";
        }

        SPDLOG_LOGGER_INFO(
            Logger::algo(), "Status: {}, Objective: {:.2f}", std::to_string(status), cplex.getObjValue()
        );

        result.solution = getSolution(data, cplex, x, y, W, seRoutes);

        SPDLOG_LOGGER_INFO(Logger::algo(), "SetPartitioning finished. Solution: {}", *(result.solution));

        return result;
    }

    static std::unique_ptr<Solution> getSolution(
        const Data& data,
        const IloCplex& cplex,
        const IloArray<IloArray<IloBoolVarArray>>& x,
        const IloBoolVarArray& y,
        const IloArray<IloNumVarArray>& W,
        const std::vector<PoolRoute> seRoutes
    ) {
        // ############ Build Solution ##############
        auto solution = std::make_unique<Solution>(data.nbSatellites);

        // Build first echelon routes
        for (int v = 0; v < data.fe.nbVehicles; v++) {
            std::vector<int> route;
            int current = 0;  // start from depot

            while (true) {
                int next = -1;
                for (int j = 0; j <= data.nbSatellites; j++) {
                    if (cplex.getValue(x[current][j][v]) > 0.5) {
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
                    feRoute.push_back(
                        FeVertex{satellite, static_cast<int>(std::round(cplex.getValue(W[satellite][v])))}
                    );
                }
                feRoute.syncStats(data.fe);
            }
        }

        // Build second echelon routes
        for (int r = 0; r < seRoutes.size(); ++r) {
            if (cplex.getValue(y[r]) > 0.5) {
                const auto& poolRoute = seRoutes[r];
                auto& seRoute = solution->se.newRoute(poolRoute.source);
                seRoute.insert(seRoute.end(), poolRoute.vertices.begin(), poolRoute.vertices.end());
                seRoute.syncStats(data.se);
            }
        }
        solution->syncStats();

        return solution;
    }
};
