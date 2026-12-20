/**
 * @file SetPartitioning.h
 * @brief CPLEX set-partitioning phase that recombines the second-echelon routes collected by the ILS.
 *
 * The model is a MIP that mixes two parts:
 *  - Second echelon: a classical set-partitioning formulation over the pool of feasible routes found during
 *    the ILS (`RoutePool<int>`, see `SpData::routes`). One binary `y[r]` per pool route.
 *  - First echelon: an arc-based flow formulation with one binary `x[i][j][v]` per vehicle `v` and arc (i, j)
 *    between depot (0) and satellites (1..nbSatellites), plus load variables `I` (load on an arc), `W`
 *    (demand dropped at a satellite by a vehicle) and `T` (total demand of a satellite). Split deliveries
 *    are allowed: several first-echelon vehicles may serve the same satellite.
 *
 * The two parts are coupled by `T[s]`: the load of the selected second-echelon routes leaving satellite `s`
 * must equal the total demand delivered to `s` by the first-echelon vehicles.
 *
 * The solve is warm started with the ILS best solution (MIP start) and driven by two callbacks that share
 * `SpData::bestSolution` (see MyIncumbentCallback.h and MyBranchCallback.h).
 */
#pragma once

#include <ilcplex/ilocplex.h>

#include <algorithm>
#include <cmath>
#include <ranges>
#include <unordered_map>
#include <vector>

#include "algos/IteratedLocalSearchAlgo.h"
#include "algos/sp/MyBranchCallback.h"
#include "algos/sp/MyIncumbentCallback.h"
#include "algos/sp/SpData.h"
#include "data/Data.h"
#include "data/RoutePool.h"
#include "util/Logger.h"

/** @brief Outcome of a set-partitioning run. */
struct SPResult {
    /// Best solution known at the end (ILS start solution, an ILS-improved incumbent or a MIP incumbent);
    /// falls back to the validated ILS warm-start solution when the time limit is hit without a MIP incumbent.
    std::shared_ptr<Solution> solution = nullptr;
    /// "Optimal", "TimeLimit:Feasible", "TimeLimit:NoSolution" or "UserAbort" (aborted by a callback).
    std::string terminationStatus;
    int executionTime;  ///< CPLEX solve time, in milliseconds
};

/**
 * @brief Set-partitioning MIP over the second-echelon route pool, coupled to a first-echelon flow model.
 *
 * The model is built once in the constructor and solved by `run`.
 *
 * Objective: minimize first-echelon arc distances (`x`) plus the cost of the selected pool routes (`y`).
 *
 * Constraints (all in the constructor):
 *  - first echelon: flow conservation at satellites per vehicle, each vehicle leaves a vertex at most once,
 *    load flow `I` conserved except for the demand `W` dropped at each satellite, `I <= arcLoadUb * x` with
 *    self-loops and depot-returning loads fixed to 0, `W` coupled to satellite visits (`W <= arcLoadUb * visits`),
 *    depot load outflow equal to total delivered demand per vehicle, minimum FE departure lower bound,
 *    vehicle-usage symmetry breaking (`use[v] >= use[v+1]`), and `T[i]` equal to the sum of `W[i][v]`;
 *  - second echelon: every customer is covered by exactly one selected route, the selected routes leaving
 *    satellite `s` carry exactly `T[s]`, at most `maxVehiclesPerSource` routes per satellite and at most
 *    `se.nbVehicles` routes overall.
 *
 * Solver setup: CPLEX runs with a single thread (the callbacks mutate state shared through `spData`), RINS
 * and local-branching primal heuristics enabled, solution polishing activated at 55% of the time limit, and
 * the wall-clock limit passed to `run`.
 */
struct SetPartitioning {
    const Data& data;  ///< Problem data

    IloEnv env;
    IloModel model;
    IloCplex cplex;

    SpData spData;  ///< Route pool snapshot, incumbent solution and value buffers shared with the callbacks

    MyIncumbentCallback incumbentCallback;  ///< Improves each MIP incumbent with the ILS and tracks the best solution
    MyBranchCallback branchCallback;        ///< Prunes nodes and aborts the search using the best known cost

    IloArray<IloArray<IloBoolVarArray>> x;  ///< x[i,j,v]: 1 if vehicle `v` traverses edge (i, j)
    IloBoolVarArray y;                      ///< Second echelon route selection variables
    IloArray<IloNumVarArray> W;             ///< W[i,v]: Total demand delivered to satellite i by vehicle v
    IloArray<IloArray<IloNumVarArray>> I;   ///< I[i,j,v]: Load on vehicle v when leaving i for j
    IloNumVarArray T;                       ///< T[i]: Total demand delivered to sat i by all vehicles

