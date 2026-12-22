#pragma once

#include <algorithm>
#include <limits>
#include <map>
#include <vector>

#include "data/EchelonData.h"
#include "data/Vertex.h"
#include "util/CallStatistics.h"

/**
 * @brief Builds first-echelon routes by optimally splitting a tour of the satellites.
 *
 * For a given visiting order ("giant tour") of the satellites, the demands are laid out on a load
 * axis and cut into consecutive truckloads, so that a satellite may be served by several vehicles
 * (split deliveries). The cheapest cutting is a shortest path over the satellite ends, with one
 * layer per route when the fleet limit is binding. Orders are enumerated for up to
 * MAX_ENUMERATED satellites and improved by relocate, swap and reversal moves otherwise.
 *
 * Cuts inside a satellite's demand need no state of their own. By the triangle inequality, such a
 * cut can move forward along the load axis, at no extra distance and with no extra route, until the
 * route before it is full or the cut reaches a satellite end. An optimal cutting is therefore a
 * sequence of chains: each chain starts at a satellite end, all its routes but the last are full,
 * and the last one stops at a satellite end.
 *
 * The result depends only on the demand vector, so it is memoised.
 */
class FirstEchelonSplit {
   public:
    /** Routes from the depot, each stop carrying the quantity delivered to that satellite. */
    using Plan = std::vector<std::vector<FeVertex>>;

    static constexpr int MAX_ENUMERATED = 6;
    static constexpr size_t MAX_CACHED_PLANS = 100000;

    /**
     * @brief Routes delivering `demands` (indexed by satellite id).
     *
     * The total demand must not exceed the capacity of the whole first-echelon fleet.
     * The returned reference is valid until the next call.
     */
    const Plan& solve(const EchelonData& data, const std::vector<int>& demands) {
        if (cachedData != &data || cache.size() >= MAX_CACHED_PLANS) {
            cache.clear();
            cachedData = &data;
        }
        auto entry = cache.find(demands);
        if (!cacheStatistics.record(entry != cache.end())) entry = cache.emplace(demands, build(data, demands)).first;
        return entry->second;
    }

    /** @brief Calls of `solve` and how many of them were answered from the memo. */
    const MemoStatistics& statistics() const { return cacheStatistics; }

   private:
    MemoStatistics cacheStatistics;
    std::map<std::vector<int>, Plan> cache;
    const EchelonData* cachedData = nullptr;

    // Scratch buffers of the split, indexed by the number s of tour satellites already served
    std::vector<int> load;        ///< demand of the first s satellites of the tour
    std::vector<double> path;     ///< tour length from the first to the s-th satellite
    std::vector<double> toDepot;  ///< distance between the s-th satellite and the depot

    /** Cheapest way found to serve a tour prefix that ends at a satellite end. */
    struct Label {
        double cost;
        int routes;       ///< number of routes used
        int start;        ///< satellite end where the last chain starts
        int startRoutes;  ///< number of routes used before that chain
    };
    std::vector<Label> labels;   ///< one label per satellite end, fleet limit ignored
    std::vector<Label> layered;  ///< one label per route count and satellite end

    Plan build(const EchelonData& data, const std::vector<int>& demands) {
        std::vector<int> active;  // satellites with demand, sorted by id
        for (const int satellite : data.destinations) {
            if (demands[satellite] > 0) active.push_back(satellite);
        }
        if (active.empty()) return {};

        const int m = static_cast<int>(active.size());
        std::vector<int> bestTour = active;
        double bestCost = std::numeric_limits<double>::max();

        if (m <= MAX_ENUMERATED) {
            do {
                if (m > 1 && active.front() > active.back()) continue;  // mirror image of another tour
                const double cost = split(data, demands, active, nullptr);
                if (cost < bestCost) {
                    bestCost = cost;
                    bestTour = active;
                }
            } while (std::next_permutation(active.begin(), active.end()));
        } else {
            // Two starting orders: nearest neighbour from the depot, and decreasing demand
            std::vector<int> nearest = active;
            for (int i = 0, previous = 0; i < m; ++i) {
                auto next = std::min_element(nearest.begin() + i, nearest.end(), [&](int a, int b) {
                    return data.distance(previous, a) < data.distance(previous, b);
                });
                std::iter_swap(nearest.begin() + i, next);
                previous = nearest[i];
            }
            std::vector<int> bySize = active;
            std::stable_sort(bySize.begin(), bySize.end(), [&](int a, int b) { return demands[a] > demands[b]; });

            for (auto* start : {&nearest, &bySize}) {
                const double cost = improve(data, demands, *start);
                if (cost < bestCost) {
                    bestCost = cost;
                    bestTour = *start;
                }
            }
        }

        Plan plan;
        split(data, demands, bestTour, &plan);
        return plan;
    }

