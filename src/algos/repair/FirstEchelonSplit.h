#pragma once

#include <algorithm>
#include <bit>
#include <cstdlib>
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
 * layer per route when the fleet limit is binding.
 *
 * Cuts inside a satellite's demand need no state of their own. By the triangle inequality, such a
 * cut can move forward along the load axis, at no extra distance and with no extra route, until the
 * route before it is full or the cut reaches a satellite end (Lee et al. 2006). An optimal cutting
 * is therefore a sequence of chains: each chain starts at a satellite end, all its routes but the
 * last are full, and the last one stops at a satellite end.
 *
 * Up to MAX_SUBSET_DP active satellites, a dynamic program over satellite subsets (Held & Karp 1962
 * with the chain load-remainder rule) finds the optimal split giant tour under metric distances.
 * When the unconstrained chain partition exceeds the available fleet, a secondary cover pass layers
 * the partition by extra vehicles above the minimum fleet bound so the subset DP remains optimal
 * under binding fleet limits. Above MAX_SUBSET_DP active satellites, the solver uses a single-start
 * relocate/swap/reversal descent from the best of three deterministic starting orders, backed by an
 * incumbent-bounded split.
 *
 * The result depends strictly on the demand vector (no cross-call search state), so it is memoised.
 */
class FirstEchelonSplit {
   public:
    /** Routes from the depot, each stop carrying the quantity delivered to that satellite. */
    using Plan = std::vector<std::vector<FeVertex>>;

    static constexpr int MAX_SUBSET_DP = 11;
    static constexpr size_t MAX_CACHED_PLANS = 100000;

    /**
     * @brief Routes delivering `demands` (indexed by satellite id).
     *
     * The total demand must not exceed the capacity of the whole first-echelon fleet.
     * The returned reference is valid until the next call.
     *
     * @param data First-echelon problem data.
     * @param demands Satellite demand vector, indexed by vertex id.
     * @return Reference to the cached route plan for `demands`.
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
    static constexpr double UNBOUNDED = std::numeric_limits<double>::max();

    MemoStatistics cacheStatistics;
    std::map<std::vector<int>, Plan> cache;
    const EchelonData* cachedData = nullptr;

    // Scratch buffers of the split, indexed by the number s of tour satellites already served
    std::vector<int> load;            ///< demand of the first s satellites of the tour
    std::vector<double> path;         ///< tour length from the first to the s-th satellite
    std::vector<double> toDepot;      ///< distance between the s-th satellite and the depot
    std::vector<double> cheapestCut;  ///< least extra length of a route boundary at or after s

    // Active satellites of the current build; tours hold local indices 1..m, and the depot is 0
    std::vector<int> ids;           ///< satellite id of each local index
    std::vector<int> quantities;    ///< demand of each local index
    std::vector<double> distances;  ///< (m + 1) x (m + 1) compacted local distance matrix
    int stride = 0;                 ///< m + 1

    /** @brief Compacted distance between two local indices (0 = depot, 1..m = active satellites). */
    double distance(int from, int to) const { return distances[from * stride + to]; }

    // Scratch tables of the subset dynamic program, indexed by the bit mask of a satellite subset
    std::vector<int> subsetLoad;         ///< total demand of the subset
    std::vector<double> openChain;       ///< cheapest chain over the subset, per last satellite
    std::vector<double> closedChain;     ///< cheapest chain over the subset, back at the depot
    std::vector<double> partition;       ///< cheapest set of chains covering the subset (unconstrained)
    std::vector<unsigned> chosen;        ///< chain of that set holding the lowest-index satellite
    std::vector<double> fleetPartition;  ///< fleet-constrained cover table indexed by (extraRoutes, subset)
    std::vector<unsigned> fleetChosen;   ///< chosen chain for each (extraRoutes, subset) state

    /** @brief Ceiling division for non-negative demand and positive capacity. */
    static int ceilDiv(int value, int divisor) { return (value + divisor - 1) / divisor; }

