#pragma once

#include <algorithm>
#include <array>
#include <type_traits>

#include "algos/repair/IRepairAlgo.h"
#include "data/SearchContext.h"
#include "data/Solution.h"
#include "data/Vertex.h"
#include "util/RNG.h"

/**
 * @brief Recreate operator of the SISR ruin and recreate scheme (Christiaens and Vanden Berghe, 2020):
 * greedy insertion with blinks.
 *
 * The removed vertices are reinserted one at a time in random order. Each vertex goes to its cheapest
 * position over all routes and over a new route from each available source (depot or satellite). While
 * scanning positions, each one is skipped ("blinked") with probability `blinkProb`, which diversifies the
 * result. Candidates are compared lexicographically through CostViol: a capacity violation is only
 * accepted when no feasible position is left, and the cost breaks ties.
 *
 * On top of the SISR cost, the insertion cost of existing routes is multiplied by a small bias that favours
 * routes with slack and below-average load; for second-echelon vertices, routes of lightly loaded satellites
 * are further discouraged and opening a new satellite is charged an estimated first-echelon detour.
 */
struct GreedyInsertionWithBlinks : public IRepairAlgo {
    RNG& rng;                ///< Random number generator
    const double blinkProb;  ///< Probability of skipping (blinking) an insertion position

    /**
     * @param rng Random number generator.
     * @param blinkProb Probability of skipping each candidate insertion position.
     */
    GreedyInsertionWithBlinks(RNG& rng, double blinkProb)
        : rng(rng)
        , blinkProb(blinkProb) {}

    /**
     * @brief Reinserts every vertex that is missing from the solution, in random order.
     * @param sol Echelon solution to complete (modified in place).
     * @param data Echelon data (distances, capacity, vehicle limits).
     * @param context Search context; only available sources may open new routes, and removed customers may be barred
     * from one satellite.
     * @param demands Demand each vertex must receive, used to find the missing (partially) served vertices.
     */
    template <typename V>
    void repair(
        EchelonSolution<V>& sol, const EchelonData& data, const SearchContext& context, const std::vector<int>& demands
    );

    /**
     * @brief Inserts one vertex at the cheapest (violation, cost) position, possibly in a new route.
     * @param sol Echelon solution (modified in place).
     * @param data Echelon data.
     * @param context Search context; restricts the sources that can start a new route.
     * @param vertex Vertex to insert.
     * @param barred Source that may not serve the vertex (-1: none), unless no other source has a feasible position.
     */
    template <typename V>
    void doInsertion(
        EchelonSolution<V>& sol, const EchelonData& data, const SearchContext& context, V vertex, int barred
    );

    // Override methods to match the new IRepairAlgo interface
    /// First-echelon overload of the IRepairAlgo interface; forwards to the template.
    void repair(
        EchelonSolution<FeVertex>& sol,
        const EchelonData& data,
        const SearchContext& context,
        const std::vector<int>& demands
    ) override {
        return repair<FeVertex>(sol, data, context, demands);
    }

    /// Second-echelon overload of the IRepairAlgo interface; forwards to the template.
    void repair(
        EchelonSolution<int>& sol,
        const EchelonData& data,
        const SearchContext& context,
        const std::vector<int>& demands
    ) override {
        return repair<int>(sol, data, context, demands);
    }
};

template <typename V>
void GreedyInsertionWithBlinks::repair(
    EchelonSolution<V>& sol, const EchelonData& data, const SearchContext& context, const std::vector<int>& demands
) {
    // SISR canonical repair: reinsert removed vertices in random order, each at
    // its cheapest feasible position (with position blinks). No deterministic
    // ordering — random reinsertion order is the diversity motor of the ILS.
    // (Historical note: sortVertices() strategies used to run before the
    // shuffle, making them dead code; removed 2026-12-02 after A/B evidence.)
    std::vector<V> unvisited = getMissingVertices(sol, data, demands);
    rng.shuffle(unvisited.begin(), unvisited.end());

    const int barred = std::is_same_v<V, int> ? context.barredSatellite : -1;
    for (const auto vertex : unvisited) {
        doInsertion(sol, data, context, vertex, barred);
    }
}