    /**
     * @brief Builds the CPLEX model and registers the callbacks.
     *
     * @param data Problem data
     * @param pool Pool of feasible second-echelon routes; its routes become the `y` variables
     * @param ilsAlgo ILS used by the incumbent callback to improve every MIP incumbent
     * @param useCallbacks false leaves out the incumbent and branch callbacks, so the model runs on its own
     */
    SetPartitioning(
        const Data& data, const RoutePool<int>& pool, IteratedLocalSearchAlgo& ilsAlgo, bool useCallbacks = true
    )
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
        cplex.setParam(IloCplex::Param::Threads, 1);  // the callbacks share state (`spData`) and the ILS
        cplex.setParam(IloCplex::Param::MIP::Strategy::RINSHeur, 30);   // RINS neighborhood search around incumbent
        cplex.setParam(IloCplex::Param::MIP::Strategy::LBHeur, true);   // local branching around incumbent
        if (useCallbacks) {
            cplex.use(&incumbentCallback);
            cplex.use(&branchCallback);
        }

        const int nbFeVertices = data.nbSatellites + 1;  // depot + satellites
        const double feCap = static_cast<double>(data.fe.vehicleCapacity);
        double totalDemand = 0;
        for (int c : data.customers) {
            totalDemand += static_cast<double>(data.se.getDeliveredDemand(c));
        }
        const double arcLoadUb = std::min(feCap, totalDemand);

        // ############ INIT VARIABLES ##############
        // x and I are indexed [i][j][v] over depot + satellites; W only exists for satellites (index 0 unused)
        for (int i = 0; i < nbFeVertices; ++i) {
            x[i] = IloArray<IloBoolVarArray>(env, nbFeVertices);
            I[i] = IloArray<IloNumVarArray>(env, nbFeVertices);
            for (int j = 0; j < nbFeVertices; ++j) {
                x[i][j] = IloAdd(model, IloBoolVarArray(env, data.fe.nbVehicles));
                I[i][j] = IloAdd(model, IloNumVarArray(env, data.fe.nbVehicles, 0, arcLoadUb));

                // Self-loops and loads returning to the depot are fixed to 0 directly in variable bounds
                if (i == j || j == 0) {
                    for (int v = 0; v < data.fe.nbVehicles; ++v) {
                        I[i][j][v].setUB(0);
                    }
                }
                if (i == j) {
                    for (int v = 0; v < data.fe.nbVehicles; ++v) {
                        x[i][j][v].setUB(0);
                    }
                }
            }
        }
        for (int i : data.satellites) {
            W[i] = IloAdd(model, IloNumVarArray(env, data.fe.nbVehicles, 0, arcLoadUb));
            T[i].setUB(totalDemand);
        }

        // ############ Cache Data ##############
        // vertexRoutes[u]: indices of the pool routes that use vertex u: the routes visiting customer u or
        // starting at satellite u (a satellite index appears here through route.source)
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
                if (i == j) continue;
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

        // First echelon flow conservation: a vehicle that enters a satellite also leaves it
        // (the depot is excluded: vehicles may leave it, or stay idle)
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

        // A vehicle leaves each vertex at most once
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

        // Load flow conservation: the load leaving satellite i equals the load entering minus the demand dropped (W)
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

        // Vehicle capacity constraint (load only flows on active non-returning arcs)
        for (int i = 0; i < nbFeVertices; ++i) {
            for (int j = 0; j < nbFeVertices; ++j) {
                if (i == j || j == 0) continue;
                for (int v = 0; v < data.fe.nbVehicles; ++v) {
                    model.add(I[i][j][v] <= arcLoadUb * x[i][j][v]);
                }
            }
        }

        // Dropped load only at satellites actually visited by the vehicle
        for (int i : data.satellites) {
            for (int v = 0; v < data.fe.nbVehicles; ++v) {
                IloExpr visits(env);
                for (int j = 0; j < nbFeVertices; ++j) {
                    visits += x[j][i][v];
                }
                model.add(W[i][v] <= arcLoadUb * visits);
                visits.end();
            }
        }