    /** Cheapest way found to serve a tour prefix that ends at a satellite end. */
    struct Label {
        double cost;
        int routes;       ///< number of routes used
        int start;        ///< satellite end where the last chain starts
        int startRoutes;  ///< number of routes used before that chain
    };

    std::vector<Label> labels;   ///< one label per satellite end, fleet limit ignored
    std::vector<Label> layered;  ///< one label per route count and satellite end

    /**
     * @brief Build a first-echelon plan for a cache miss.
     *
     * Compacts active satellites into local indices 1..m, then dispatches to one of two regimes:
     * - `m <= MAX_SUBSET_DP`: optimal split giant tour via subset DP (including fleet-constrained
     *   chain cover whenever the unconstrained optimum exceeds `nbVehicles`).
     * - `m > MAX_SUBSET_DP`: single-start order descent from the best of three deterministic starts
     *   backed by incumbent-bounded splitting.
     *
     * @param data First-echelon problem data.
     * @param demands Satellite demand vector, indexed by vertex id.
     * @return Route plan delivering all positive satellite demands.
     */
    Plan build(const EchelonData& data, const std::vector<int>& demands) {
        ids.assign(1, 0);
        quantities.assign(1, 0);
        for (const int satellite : data.destinations) {
            if (demands[satellite] > 0) {
                ids.push_back(satellite);
                quantities.push_back(demands[satellite]);
            }
        }
        if (ids.size() == 1) return {};

        const int m = static_cast<int>(ids.size()) - 1;
        stride = m + 1;
        distances.resize(stride * stride);
        for (int i = 0; i <= m; ++i) {
            for (int j = 0; j <= m; ++j) distances[i * stride + j] = data.distance(ids[i], ids[j]);
        }

        Plan plan;
        const int capacity = data.vehicleCapacity;
        const int maxRoutes = data.nbVehicles;
        if (m <= MAX_SUBSET_DP && solveBySubsets(capacity, maxRoutes, plan)) return plan;

        std::vector<int> tour(m);
        for (int i = 0; i < m; ++i) tour[i] = i + 1;

        // Three deterministic starting orders: nearest neighbour, cheapest insertion, decreasing demand
        std::vector<int> nearest = tour;
        for (int i = 0, previous = 0; i < m; ++i) {
            auto next = std::min_element(nearest.begin() + i, nearest.end(), [&](int a, int b) {
                return distance(previous, a) < distance(previous, b);
            });
            std::iter_swap(nearest.begin() + i, next);
            previous = nearest[i];
        }

        std::vector<int> bySize = tour;
        std::stable_sort(bySize.begin(), bySize.end(),
                         [&](int a, int b) { return quantities[a] > quantities[b]; });

        std::vector<int> inserted = insertionOrder(tour);

        // Descend only from the cheapest starting order
        std::vector<int> bestTour = tour;
        double bestCost = UNBOUNDED;
        for (const auto* start : {&nearest, &inserted, &bySize}) {
            const double cost = split(capacity, maxRoutes, *start, nullptr, bestCost);
            if (cost < bestCost) {
                bestCost = cost;
                bestTour = *start;
            }
        }
        improve(capacity, maxRoutes, bestTour);

        split(capacity, maxRoutes, bestTour, &plan, UNBOUNDED);
        return plan;
    }

    /**
     * @brief Build a starting visiting order by farthest-first cheapest insertion.
     *
     * @param satellites Local satellite indices 1..m.
     * @return Visiting order obtained by inserting satellites farthest from the depot first.
     */
    std::vector<int> insertionOrder(std::vector<int> satellites) const {
        std::stable_sort(satellites.begin(), satellites.end(),
                         [&](int a, int b) { return distance(0, a) > distance(0, b); });
        std::vector<int> order;
        order.reserve(satellites.size());
        for (const int satellite : satellites) {
            size_t position = 0;
            double cheapest = UNBOUNDED;
            for (size_t p = 0; p <= order.size(); ++p) {
                const int before = p > 0 ? order[p - 1] : 0;
                const int after = p < order.size() ? order[p] : 0;
                const double extra =
                    distance(before, satellite) + distance(satellite, after) - distance(before, after);
                if (extra < cheapest) {
                    cheapest = extra;
                    position = p;
                }
            }
            order.insert(order.begin() + static_cast<std::ptrdiff_t>(position), satellite);
        }
        return order;
    }

