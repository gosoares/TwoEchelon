#pragma once

#include <algorithm>
#include <cstddef>
#include <functional>
#include <iterator>
#include <vector>

#include "algos/destroy/DestroyAlgo.h"
#include "data/EchelonData.h"
#include "data/SearchContext.h"
#include "data/Solution.h"
#include "data/Vertex.h"

/**
 * @brief Coordinates multiple destroy operators in a hierarchical, adaptive schedule.
 *
 * When fewer than five operators are supplied, each operator is applied sequentially in
 * registration order.
 *
 * When five or more operators are supplied (following the solver's standard registration order:
 * `[0]` random route removal, `[1]` close satellite, `[2]` open/reconfigure satellites,
 * `[3]` adjacent string removal, `[4]` route redistribution, `[5..]` optional extra operators),
 * destruction is split into two levels:
 * 1. Satellite-level operators (`[1]`, `[2]`) execute first. If they remove vertices, customer-level
 *    ruin is skipped unless the search is in high stagnation (`iterationsWithoutImprovement >= 150`),
 *    in which case adjacent string removal (`[3]`) is also applied.
 * 2. Otherwise, route redistribution (`[4]`) is tried. When it removes vertices, it replaces the
 *    customer-level ruin: other removed customers would be barred from the satellite as well.
 * 3. Otherwise, one customer-level mode in `{string, route, both}` is selected by roulette wheel
 *    using prior-anchored adaptive weights rewarded whenever the previous iteration improved the
 *    incumbent (with larger rewards for breaking deeper stagnation). During a satellite grace
 *    period only string removal is allowed; under high stagnation the combined mode weight is
 *    tripled.
 * 4. If no vertices were removed by the selected mode, string removal and then route removal act
 *    as non-empty fallbacks, followed by any extra operators `[5..]`.
 */
struct MultiDestroyAlgo : public DestroyAlgo {
    std::vector<std::reference_wrapper<DestroyAlgo>> algorithms;

    /**
     * @brief Construct a new MultiDestroyAlgo coordinator.
     *
     * @param algorithms Vector of references to destroy algorithms to coordinate.
     */
    explicit MultiDestroyAlgo(std::vector<std::reference_wrapper<DestroyAlgo>> algorithms)
        : algorithms(std::move(algorithms)) {}

   private:
    /// Number of customer-level ruin modes: 0 = string, 1 = route, 2 = both.
    static constexpr int kModes = 3;

    /// Per-iteration decay factor pulling adaptive weights back toward the prior.
    static constexpr double kDecay = 0.995;

    /// Minimum and maximum bounds on each customer-mode roulette weight.
    static constexpr double kFloor = 0.3;
    static constexpr double kCap = 12.0;

    /// Non-improving iteration threshold defining high stagnation.
    static constexpr int kStagnation = 150;

    /// Stagnation depth at which the improvement reward reaches its maximum bonus.
    static constexpr double kDepthSaturation = 150.0;

    /// Internal SplitMix64 state for deterministic roulette draws.
    unsigned long long rngState = 0x9E3779B97F4A7C15ULL;

    /// Adaptive roulette weights for `{string, route, both}` initialized to the prior.
    double weights[kModes] = {3.0, 1.0, 0.6};

    /// Customer mode chosen on the previous iteration (`-1` if a satellite move or a redistribution fired).
    int lastMode = -1;

    /// `iterationsWithoutImprovement` observed on the previous iteration.
    int lastIwi = 0;