        // Per-vehicle load balance: load leaving the depot equals total demand delivered by that vehicle
        for (int v = 0; v < data.fe.nbVehicles; ++v) {
            IloExpr out(env);
            IloExpr delivered(env);
            for (int j : data.satellites) {
                out += I[0][j][v];
                delivered += W[j][v];
            }
            model.add(out == delivered);
            out.end();
            delivered.end();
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

        // Minimum number of FE departures and vehicle-usage symmetry breaking (slot v used before v+1)
        {
            IloExpr departures(env);
            for (int v = 0; v < data.fe.nbVehicles; ++v) {
                IloExpr use(env);
                for (int j : data.satellites) {
                    use += x[0][j][v];
                }
                departures += use;
                if (v + 1 < data.fe.nbVehicles) {
                    IloExpr nextUse(env);
                    for (int j : data.satellites) {
                        nextUse += x[0][j][v + 1];
                    }
                    model.add(use >= nextUse);
                    nextUse.end();
                }
                use.end();
            }
            const double minDepartures = std::ceil(totalDemand / feCap - 1e-9);
            if (minDepartures > 0) model.add(departures >= minDepartures);
            departures.end();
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

        // Coupling: the load of the selected routes leaving satellite j equals the demand delivered to it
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
        for (size_t r = 0; r < spData.routes.size(); ++r) {
            totalVehicles += y[r];
        }
        model.add(totalVehicles <= data.se.nbVehicles);
        totalVehicles.end();
    }

    /**
     * @brief Solves the model, warm started with `initialSolution`.
     *
     * The search ends when CPLEX proves optimality, the time limit is reached, or a callback aborts it (the
     * best bound reached the best known cost, so no better solution exists in the pool model).
     *
     * @param initialSolution Solution used as MIP start and as the initial best solution of the callbacks
     * @param timeLimit CPLEX wall-clock limit, in seconds
     * @return Best solution found plus the termination status and the solve time
     * @throws std::runtime_error if CPLEX stops for any other reason without proving optimality
     */
    SPResult run(const Solution& initialSolution, int timeLimit) {
        // ############ Solve Model ##############
        SPDLOG_LOGGER_INFO(
            Logger::algo(), "Starting set partitioning. Using {} se routes.", this->spData.routes.size()
        );

        this->addMipStart(initialSolution);

        cplex.setParam(IloCplex::Param::TimeLimit, timeLimit);
        // Switch to CPLEX primal solution polishing in the final 45% of the MIP budget
        cplex.setParam(IloCplex::Param::MIP::PolishAfter::Time, 0.55 * static_cast<double>(timeLimit));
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
                result.solution = spData.bestSolution;  // validated ILS start remains the best known solution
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

        // bestSolution already includes the MIP start, the callbacks' incumbents and their ILS improvements
        result.solution = spData.bestSolution;

        SPDLOG_LOGGER_INFO(Logger::algo(), "SetPartitioning finished. Solution: {}", *(result.solution));

        return result;
    }

    /**
     * @brief Registers `solution` as a MIP start and as the initial best solution shared with the callbacks.
     *
     * Sets x (first echelon arcs per vehicle), y (pool routes selected, found by route hash), W (demand dropped
     * per satellite and vehicle), T (satellite demands) and I (load on each used arc). Arcs not listed keep the
     * value 0, so the start is a complete assignment. Every second-echelon route of `solution` must be in the
     * pool (the ILS pushes its best solutions there, so the starting solution is covered).
     *
     * Non-empty first-echelon routes are packed into the lowest vehicle slots `0..k-1` so the start
     * satisfies the vehicle-usage symmetry-breaking constraints.
     *
     * @param solution Feasible solution to warm start from
     */
    void addMipStart(const Solution& solution) {
        spData.bestSolution = std::make_shared<Solution>(solution);

        IloNumVarArray vars(env);
        IloNumArray vals(env);

        // Pack non-empty FE routes into the lowest vehicle slots to match usage symmetry breaking
        std::vector<int> routeOfSlot;
        routeOfSlot.reserve(solution.fe.size());
        for (int k = 0; k < static_cast<int>(solution.fe.size()); ++k) {
            if (solution.fe[k].size() > 0) routeOfSlot.push_back(k);
        }

        // add x values: depot -> satellites in route order -> back to the depot, for vehicle slot v
        for (int v = 0; v < static_cast<int>(routeOfSlot.size()); ++v) {
            const auto& route = solution.fe[routeOfSlot[v]];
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

        // add y values: map each solution route to its pool index by hash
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
        for (int v = 0; v < static_cast<int>(routeOfSlot.size()); ++v) {
            const auto& route = solution.fe[routeOfSlot[v]];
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

        // add I values: the load decreases along the route by the demand dropped at each satellite
        for (int v = 0; v < static_cast<int>(routeOfSlot.size()); ++v) {
            const auto& route = solution.fe[routeOfSlot[v]];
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
