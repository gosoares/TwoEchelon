#pragma once

#include <fmt/format.h>

#include <type_traits>

#include "data/Route.h"
#include "data/Solution.h"
#include "util/Logger.h"

// Type trait to check if a type has a formatter
template <typename T, typename = void>
struct has_formatter : std::false_type {};
template <typename T>
struct has_formatter<T, std::void_t<decltype(fmt::formatter<T>())>> : std::true_type {};

/**
 * @brief Interface for local search moves using CRTP pattern
 *
 * This interface defines the contract for both intra-route and inter-route moves
 * using the Curiously Recurring Template Pattern (CRTP). It provides a unified
 * interface for move evaluation and application while allowing specific move
 * implementations to define their own logic.
 *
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
    static_assert(
        has_formatter<Derived>::value,
        "Move classes must declare a formatter for logging support.\n"
        "Use DECLARE_MOVE_FORMATTER(YourMoveClass) or manually declare:\n"
        "template <typename... Args>\n"
        "struct fmt::formatter<YourMoveClass<Args...>> : fmt::ostream_formatter {};"
    );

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
        return static_cast<const Derived*>(this)->template evaluateImpl<V>(data, route1, route2...);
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
        SPDLOG_LOGGER_DEBUG(Logger::algo(), "########################################");
        SPDLOG_LOGGER_DEBUG(Logger::algo(), "Applying: {}", *static_cast<Derived*>(this));
        SPDLOG_LOGGER_DEBUG(Logger::algo(), "Routes Before:");
        (..., SPDLOG_LOGGER_DEBUG(Logger::algo(), "{}", sol[indices]));

        static_cast<Derived*>(this)->template applyImpl<V>(sol[indices]...);
        (..., sol[indices].syncStats(data));

        SPDLOG_LOGGER_DEBUG(Logger::algo(), "Routes After:");
        (..., SPDLOG_LOGGER_DEBUG(Logger::algo(), "{}", sol[indices]));
        SPDLOG_LOGGER_DEBUG(Logger::algo(), "########################################");
    }
};