    /** @brief Advance the internal SplitMix64 generator and return the next 64-bit word. */
    unsigned long long nextRandom() {
        unsigned long long z = (rngState += 0x9E3779B97F4A7C15ULL);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31);
    }

    /** @brief Draw a uniform double in `[0, 1)` from the internal SplitMix64 state. */
    double uniform() { return static_cast<double>(nextRandom() >> 11) * (1.0 / 9007199254740992.0); }

    /** @brief Move-append vertices from `src` to the end of `dst`. */
    template <typename V>
    static void append(std::vector<V>& dst, std::vector<V>&& src) {
        dst.insert(dst.end(), std::make_move_iterator(src.begin()), std::make_move_iterator(src.end()));
    }

    /**
     * @brief Decay customer-mode weights toward the prior and reward incumbent improvements.
     *
     * @param iwi Current `context.iterationsWithoutImprovement`.
     */
    void updateWeights(int iwi) {
        static constexpr double prior[kModes] = {3.0, 1.0, 0.6};
        for (int m = 0; m < kModes; ++m) {
            weights[m] = std::max(kFloor, prior[m] + (weights[m] - prior[m]) * kDecay);
        }

        // An unchanged or decreased stagnation counter indicates the previous iteration improved the incumbent.
        if (lastMode >= 0 && iwi <= lastIwi) {
            const double depth = std::min(1.0, static_cast<double>(lastIwi) / kDepthSaturation);
            weights[lastMode] = std::min(kCap, weights[lastMode] + 1.0 + 1.5 * depth);
        }
    }

    /**
     * @brief Runs one operator and marks it in `context.ruinOperators` if it removed vertices.
     *
     * @param index Position of the operator in `algorithms`.
     * @return Vertices removed by the operator.
     */
    template <typename V>
    std::vector<V> apply(
        std::size_t index, const EchelonData& data, SearchContext& context, EchelonSolution<V>& solution
    ) {
        auto removed = algorithms[index].get().destroy(data, context, solution);
        if (!removed.empty()) context.ruinOperators |= 1u << index;
        return removed;
    }

    /**
     * @brief Template implementation for both echelon types.
     */
    template <typename V>
    std::vector<V> destroy(const EchelonData& data, SearchContext& context, EchelonSolution<V>& solution) {
        std::vector<V> removedVertices;
        removedVertices.reserve(data.nbDestinations * 0.7);
        context.ruinOperators = 0;

        if (algorithms.size() >= 5) {
            const int iwi = context.iterationsWithoutImprovement;
            const bool highStagnation = iwi >= kStagnation;

            updateWeights(iwi);
            lastIwi = iwi;
            lastMode = -1;

            // 1. Satellite-level (DL) operators run first: CloseSatellite [1], OpenSatellites [2].
            append(removedVertices, apply(1, data, context, solution));
            append(removedVertices, apply(2, data, context, solution));

            if (!removedVertices.empty()) {
                // Skip customer-level ruin when a satellite change fired, except under high stagnation.
                if (highStagnation) {
                    append(removedVertices, apply(3, data, context, solution));
                }
            } else {
                // 2. Route redistribution [4] replaces the customer-level ruin when it acts.
                append(removedVertices, apply(4, data, context, solution));
            }

            if (removedVertices.empty()) {
                // 3. Customer-level (DS) adaptive roulette over {0: string, 1: route, 2: both}.
                const bool grace = context.inGracePeriod();
                double w[kModes] = {weights[0], weights[1], weights[2]};
                if (grace) {
                    w[1] = 0.0;
                    w[2] = 0.0;
                } else if (highStagnation) {
                    w[2] *= 3.0;
                }

                const double total = w[0] + w[1] + w[2];
                double r = uniform() * total;
                int mode = 0;
                for (int m = 0; m < kModes; ++m) {
                    if (r < w[m]) {
                        mode = m;
                        break;
                    }
                    r -= w[m];
                }

                lastMode = mode;
                if (mode == 0 || mode == 2) {
                    append(removedVertices, apply(3, data, context, solution));
                }
                if (mode == 1 || mode == 2) {
                    append(removedVertices, apply(0, data, context, solution));
                }
            }

            // 4. Guarantee non-empty removal when possible via string -> route fallback.
            if (removedVertices.empty()) {
                append(removedVertices, apply(3, data, context, solution));
                if (removedVertices.empty()) {
                    append(removedVertices, apply(0, data, context, solution));
                }
            }

            // 5. Append any extra operators registered beyond the core five.
            for (std::size_t i = 5; i < algorithms.size(); ++i) {
                append(removedVertices, apply(i, data, context, solution));
            }

            return removedVertices;
        }

        // Sequential fallback for small (< 5) operator lists.
        for (std::size_t i = 0; i < algorithms.size(); ++i) {
            auto newlyRemoved = apply(i, data, context, solution);
            removedVertices.insert(
                removedVertices.end(),
                std::make_move_iterator(newlyRemoved.begin()),
                std::make_move_iterator(newlyRemoved.end())
            );
        }

        return removedVertices;
    }

   public:
    /**
     * @brief Applies coordinated destroy algorithms to a first echelon solution.
     *
     * @param data The echelon data.
     * @param context Current search context.
     * @param solution The first echelon solution to be destroyed.
     * @return std::vector<FeVertex> All vertices removed from the solution.
     */
    std::vector<FeVertex> destroy(
        const EchelonData& data, SearchContext& context, EchelonSolution<FeVertex>& solution
    ) override {
        return destroy<FeVertex>(data, context, solution);
    }

    /**
     * @brief Applies coordinated destroy algorithms to a second echelon solution.
     *
     * @param data The echelon data.
     * @param context Current search context.
     * @param solution The second echelon solution to be destroyed.
     * @return std::vector<int> All vertices removed from the solution.
     */
    std::vector<int> destroy(const EchelonData& data, SearchContext& context, EchelonSolution<int>& solution) override {
        return destroy<int>(data, context, solution);
    }
};