    /**
     * @brief Optimal chains and visiting orders by dynamic programming over satellite subsets.
     *
     * Uses Held & Karp (1962) subset recursion with the load-remainder rule of Lee et al. (2006):
     * the spare capacity left in the last vehicle of a chain depends only on the total demand of
     * the subset it serves, so no load dimension is required. When the unconstrained chain partition
     * exceeds `maxRoutes`, runs a secondary cover pass layered by extra vehicles above
     * `ceil(totalDemand / capacity)` (at most `m - 2` layers) to find the optimal feasible partition.
     *
     * @param capacity First-echelon vehicle capacity.
     * @param maxRoutes Maximum number of first-echelon vehicles available.
     * @param plan Output plan filled with the optimal split giant tour respecting `maxRoutes`.
     * @return true if a feasible partition exists within `maxRoutes`, false otherwise.
     */
    bool solveBySubsets(int capacity, int maxRoutes, Plan& plan) {
        const int m = stride - 1;
        const unsigned full = (1u << m) - 1;
        subsetLoad.resize(full + 1);
        openChain.resize((full + 1) * m);
        closedChain.resize(full + 1);
        subsetLoad[0] = 0;

        for (unsigned set = 1; set <= full; ++set) {
            subsetLoad[set] = subsetLoad[set & (set - 1)] + quantities[std::countr_zero(set) + 1];
            double closed = UNBOUNDED;
            for (unsigned ends = set; ends != 0; ends &= ends - 1) {
                const int v = std::countr_zero(ends);
                const unsigned rest = set ^ (1u << v);
                const int demand = quantities[v + 1];
                const double home = distance(v + 1, 0);
                double value = UNBOUNDED;
                if (rest == 0) {
                    value = home + 2 * home * ((demand - 1) / capacity);
                } else {
                    for (unsigned lasts = rest; lasts != 0; lasts &= lasts - 1) {
                        const int l = std::countr_zero(lasts);
                        value = std::min(value, openChain[rest * m + l] + distance(l + 1, v + 1));
                    }
                    const int room = (capacity - subsetLoad[rest] % capacity) % capacity;
                    if (demand > room) value += 2 * home * ((demand - room + capacity - 1) / capacity);
                }
                openChain[set * m + v] = value;
                closed = std::min(closed, value + home);
            }
            closedChain[set] = closed;
        }

        // Cover the satellites with chains. Once the chain holding the first satellite is chosen
        // for `full`, the remaining subset never contains bit 0, so only even subsets and `full`
        // need to be solved.
        partition.resize(full + 1);
        chosen.resize(full + 1);
        partition[0] = 0.0;
        const auto cover = [&](unsigned set) {
            const unsigned lowest = set & (0u - set);
            const unsigned others = set ^ lowest;
            double best = UNBOUNDED;
            for (unsigned sub = others;; sub = (sub - 1) & others) {
                const double value = closedChain[sub | lowest] + partition[others ^ sub];
                if (value < best) {
                    best = value;
                    chosen[set] = sub | lowest;
                }
                if (sub == 0) break;
            }
            partition[set] = best;
        };
        for (unsigned set = 2; set < full; set += 2) cover(set);
        cover(full);

        int routes = 0;
        for (unsigned set = full; set != 0; set ^= chosen[set]) {
            routes += ceilDiv(subsetLoad[chosen[set]], capacity);
        }

        std::vector<unsigned> chains;
        if (routes <= maxRoutes) {
            for (unsigned set = full; set != 0; set ^= chosen[set]) chains.push_back(chosen[set]);
        } else {
            // Fleet limit is binding: layer the chain cover by extra routes above ceil(D(S) / Q).
            // Because ceil(a/Q) + ceil(b/Q) - ceil((a+b)/Q) is always 0 or 1, at most m - 2 extra
            // layers are ever needed regardless of how large demands or maxRoutes are.
            const int minTotalRoutes = ceilDiv(subsetLoad[full], capacity);
            const int maxExtra = maxRoutes - minTotalRoutes;
            if (maxExtra < 0) return false;

            const size_t width = static_cast<size_t>(full) + 1;
            const size_t layers = static_cast<size_t>(maxExtra) + 1;
            fleetPartition.assign(layers * width, UNBOUNDED);
            fleetChosen.assign(layers * width, 0u);
            for (size_t e = 0; e < layers; ++e) fleetPartition[e * width] = 0.0;

            const auto coverFleet = [&](unsigned set) {
                const unsigned lowest = set & (0u - set);
                const unsigned others = set ^ lowest;
                const int setMinRoutes = ceilDiv(subsetLoad[set], capacity);
                for (unsigned sub = others;; sub = (sub - 1) & others) {
                    const unsigned chain = sub | lowest;
                    const unsigned rest = others ^ sub;
                    const int delta =
                        ceilDiv(subsetLoad[chain], capacity) + ceilDiv(subsetLoad[rest], capacity) - setMinRoutes;
                    const double chainCost = closedChain[chain];
                    for (int e = delta; e <= maxExtra; ++e) {
                        const double prev = fleetPartition[static_cast<size_t>(e - delta) * width + rest];
                        if (prev >= UNBOUNDED) continue;
                        const double value = chainCost + prev;
                        double& best = fleetPartition[static_cast<size_t>(e) * width + set];
                        if (value < best) {
                            best = value;
                            fleetChosen[static_cast<size_t>(e) * width + set] = chain;
                        }
                    }
                    if (sub == 0) break;
                }
            };
            for (unsigned set = 2; set < full; set += 2) coverFleet(set);
            coverFleet(full);

            if (fleetPartition[static_cast<size_t>(maxExtra) * width + full] >= UNBOUNDED) return false;
            for (unsigned set = full, extra = static_cast<unsigned>(maxExtra); set != 0;) {
                const unsigned chain = fleetChosen[static_cast<size_t>(extra) * width + set];
                const unsigned rest = set ^ chain;
                const int delta = ceilDiv(subsetLoad[chain], capacity) + ceilDiv(subsetLoad[rest], capacity) -
                                  ceilDiv(subsetLoad[set], capacity);
                chains.push_back(chain);
                set = rest;
                extra -= static_cast<unsigned>(delta);
            }
        }

        // Recover the visiting order inside each chain, walking backwards from its last satellite
        std::vector<int> tour;
        std::vector<int> chainEnds;
        for (const unsigned chain : chains) {
            const auto begin = static_cast<std::ptrdiff_t>(tour.size());
            unsigned left = chain;
            int next = 0;  // local index visited after the one being chosen (depot at first)
            while (left != 0) {
                int last = -1;
                double best = UNBOUNDED;
                for (unsigned lasts = left; lasts != 0; lasts &= lasts - 1) {
                    const int l = std::countr_zero(lasts);
                    const double value = openChain[left * m + l] + distance(l + 1, next);
                    if (value < best) {
                        best = value;
                        last = l;
                    }
                }
                next = last + 1;
                tour.push_back(next);
                left ^= 1u << last;
            }
            std::reverse(tour.begin() + begin, tour.end());
            chainEnds.push_back(static_cast<int>(tour.size()));
        }

        layOut(tour);
        plan.clear();
        for (int start = 0; const int end : chainEnds) {
            addChain(capacity, tour, start, end, plan);
            start = end;
        }
        return true;
    }

