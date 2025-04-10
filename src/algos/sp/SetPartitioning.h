#pragma once

#include <ilcplex/ilocplex.h>

#include <ranges>
#include <unordered_map>

#include "algos/IteratedLocalSearchAlgo.h"
#include "algos/sp/MyBranchCallback.h"
#include "algos/sp/MyIncumbentCallback.h"
#include "algos/sp/SpData.h"
#include "data/Data.h"
#include "data/RoutePool.h"
#include "util/Logger.h"

struct SPResult {
    std::shared_ptr<Solution> solution = nullptr;
    std::string terminationStatus;
    int executionTime;  // in milliseconds
};

struct SetPartitioning {
    const Data& data;  ///< Problem data

    IloEnv env;
    IloModel model;
    IloCplex cplex;

    SpData spData;

    MyIncumbentCallback incumbentCallback;
    MyBranchCallback branchCallback;

    IloArray<IloArray<IloBoolVarArray>> x;  ///< x[i,j,v]: 1 if vehicle `v` traverses edge (i, j)
    IloBoolVarArray y;                      ///< Second echelon route selection variables
    IloArray<IloNumVarArray> W;             // W[i,v]: Total demand delivered to satellite i by vehicle v
    IloArray<IloArray<IloNumVarArray>> I;   ///< I[i,j,v]: Load on vehicle v when leaving i for j
    IloNumVarArray T;                       ///< T[i]: Total demand delivered to sat i by all vehicles

