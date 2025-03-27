#pragma once
#include <string>

/**
 * @file MoveTraits.h
 * @brief Compile-time traits for local search moves
 *
 * Provides metadata about move types including:
 * - Move type (Intra/Inter-route)
 * - Display name
 * - Apply type (RouteOnly/SolutionModifying)
 */

/// Move operation scope
enum class MoveType {
    Intra,  ///< Operates within a single route
    Inter   ///< Operates between multiple routes
};

/// Move apply type
enum class ApplyType {
    RouteOnly,         ///< Operates on existing routes only
    SolutionModifying  ///< May modify solution structure (add/remove routes)
};

/**
 * @brief Traits class providing compile-time move metadata
 * @tparam T The move type to describe
 *
 * Specializations must implement:
 * 1. type() - returns MoveType (Intra/Inter)
 * 2. name() - returns std::string move name
 * 3. applyType() - returns ApplyType (RouteOnly/SolutionModifying)
 *
 * Example:
 * @code
 * template<size_t B>
 * struct MoveTraits<MyMove<B>> {
 *     static constexpr MoveType type() { return MoveType::Intra; }
 *     static constexpr std::string name() { return "MyMove"; }
 *     static constexpr std::string applyType() { return ApplyType::RouteOnly; }
 * };
 * @endcode
 */
template <typename T>
struct MoveTraits {
    /// @brief Returns whether move is Intra or Inter-route
    static constexpr MoveType type() {
        static_assert(sizeof(T) == 0, "All moves must implement MoveTraits::type()");
        return {};  // Never reached
    }

    /// @brief Returns the move's display name
    static const std::string name() {
        static_assert(sizeof(T) == 0, "All moves must implement MoveTraits::name()");
        return {};  // Never reached
    }

    /// @brief Returns the move's apply type
    static constexpr ApplyType applyType() { return ApplyType::RouteOnly; }
};