template <typename V>
void GreedyInsertionWithBlinks::doInsertion(
    EchelonSolution<V>& sol, const EchelonData& data, const SearchContext& context, V vertex, int barred
) {
    // Best candidate so far: (violation, cost) compared lexicographically, violation first
    auto cheapestInsertionCost = CostViol::infinite();
    Route<V>* insertionRoute = nullptr;  // route to insert the vertex, if nullptr, new route
    int insertionPos = -1;
    int insertionSource = -1;  // if new route, source to use
    const int delivered = data.getDeliveredDemand(vertex);
    const double capD = static_cast<double>(data.vehicleCapacity);

    // Bias parameters (all small, so the bias only reorders near-ties between candidate positions)
    constexpr int kMaxSources = 64;          // size of the per-source load table (sources beyond it are ignored)
    constexpr double kFillWeight = 0.004;    // slack bias: surcharge for routes that would end up nearly full
    constexpr double kBalanceWeight = 0.002;  // balance bias: surcharge for routes loaded above the mean
    constexpr double kSatelliteWeight = 0.01;  // satellite consolidation: surcharge for lightly loaded satellites

    // Route-load and satellite-load statistics in one pass over the routes.
    std::array<double, kMaxSources> sourceLoad{};  // total load of the routes leaving each source
    double maxSourceLoad = 0.0;
    double sumLoad = 0.0;
    int nbRoutes = 0;
    for (auto& route : sol) {
        sumLoad += route.load();
        ++nbRoutes;
        if constexpr (std::is_same_v<V, int>) {
            const int s = route.source;
            if (s >= 0 && s < kMaxSources) {
                sourceLoad[s] += route.load();
                maxSourceLoad = std::max(maxSourceLoad, sourceLoad[s]);
            }
        }
    }
    const double meanLoad = nbRoutes > 0 ? sumLoad / nbRoutes : 0.0;

    // Existing routes: evaluate every insertion position (except the blinked ones)
    for (auto& route : sol) {
        if (route.source == barred) continue;
        const int load = route.load();
        // compute the violation added to the route if the vertex is inserted
        int addedViol = std::max<int>(0, std::min<int>(load, data.vehicleCapacity) + delivered - data.vehicleCapacity);
        // Slack bias: small surcharge on routes that would end up nearly full.
        double fill = capD > 0.0 ? std::min(1.0, (static_cast<double>(load) + delivered) / capD) : 0.0;
        // Balance bias: routes more loaded than the mean route are discouraged.
        double over = meanLoad > 0.0 ? std::max(0.0, (load - meanLoad) / meanLoad) : 0.0;
        double bias = 1.0 + kFillWeight * fill * fill + kBalanceWeight * std::min(over, 2.0);
        // Satellite consolidation bias (second echelon): routes of lightly loaded
        // satellites are discouraged, so that weak satellites tend to empty out.
        if constexpr (std::is_same_v<V, int>) {
            const int s = route.source;
            if (maxSourceLoad > 0.0 && s >= 0 && s < kMaxSources) {
                bias += kSatelliteWeight * (1.0 - sourceLoad[s] / maxSourceLoad);
            }
        }
        for (size_t pos = 0; pos <= route.size(); ++pos) {
            // Blink: skip this position with probability blinkProb
            if (rng.draw(this->blinkProb)) continue;
            double c = getInsertionCost(route, data, vertex, pos);
            // multiplicative bias only on positive distance increase
            double biased = c > 0.0 ? c * bias : c;
            auto insertionCostViol = CostViol(biased, addedViol);
            if (insertionCostViol < cheapestInsertionCost) {
                cheapestInsertionCost = insertionCostViol;
                insertionRoute = &route;
                insertionPos = pos;
            }
        }
    }

    // if theres available vehicles, check the cost of inserting the vertex in a new route
    if (sol.size() < data.nbVehicles) {
        // Iterate over sources available in the current context for this echelon
        for (int source : context.getAvailableSources<V>()) {
            if (source == barred) continue;
            // check if the source has available vehicles
            if (sol.nbFromSource(source) >= data.maxVehiclesPerSource) continue;
            // Cost of a dedicated round trip source -> vertex -> source
            double cost = data.distance(source, vertex) + data.distance(vertex, source);
            // Satellite activation surcharge (second echelon): serving from an unused
            // satellite adds a first-echelon stop, estimated from the detour to the
            // nearest satellite already in use.
            if constexpr (std::is_same_v<V, int>) {
                if (sol.nbFromSource(source) == 0) {
                    double nearestUsed = -1.0;
                    for (auto& route : sol) {
                        if (route.size() == 0) continue;
                        const double d = data.distance(source, route.source);
                        if (nearestUsed < 0.0 || d < nearestUsed) nearestUsed = d;
                    }
                    if (nearestUsed > 0.0) cost += nearestUsed;
                }
            }
            // A vertex that alone exceeds the vehicle capacity still creates a (violating) route
            int viol = std::max<int>(0, delivered - data.vehicleCapacity);
            CostViol newRouteCostViol(cost, viol);
            if (newRouteCostViol < cheapestInsertionCost) {
                cheapestInsertionCost = newRouteCostViol;
                insertionRoute = nullptr;
                insertionPos = 0;
                insertionSource = source;
            }
        }
    }

    // No feasible position at another source: lift the restriction for this vertex
    if (barred >= 0 && cheapestInsertionCost.violation > 0) return doInsertion(sol, data, context, vertex, -1);

    // insert the vertex in the best position
    if (insertionRoute) {
        insertionRoute->insert(insertionRoute->begin() + insertionPos, vertex);
        insertionRoute->syncStats(data);
    } else {
        sol.newRoute(insertionSource, std::vector<V>{vertex});
        sol.back().syncStats(data);
    }
}
