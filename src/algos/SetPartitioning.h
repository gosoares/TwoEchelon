#include <ilcplex/ilocplex.h>

#include <ranges>

#include "data/Data.h"
#include "data/RoutePool.h"
#include "util/Logger.h"

struct SetPartitioning {
    const RoutePool<FeVertex>& fePool;  ///< First echelon route pool
    const RoutePool<int>& sePool;       ///< Second echelon route pool

    Solution run(const Data& data) {
        IloEnv env;
        IloModel model(env);
        IloCplex cplex(model);

        const auto nbFeVertices = data.nbSatellites + 1;
        const auto feVertices = std::ranges::iota_view<int, int>(0, nbFeVertices);
        const auto& satellites = data.satellites;
        const auto& customers = data.customers;
        const auto feVehicles = std::ranges::iota_view<int, int>(0, data.feData.nbVehicles);

        const std::vector<PoolRoute> seRoutes =
            this->sePool.routes | std::views::values | std::ranges::to<std::vector>();

        std::vector<std::vector<int>> vertexRoutes(customers.back() + 1, std::vector<int>());
        for (const auto& [r, route] : std::views::enumerate(seRoutes)) {
            vertexRoutes[route.source].push_back(r);
            for (const auto& vertex : route.vertices) {
                vertexRoutes[vertex].push_back(r);
            }
        }

        // ############ CREATE VARIABLES ##############

        // x[i][j][v] = 1 if vehicle `v` traverses edge (i, j)
        // I[i,j,v] = load on vehicle v when leaving i for j
        IloArray<IloArray<IloBoolVarArray>> x(env, nbFeVertices);
        IloArray<IloArray<IloNumVarArray>> I(env, nbFeVertices);
        for (int i : feVertices) {
            x[i] = IloArray<IloBoolVarArray>(env, nbFeVertices);
            I[i] = IloArray<IloNumVarArray>(env, nbFeVertices);
            for (int j : feVertices) {
                x[i][j] = IloAdd(model, IloBoolVarArray(env, data.feData.nbVehicles));
                I[i][j] = IloAdd(model, IloNumVarArray(env, data.feData.nbVehicles, 0, IloInfinity));
            }
        }

        // T[i] = total demand delivered to satellite i
        IloNumVarArray T(IloNumVarArray(env, nbFeVertices, 0, IloInfinity));
        for (int s : satellites) model.add(T[s]);

        // W[i,v] = total demand delivered to satellite i by vehicle v
        IloArray<IloNumVarArray> W(env, nbFeVertices);
        for (int i : satellites) {
            W[i] = IloAdd(model, IloNumVarArray(env, data.feData.nbVehicles, 0, IloInfinity));
        }

        // y[r] = 1 if route r is selected
        IloBoolVarArray y(IloAdd(model, IloBoolVarArray(env, seRoutes.size())));

        // ############ Objective Function ##############
        IloExpr obj(env);
        for (const auto& [i, j, v] : std::views::cartesian_product(feVertices, feVertices, feVehicles)) {
            // first echelon costs
            obj += data.feData.distance(i, j) * x[i][j][v];
        }
        for (const auto& [r, route] : std::views::enumerate(seRoutes)) {
            // second echelon costs
            obj += route.routeCost * y[r];
        }
        model.add(IloMinimize(env, obj));
        obj.end();

        // ############ Constraints ##############

        // First echelon flow conservation
        for (const auto& [i, v] : std::views::cartesian_product(satellites, feVehicles)) {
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

        // A vehicle serves a vertex at most once
        for (const auto& [i, v] : std::views::cartesian_product(feVertices, feVehicles)) {
            IloExpr outEdges(env);
            for (int j : feVertices) {
                outEdges += x[i][j][v];
            }
            model.add(outEdges <= 1);
            outEdges.end();
        }

        // Load flow conservation with demand delivered at satellites
        for (const auto& [i, v] : std::views::cartesian_product(satellites, feVehicles)) {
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

        // Vehicle capacity constraint
        for (const auto& [i, j, v] : std::views::cartesian_product(feVertices, feVertices, feVehicles)) {
            model.add(I[i][j][v] <= data.feData.vehicleCapacity * x[i][j][v]);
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
        for (int i : satellites) {
            IloExpr totalDelivered(env);
            for (int v : feVehicles) {
                totalDelivered += W[i][v];
            }
            model.add(totalDelivered == T[i]);
            totalDelivered.end();
        }

        // Each customer must be visited exactly once
        for (int i : customers) {
            IloExpr visits(env);
            for (int r : vertexRoutes[i]) {
                visits += y[r];
            }
            model.add(visits == 1);
            visits.end();
        }

        // Link the demand delivered from satellites to second echelon routes
        for (int j : satellites) {
            IloExpr satelliteDemand(env);
            for (int r : vertexRoutes[j]) {
                satelliteDemand += seRoutes[r].load * y[r];
            }
            model.add(satelliteDemand == T[j]);
            satelliteDemand.end();
        }

        // Maximum number of vehicles per satellite
        for (int i : satellites) {
            IloExpr nbVehicles(env);
            for (int r : vertexRoutes[i]) {
                nbVehicles += y[r];
            }
            model.add(nbVehicles <= data.seData.maxVehiclesPerSource);
            nbVehicles.end();
        }

        // Maximum total number of second echelon vehicles
        IloExpr totalVehicles(env);
        for (int r = 0; r < seRoutes.size(); ++r) {
            totalVehicles += y[r];
        }
        model.add(totalVehicles <= data.seData.nbVehicles);
        totalVehicles.end();

        // ############ Solve Model ##############
        SPDLOG_LOGGER_INFO(Logger::algo(), "Starting set partitioning. Using {} se routes.", seRoutes.size());

        cplex.setOut(env.getNullStream());  // suppress output
        cplex.setParam(IloCplex::Param::Threads, 1);
        cplex.solve();

        // ############ Build Solution ##############
        Solution solution(data.nbSatellites);

        // Build first echelon routes
        for (int v : feVehicles) {
            std::vector<int> route;
            int current = 0;  // start from depot

            while (true) {
                int next = -1;
                for (int j : feVertices) {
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
                auto& feRoute = solution.fe.newRoute(0);
                for (int satellite : route) {
                    feRoute.push_back(FeVertex{satellite, static_cast<int>(std::round(cplex.getValue(W[satellite][v])))}
                    );
                }
                feRoute.syncStats(data.feData);
            }
        }

        // Build second echelon routes
        for (int r = 0; r < seRoutes.size(); ++r) {
            if (cplex.getValue(y[r]) > 0.5) {
                const auto& poolRoute = seRoutes[r];
                auto& seRoute = solution.se.newRoute(poolRoute.source);
                seRoute.insert(seRoute.end(), poolRoute.vertices.begin(), poolRoute.vertices.end());
                seRoute.load = poolRoute.load;
                seRoute.costViol.cost = poolRoute.routeCost;
            }
        }
        solution.syncStats();

        SPDLOG_LOGGER_INFO(Logger::algo(), "SetPartitioning finished. Solution: {}", solution);

        return solution;
    }
};