    /**
     * @brief Fill prefix loads, prefix tour lengths, depot distances, and suffix cheapest cuts.
     *
     * @param tour Permutation of local satellite indices 1..m.
     */
    void layOut(const std::vector<int>& tour) {
        const int m = static_cast<int>(tour.size());
        load.resize(m + 1);
        path.resize(m + 1);
        toDepot.resize(m + 1);
        load[0] = 0;
        path[0] = 0.0;
        toDepot[0] = 0.0;
        for (int s = 1; s <= m; ++s) {
            load[s] = load[s - 1] + quantities[tour[s - 1]];
            path[s] = s > 1 ? path[s - 1] + distance(tour[s - 2], tour[s - 1]) : 0.0;
            toDepot[s] = distance(tour[s - 1], 0);
        }

        // A route boundary falls either inside satellite s (detour 2 * toDepot[s]) or between
        // satellites s and s + 1 (detour toDepot[s] + toDepot[s + 1] - edge(s, s + 1)).
        cheapestCut.resize(m + 1);
        cheapestCut[m] = 2 * toDepot[m];
        for (int s = m - 1; s >= 1; --s) {
            const double between = toDepot[s] + toDepot[s + 1] - (path[s + 1] - path[s]);
            cheapestCut[s] = std::min({cheapestCut[s + 1], 2 * toDepot[s], between});
        }
    }

