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
 * (split deliveries). The cheapest cutting is a shortest path over the candidate boundaries, with
 * one layer per route when the fleet limit is binding. Orders are enumerated for up to
 * MAX_ENUMERATED satellites and improved by relocate, swap and reversal moves otherwise.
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

    // Scratch buffers of the split
    std::vector<int> load, cuts, firstPos, lastPos, pred, used;
    std::vector<double> path, best;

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
        const int capacity = data.vehicleCapacity;
        const int maxRoutes = data.nbVehicles;
        const double inf = std::numeric_limits<double>::max();

        load.assign(m + 1, 0);    // load[s]: demand of the first s satellites of the tour
        path.assign(m + 1, 0.0);  // path[s]: tour length from the first to the s-th satellite
        for (int s = 1; s <= m; ++s) {
            load[s] = load[s - 1] + demands[tour[s - 1]];
            if (s > 1) path[s] = path[s - 1] + data.distance(tour[s - 2], tour[s - 1]);
        }
        const int total = load[m];

        // Candidate route boundaries on the load axis: satellite ends shifted by whole truckloads
        cuts.clear();
        for (int s = 0; s <= m; ++s) {
            for (int x = load[s]; x <= total; x += capacity) cuts.push_back(x);
            for (int x = load[s] - capacity; x >= 0; x -= capacity) cuts.push_back(x);
        }
        std::sort(cuts.begin(), cuts.end());
        cuts.erase(std::unique(cuts.begin(), cuts.end()), cuts.end());
        const int n = static_cast<int>(cuts.size());

        // First and last tour positions served by a route starting / ending at each boundary
        firstPos.assign(n, m);
        lastPos.assign(n, 1);
        for (int i = 0, a = 1, b = 1; i < n; ++i) {
            while (a < m && load[a] <= cuts[i]) ++a;
            while (b < m && load[b] < cuts[i]) ++b;
            firstPos[i] = a;
            lastPos[i] = b;
        }

        auto routeCost = [&](int i, int j) {
            const int a = firstPos[i];
            const int b = lastPos[j];
            return data.distance(0, tour[a - 1]) + path[b] - path[a] + data.distance(tour[b - 1], 0);
        };

        // Shortest path over the boundaries, ignoring the fleet limit
        best.assign(n, inf);
        pred.assign(n, -1);
        used.assign(n, 0);
        best[0] = 0.0;
        for (int j = 1; j < n; ++j) {
            for (int i = j - 1; i >= 0 && cuts[j] - cuts[i] <= capacity; --i) {
                if (best[i] == inf) continue;
                const double cost = best[i] + routeCost(i, j);
                if (cost < best[j] - 1e-9) {
                    best[j] = cost;
                    pred[j] = i;
                    used[j] = used[i] + 1;
                }
            }
        }
        if (used[n - 1] <= maxRoutes) {
            if (plan) {
                plan->clear();
                for (int j = n - 1; j > 0; j = pred[j]) addRoute(tour, pred[j], j, *plan);
            }
            return best[n - 1];
        }

        // The fleet limit is binding: one layer per route
        std::vector<double> layer((maxRoutes + 1) * n, inf);
        std::vector<int> from((maxRoutes + 1) * n, -1);
        layer[0] = 0.0;
        double bestTotal = inf;
        int bestRoutes = 0;
        for (int r = 1; r <= maxRoutes; ++r) {
            for (int j = 1; j < n; ++j) {
                for (int i = j - 1; i >= 0 && cuts[j] - cuts[i] <= capacity; --i) {
                    const double previous = layer[(r - 1) * n + i];
                    if (previous == inf) continue;
                    const double cost = previous + routeCost(i, j);
                    if (cost < layer[r * n + j] - 1e-9) {
                        layer[r * n + j] = cost;
                        from[r * n + j] = i;
                    }
                }
            }
            if (layer[r * n + n - 1] < bestTotal) {
                bestTotal = layer[r * n + n - 1];
                bestRoutes = r;
            }
        }
        if (plan) {
            plan->clear();
            for (int j = n - 1, r = bestRoutes; r > 0; --r) {
                const int i = from[r * n + j];
                addRoute(tour, i, j, *plan);
                j = i;
            }
        }
        return bestTotal;
    }

    /** @brief Append the route covering the load interval between boundaries i and j. */
    void addRoute(const std::vector<int>& tour, int i, int j, Plan& plan) const {
        plan.emplace_back();
        for (int s = firstPos[i]; s <= lastPos[j]; ++s) {
            const int quantity = std::min(load[s], cuts[j]) - std::max(load[s - 1], cuts[i]);
            if (quantity > 0) plan.back().push_back(FeVertex{tour[s - 1], quantity});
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
