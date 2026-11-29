#pragma once

#include <fmt/format.h>

#include <numeric>
#include <string>

#include "data/Route.h"
#include "data/Solution.h"
#include "local_search/MoveStatistics.h"
#include "local_search/MoveTraits.h"
#include "util/Logger.h"

/**
 * @brief Interface for local search moves using CRTP pattern
 *
 * This interface defines the contract for both intra-route and inter-route moves
 * using the Curiously Recurring Template Pattern (CRTP). It provides a unified
 * interface for move evaluation and application while allowing specific move
 * implementations to define their own logic.
 * Requirements:
 * 1. Formatter Declaration:
 *    All move classes MUST declare a formatter for logging support:
 *    ```cpp
 *    template <typename... Args>
 *    struct fmt::formatter<MyMove<Args...>> : fmt::ostream_formatter {};
 *    ```
 *
 * 2. Derive your move class from IMove using CRTP:
 *    struct MyMove : public IMove<MyMove> { ... }
 *
 * 3. Implement evaluateImpl with one of these signatures:
 *    - For intra-route moves:
 *      template <typename V>
 *      CostViol evaluateImpl(const EchelonData& data, const Route<V>& route) const;
 *
 *    - For inter-route moves:
 *      template <typename V>
 *      CostViol evaluateImpl(const EchelonData& data, const Route<V>& route1, const Route<V>& route2) const;
 *
 * 4. Implement applyImpl to perform the move:
 *    - For intra-route moves:
 *      template <typename V>
 *      void applyImpl(Route<V>& route);
 *
 *    - For inter-route moves:
 *      template <typename V>
 *      void applyImpl(Route<V>& route1, Route<V>& route2);
 *
 * 5. Call evaluate/apply from client code:
 *    - Single route: move.evaluate(data, route);
 *    - Two routes: move.evaluate(data, route1, route2);
 *
 * @tparam Derived The concrete move class implementing this interface
 */
template <typename Derived>
struct IMove {
    IMove() { (void)registered; }

    /**
     * @brief Evaluates a potential move
     *
     * Supports both intra-route (single route) and inter-route (two routes) moves.
     * Routes after the first one are optional, allowing up to 2 routes total.
     *
     * @tparam V The vertex type used in the routes
     * @tparam Routes Variadic template for optional second route
     * @param data Problem data containing distances and constraints
     * @param route1 First route to evaluate
     * @param route2 Optional second route for inter-route moves
     * @return CostViol The cost and violation changes if move is applied
     */
    template <typename V, typename... Routes>
    CostViol evaluate(const EchelonData& data, const Route<V>& route1, const Routes&... route2) {
        static_assert(sizeof...(route2) <= 1, "Maximum 2 routes supported");
        return static_cast<Derived*>(this)->template evaluateImpl<V>(data, route1, route2...);
    }

    /**
     * @brief Applies the move to the solution
     *
     * @tparam V The vertex type used in the routes
     * @tparam Indices Variadic template for route indices
     * @param data Problem data
     * @param sol Solution to modify
     * @param indices Route indices in the solution to modify
     */
    template <typename V, typename... Indices>
    void apply(const EchelonData& data, EchelonSolution<V>& sol, Indices... indices) {
#ifdef MOVES_CHECKS
        const auto expectedEval = evaluate(data, sol[indices]...);
        SPDLOG_LOGGER_DEBUG(Logger::algo(), "########################################");
        SPDLOG_LOGGER_DEBUG(Logger::algo(), "Applying: {} Evaluated at {}", *static_cast<Derived*>(this), expectedEval);
        auto SPDLOG_LOGGER_DEBUG(Logger::algo(), "Routes Before:");
        (..., (void(sol[indices]), SPDLOG_LOGGER_DEBUG(Logger::algo(), "{}", sol[indices])));

        const auto currentRoutesEval = (... + sol[indices].costViol);
        const auto expectedTotalEval =
            expectedEval - currentRoutesEval +
            std::accumulate(sol.begin(), sol.end(), CostViol::zero(), [](const CostViol& acc, const auto& route) {
                return acc + route.costViol;
            });

        if (currentRoutesEval < expectedEval) {
            const auto msg =
                fmt::format("Current routes evaluation {} is less than expected {}", currentRoutesEval, expectedEval);
            SPDLOG_LOGGER_ERROR(Logger::algo(), msg);
            throw std::runtime_error(msg);
        }
#endif
        // Record move application
        MoveStatistics::record<Derived, V>();

        if constexpr (MoveTraits<Derived>::applyType() == ApplyType::RouteOnly) {
            static_cast<Derived*>(this)->template applyImpl<V>(sol[indices]...);
            (..., sol[indices].syncStats(data));
        } else {
            static_cast<Derived*>(this)->template applyImpl<V>(data, sol, indices...);

            // Clean up empty routes after modification
            std::array<size_t, sizeof...(Indices)> empty_indices;
            size_t count = 0;
            (..., (sol[indices].empty() && (empty_indices[count++] = indices)));

            // Delete from highest to lowest index to prevent invalidation
            std::sort(empty_indices.begin(), empty_indices.begin() + count, std::greater<>());
            for (size_t i = 0; i < count; ++i) {
                sol.removeRoute(empty_indices[i]);
            }

            // Update statistics for remaining routes
            for (auto& route : sol) {
                route.syncStats(data);
            }
        }

#ifdef MOVES_CHECKS
        SPDLOG_LOGGER_DEBUG(Logger::algo(), "Routes After:");
        (..., (void(sol[indices]), SPDLOG_LOGGER_DEBUG(Logger::algo(), "{}", sol[indices])));
        SPDLOG_LOGGER_DEBUG(Logger::algo(), "########################################");

        auto totalEval =
            std::accumulate(sol.begin(), sol.end(), CostViol::zero(), [](const CostViol& acc, const auto& route) {
                return acc + route.costViol;
            });

        if (totalEval != expectedTotalEval) {
            const auto msg = fmt::format("Total evaluation mismatch: {} vs {}", totalEval, expectedTotalEval);
            SPDLOG_LOGGER_ERROR(Logger::algo(), msg);
            throw std::runtime_error(msg);
        }
#endif
    }

   private:
    // Register the move type with MoveStatistics
    static inline bool registered = []() {
        MoveStatistics::meet<Derived>();
        return true;
    }();
};