    /**
     * @brief Cost of the cheapest split of `tour`; fills `plan` with its routes if given.
     *
     * Aborts early and returns UNBOUNDED as soon as `tour` is proved unable to beat `incumbent`.
     *
     * @param capacity Vehicle capacity.
     * @param maxRoutes Fleet size limit.
     * @param tour Visiting order in local satellite indices 1..m.
     * @param plan Optional output plan (pass `incumbent = UNBOUNDED` when non-null).
     * @param incumbent Upper bound on cost; candidates costing at least `incumbent` may be pruned.
     * @return Minimum split cost within `maxRoutes`, or UNBOUNDED if pruned.
     */
    double split(int capacity, int maxRoutes, const std::vector<int>& tour, Plan* plan, double incumbent) {
        const int m = static_cast<int>(tour.size());
        const Label unreached{UNBOUNDED, 0, -1, 0};

        layOut(tour);

        // Shortest path over the satellite ends, ignoring the fleet limit
        labels.assign(m + 1, unreached);
        labels[0].cost = 0.0;
        for (int s = 0; s < m; ++s) {
            if (labels[s].cost >= incumbent) continue;
            const int before = labels[s].routes;
            extendChain(capacity, s, labels[s].cost, incumbent, [&](int end, int chainRoutes, double cost) {
                if (cost < labels[end].cost - 1e-9) labels[end] = {cost, before + chainRoutes, s, before};
                return true;
            });
        }

        // The fleet limit can only raise the cost, and cut-off labels must never enter the layered pass
        if (labels[m].cost >= incumbent) return UNBOUNDED;
        if (labels[m].routes <= maxRoutes) {
            if (plan) {
                plan->clear();
                for (int end = m; end > 0; end = labels[end].start) {
                    addChain(capacity, tour, labels[end].start, end, *plan);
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
                if (startCost >= incumbent) continue;
                extendChain(capacity, s, startCost, incumbent, [&](int end, int chainRoutes, double cost) {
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
                addChain(capacity, tour, label.start, end, *plan);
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
     * Before each route of the chain, checks a valid lower bound on completing the remaining tour
     * and abandons the chain once it cannot beat `incumbent`.
     *
     * @param capacity Vehicle capacity.
     * @param start Number of tour satellites served before the chain.
     * @param cost Cost of serving them.
     * @param incumbent Chains whose lower bound reaches `incumbent` are abandoned.
     * @param reach Called as reach(end, routes, cost) for every satellite end that a chain of
     * `routes` routes can stop at; returns false to abandon longer chains.
     */
    template <typename Reach>
    void extendChain(int capacity, int start, double cost, double incumbent, Reach&& reach) const {
        const int m = static_cast<int>(load.size()) - 1;
        int served = load[start];  // load served before the current route
        int first = start + 1;     // first satellite of the current route
        for (int routes = 1;; ++routes) {
            const double base = cost + toDepot[first] - path[first];
            // Every completion drives the rest of the tour and pays for each remaining route boundary
            const int needed = (load[m] - served + capacity - 1) / capacity;
            if (base + path[m] + toDepot[m] + (needed - 1) * cheapestCut[first] >= incumbent) return;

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

    /**
     * @brief Append the routes of the chain between two satellite ends, last route first.
     *
     * @param capacity Vehicle capacity.
     * @param tour Visiting order in local satellite indices 1..m.
     * @param start Number of satellites served before the chain.
     * @param end Number of satellites served after the chain.
     * @param plan Plan to append the chain's routes to.
     */
    void addChain(int capacity, const std::vector<int>& tour, int start, int end, Plan& plan) const {
        const int nbRoutes = (load[end] - load[start] + capacity - 1) / capacity;
        for (int r = nbRoutes - 1; r >= 0; --r) {
            const int from = load[start] + r * capacity;
            const int to = std::min(from + capacity, load[end]);
            plan.emplace_back();
            for (int s = start + 1; s <= end; ++s) {
                const int quantity = std::min(load[s], to) - std::max(load[s - 1], from);
                if (quantity > 0) plan.back().push_back(FeVertex{ids[tour[s - 1]], quantity});
            }
        }
    }

    /**
     * @brief First-improvement in-place descent on the visiting order with relocate, swap and reversal moves.
     *
     * Skips duplicate moves (adjacent relocations, 2- and 3-element reversals, full-tour reversal),
     * evaluates each candidate with an incumbent-bounded split, and stops as soon as a full cycle
     * returns to the last improving move without improvement.
     *
     * @param capacity Vehicle capacity.
     * @param maxRoutes Fleet size limit.
     * @param tour Visiting order improved in place.
     * @return Split cost of the locally optimal tour.
     */
    double improve(int capacity, int maxRoutes, std::vector<int>& tour) {
        const int m = static_cast<int>(tour.size());
        double cost = split(capacity, maxRoutes, tour, nullptr, UNBOUNDED);

        // Relocate (0), swap (1) or reversal (2), applied in place
        const auto apply = [&tour](int move, int i, int j) {
            const auto begin = tour.begin();
            if (move == 1) {
                std::swap(tour[i], tour[j]);
            } else if (move == 2) {
                std::reverse(begin + i, begin + j + 1);
            } else if (i < j) {
                std::rotate(begin + i, begin + i + 1, begin + j + 1);
            } else {
                std::rotate(begin + j, begin + i, begin + i + 1);
            }
        };

        int lastImproving = -1;  // once this move fails again, the whole neighbourhood has failed
        bool improved = true;
        while (improved) {
            improved = false;
            for (int i = 0; i < m; ++i) {
                for (int j = 0; j < m; ++j) {
                    if (i == j) continue;
                    for (int move = 0; move < 3; ++move) {
                        if (move > 0 && j < i) continue;
                        // Skip repeats: moving a satellite by one place and reversing two or three
                        // are swaps, and reversing the whole tour only mirrors it
                        if (move == 0 && std::abs(i - j) == 1) continue;
                        if (move == 2 && (j - i < 3 || j - i == m - 1)) continue;

                        const int id = (i * m + j) * 3 + move;
                        apply(move, i, j);
                        const double value = split(capacity, maxRoutes, tour, nullptr, cost - 1e-6);
                        if (value < cost - 1e-6) {
                            cost = value;
                            lastImproving = id;
                            improved = true;
                            continue;
                        }

                        // Undo: a relocation is inverted by exchanging its positions
                        if (move == 0) {
                            apply(move, j, i);
                        } else {
                            apply(move, i, j);
                        }
                        if (id == lastImproving) return cost;
                    }
                }
            }
        }
        return cost;
    }
};