    /** @brief Cost of the cheapest split of `tour`; fills `plan` with its routes if given. */
    double split(const EchelonData& data, const std::vector<int>& demands, const std::vector<int>& tour, Plan* plan) {
        const int m = static_cast<int>(tour.size());
        const int maxRoutes = data.nbVehicles;
        const Label unreached{std::numeric_limits<double>::max(), 0, -1, 0};

        load.assign(m + 1, 0);
        path.assign(m + 1, 0.0);
        toDepot.assign(m + 1, 0.0);
        for (int s = 1; s <= m; ++s) {
            load[s] = load[s - 1] + demands[tour[s - 1]];
            if (s > 1) path[s] = path[s - 1] + data.distance(tour[s - 2], tour[s - 1]);
            toDepot[s] = data.distance(tour[s - 1], 0);
        }

        // Shortest path over the satellite ends, ignoring the fleet limit
        labels.assign(m + 1, unreached);
        labels[0].cost = 0.0;
        for (int s = 0; s < m; ++s) {
            const int before = labels[s].routes;
            extendChain(data.vehicleCapacity, s, labels[s].cost, [&](int end, int chainRoutes, double cost) {
                if (cost < labels[end].cost - 1e-9) labels[end] = {cost, before + chainRoutes, s, before};
                return true;
            });
        }
        if (labels[m].routes <= maxRoutes) {
            if (plan) {
                plan->clear();
                for (int end = m; end > 0; end = labels[end].start) {
                    addChain(data.vehicleCapacity, tour, labels[end].start, end, *plan);
                }
            }
            return labels[m].cost;
        }

        // The fleet limit is binding: one layer per route
        const int width = m + 1;
        layered.assign((maxRoutes + 1) * width, unreached);
        layered[0].cost = 0.0;
        for (int s = 0; s < m; ++s) {
            for (int before = 0; before < maxRoutes; ++before) {
                const double startCost = layered[before * width + s].cost;
                if (startCost == unreached.cost) continue;
                extendChain(data.vehicleCapacity, s, startCost, [&](int end, int chainRoutes, double cost) {
                    const int routes = before + chainRoutes;
                    if (routes > maxRoutes) return false;
                    Label& label = layered[routes * width + end];
                    if (cost < label.cost - 1e-9) label = {cost, routes, s, before};
                    return true;
                });
            }
        }
        int bestRoutes = 1;
        for (int r = 2; r <= maxRoutes; ++r) {
            if (layered[r * width + m].cost < layered[bestRoutes * width + m].cost) bestRoutes = r;
        }
        if (plan) {
            plan->clear();
            for (int end = m, routes = bestRoutes; end > 0;) {
                const Label& label = layered[routes * width + end];
                addChain(data.vehicleCapacity, tour, label.start, end, *plan);
                end = label.start;
                routes = label.startRoutes;
            }
        }
        return layered[bestRoutes * width + m].cost;
    }

    /**
     * @brief Enumerate the chains of routes that start at satellite end `start`.
     *
     * All routes of a chain leave full except the last one, which stops at a satellite end.
     * @param capacity Vehicle capacity.
     * @param start Number of tour satellites served before the chain.
     * @param cost Cost of serving them.
     * @param reach Called as reach(end, routes, cost) for every satellite end that a chain of
     * `routes` routes can stop at; returns false to abandon longer chains.
     */
    template <typename Reach>
    void extendChain(int capacity, int start, double cost, Reach&& reach) const {
        const int m = static_cast<int>(load.size()) - 1;
        int served = load[start];  // load served before the current route
        int first = start + 1;     // first satellite of the current route
        for (int routes = 1;; ++routes) {
            const double base = cost + toDepot[first] - path[first];
            int end = first;
            for (; end <= m && load[end] <= served + capacity; ++end) {
                if (!reach(end, routes, base + path[end] + toDepot[end])) return;
            }
            // Stop at the end of the tour, or when the full route ends exactly at a satellite end
            if (end > m || load[end - 1] == served + capacity) return;

            // Fill the route with part of the demand of satellite `end`; the next route serves the rest
            cost = base + path[end] + toDepot[end];
            served += capacity;
            first = end;
        }
    }

    /** @brief Append the routes of the chain between two satellite ends, last route first. */
    void addChain(int capacity, const std::vector<int>& tour, int start, int end, Plan& plan) const {
        const int nbRoutes = (load[end] - load[start] + capacity - 1) / capacity;
        for (int r = nbRoutes - 1; r >= 0; --r) {
            const int from = load[start] + r * capacity;
            const int to = std::min(from + capacity, load[end]);
            plan.emplace_back();
            for (int s = start + 1; s <= end; ++s) {
                const int quantity = std::min(load[s], to) - std::max(load[s - 1], from);
                if (quantity > 0) plan.back().push_back(FeVertex{tour[s - 1], quantity});
            }
        }
    }

    /** @brief Descent on the visiting order with relocate, swap and reversal moves. */
    double improve(const EchelonData& data, const std::vector<int>& demands, std::vector<int>& tour) {
        const int m = static_cast<int>(tour.size());
        double cost = split(data, demands, tour, nullptr);
        std::vector<int> candidate;
        bool improved = true;
        while (improved) {
            improved = false;
            for (int i = 0; i < m; ++i) {
                for (int j = 0; j < m; ++j) {
                    if (i == j) continue;
                    for (int move = 0; move < 3; ++move) {
                        if (move > 0 && j < i) continue;
                        candidate = tour;
                        if (move == 0) {
                            const int vertex = candidate[i];
                            candidate.erase(candidate.begin() + i);
                            candidate.insert(candidate.begin() + j, vertex);
                        } else if (move == 1) {
                            std::swap(candidate[i], candidate[j]);
                        } else {
                            std::reverse(candidate.begin() + i, candidate.begin() + j + 1);
                        }
                        const double value = split(data, demands, candidate, nullptr);
                        if (value < cost - 1e-6) {
                            cost = value;
                            tour.swap(candidate);
                            improved = true;
                        }
                    }
                }
            }
        }
        return cost;
    }
};