    SetPartitioning(const Data& data, const RoutePool<int>& pool, IteratedLocalSearchAlgo& ilsAlgo)
        : data(data)
        , env()
        , model(env)
        , cplex(model)
        , spData(env, pool, data, x, y, W)
        , incumbentCallback(env, spData, ilsAlgo)
        , branchCallback(env, spData)
        , x(env, data.nbSatellites + 1)
        , y(IloAdd(model, IloBoolVarArray(env, spData.routes.size())))  // y[r] = 1 if route r is selected
        , W(env, data.nbSatellites + 1)
        , I(env, data.nbSatellites + 1)
        , T(IloAdd(model, IloNumVarArray(env, data.nbSatellites + 1, 0, IloInfinity))) {
        // cplex.setOut(env.getNullStream());  // suppress output
        cplex.setParam(IloCplex::Param::Threads, 1);
        cplex.use(&incumbentCallback);
        cplex.use(&branchCallback);

        const int nbFeVertices = data.nbSatellites + 1;  // depot + satellites
        // ############ INIT VARIABLES ##############
        for (int i = 0; i < nbFeVertices; ++i) {
            x[i] = IloArray<IloBoolVarArray>(env, nbFeVertices);
            I[i] = IloArray<IloNumVarArray>(env, nbFeVertices);
            for (int j = 0; j < nbFeVertices; ++j) {
                x[i][j] = IloAdd(model, IloBoolVarArray(env, data.fe.nbVehicles));
                I[i][j] = IloAdd(model, IloNumVarArray(env, data.fe.nbVehicles, 0, IloInfinity));
            }
        }
        for (int i : data.satellites) {
            W[i] = IloAdd(model, IloNumVarArray(env, data.fe.nbVehicles, 0, IloInfinity));
        }

        // ############ Cache Data ##############
        std::vector<std::vector<int>> vertexRoutes(data.customers.back() + 1, std::vector<int>());
        for (size_t r = 0; r < spData.routes.size(); ++r) {
            const auto& route = spData.routes[r];
            vertexRoutes[route.source].push_back(r);
            for (const auto& vertex : route.vertices) {
                vertexRoutes[vertex].push_back(r);
            }
        }

        // ############ Objective Function ##############
        IloExpr obj(env);
        for (int i = 0; i < nbFeVertices; ++i) {
            for (int j = 0; j < nbFeVertices; ++j) {
                for (int v = 0; v < data.fe.nbVehicles; ++v) {
                    // first echelon costs
                    obj += data.fe.distance(i, j) * x[i][j][v];
                }
            }
        }
        for (size_t r = 0; r < spData.routes.size(); ++r) {
            // second echelon costs
            obj += spData.routes[r].routeCost * y[r];
        }
        model.add(IloMinimize(env, obj));
        obj.end();

        // ############ Constraints ##############

        // First echelon flow conservation
        for (int i : data.satellites) {
            for (int v = 0; v < data.fe.nbVehicles; ++v) {
                IloExpr outFlow(env);
                IloExpr inFlow(env);
                for (int j = 0; j < nbFeVertices; ++j) {
                    outFlow += x[i][j][v];
                    inFlow += x[j][i][v];
                }
                model.add(outFlow == inFlow);
                outFlow.end();
                inFlow.end();
            }
        }

        // A vehicle serves a vertex at most once
        for (int i = 0; i < nbFeVertices; ++i) {
            for (int v = 0; v < data.fe.nbVehicles; ++v) {
                IloExpr outEdges(env);
                for (int j = 0; j < nbFeVertices; ++j) {
                    outEdges += x[i][j][v];
                }
                model.add(outEdges <= 1);
                outEdges.end();
            }
        }

        // Load flow conservation with demand delivered at satellites
        for (int i : data.satellites) {
            for (int v = 0; v < data.fe.nbVehicles; ++v) {
                IloExpr outFlow(env);
                IloExpr inFlow(env);
                for (int j = 0; j < nbFeVertices; ++j) {
                    outFlow += I[i][j][v];
                    inFlow += I[j][i][v];
                }
                model.add(outFlow == inFlow - W[i][v]);
                outFlow.end();
                inFlow.end();
            }
        }

        // Vehicle capacity constraint
        for (int i = 0; i < nbFeVertices; ++i) {
            for (int j = 0; j < nbFeVertices; ++j) {
                for (int v = 0; v < data.fe.nbVehicles; ++v) {
                    model.add(I[i][j][v] <= data.fe.vehicleCapacity * x[i][j][v]);
                }
            }
        }

        // No incoming load to depot
        for (int v = 0; v < data.fe.nbVehicles; ++v) {
            IloExpr depotInFlow(env);
            for (int j = 0; j < nbFeVertices; ++j) {
                depotInFlow += I[j][0][v];
            }
            model.add(depotInFlow <= 0);
            depotInFlow.end();
        }

        // Link total demand delivered to each satellite
        for (int i : data.satellites) {
            IloExpr totalDelivered(env);
            for (int v = 0; v < data.fe.nbVehicles; ++v) {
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
                satelliteDemand += spData.routes[r].load * y[r];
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
        for (int r = 0; r < spData.routes.size(); ++r) {
            totalVehicles += y[r];
        }
        model.add(totalVehicles <= data.se.nbVehicles);
        totalVehicles.end();
    }

    SPResult run(const Solution& initialSolution, int timeLimit) {
        // ############ Solve Model ##############
        SPDLOG_LOGGER_INFO(
            Logger::algo(), "Starting set partitioning. Using {} se routes.", this->spData.routes.size()
        );

        this->addMipStart(initialSolution);

        cplex.setParam(IloCplex::Param::TimeLimit, timeLimit);
        cplex.solve();

        SPResult result;
        result.executionTime = static_cast<int>(cplex.getTime() * 1000);

        const auto cplexStatus = cplex.getCplexStatus();
        const auto status = cplex.getStatus();
        if (cplexStatus == IloCplex::CplexStatus::AbortTimeLim) {
            SPDLOG_LOGGER_WARN(Logger::algo(), "SP Time limit reached.");
            if (status == IloAlgorithm::Feasible) {
                result.terminationStatus = "TimeLimit:Feasible";  // reached time limit but has a feasible solution
            } else {
                result.terminationStatus = "TimeLimit:NoSolution";  // reached time limit without feasible solution
                SPDLOG_LOGGER_WARN(Logger::algo(), "SP: No feasible solution found.");
                return result;
            }
        } else if (cplexStatus == IloCplex::CplexStatus::AbortUser) {
            result.terminationStatus = "UserAbort";  // user aborted the process
        } else {
            if (status != IloAlgorithm::Optimal)
                throw std::runtime_error("Unexpected status: " + std::to_string(status));

            result.terminationStatus = "Optimal";
        }

        SPDLOG_LOGGER_INFO(
            Logger::algo(), "Status: {}, Objective: {:.2f}", std::to_string(status), cplex.getObjValue()
        );

        result.solution = spData.bestSolution;

        SPDLOG_LOGGER_INFO(Logger::algo(), "SetPartitioning finished. Solution: {}", *(result.solution));

        return result;
    }

    void addMipStart(const Solution& solution) {
        spData.bestSolution = std::make_shared<Solution>(solution);

        IloNumVarArray vars(env);
        IloNumArray vals(env);

        // add x values
        for (int v = 0; v < solution.fe.size(); v++) {
            const auto& route = solution.fe[v];
            auto prev = route.source;
            for (int i = 0; i < route.size(); i++) {
                const auto next = route.id(i);
                vars.add(x[prev][next][v]);
                vals.add(1);
                prev = next;
            }
            vars.add(x[prev][route.source][v]);
            vals.add(1);
        }

        // add y values
        std::unordered_map<size_t, int> posByHash;
        for (size_t r = 0; r < spData.routes.size(); ++r) {
            posByHash[spData.routeHashes[r]] = r;
        }
        auto hasher = std::hash<Route<int>>();
        for (auto& route : solution.se) {
            const auto hash = hasher(route);
            vars.add(y[posByHash[hash]]);
            vals.add(1);
        }

        // add W values
        for (int v = 0; v < solution.fe.size(); v++) {
            const auto& route = solution.fe[v];
            for (int i = 0; i < route.size(); i++) {
                vars.add(W[route.id(i)][v]);
                vals.add(route.demand(i, data.fe));
            }
        }

        // add T values
        for (int s : data.satellites) {
            vars.add(T[s]);
            vals.add(solution.satelliteDemands[s]);
        }

        // add I values
        for (int v = 0; v < solution.fe.size(); v++) {
            const auto& route = solution.fe[v];
            auto prev = route.source;
            int remainingLoad = route.load();
            for (int i = 0; i < route.size(); i++) {
                const auto next = route.id(i);
                vars.add(I[prev][next][v]);
                vals.add(remainingLoad);
                remainingLoad -= route.demand(i, data.fe);
                prev = next;
            }
            assert(remainingLoad == 0);
        }

        // add mip start
        cplex.addMIPStart(vars, vals);

        vars.end();
        vals.end();
    }
};
