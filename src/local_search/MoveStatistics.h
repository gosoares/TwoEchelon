#pragma once

#include <fmt/format.h>

#include <string>
#include <unordered_map>
#include <vector>

#include "data/EchelonData.h"
#include "data/Route.h"
#include "local_search/MoveTraits.h"

/**
 * @brief Tracks statistics about move applications
 */
class MoveStatistics {
    std::unordered_map<MoveType, std::unordered_map<std::string, size_t> > applyCount;

   public:
    static MoveStatistics& instance() {
        static MoveStatistics stats;
        return stats;
    }

    /**
     * @brief Records a move application
     * @tparam Move The move type
     */
    template <typename Move>
    static void record() {
        instance().applyCount[MoveTraits<Move>::type()][MoveTraits<Move>::name()]++;
    }

    /**
     * @brief Prints statistics report
     */
    static void printReport() {
        auto& applyCount = instance().applyCount;

        fmt::print("=== Move Application Statistics ===\n");
        fmt::print("== Intra Moves ==\n");
        for (const auto& it : applyCount[MoveType::Intra]) {
            fmt::print("{}: {}\n", it.first, it.second);
        }
        fmt::print("== Inter Moves ==\n");
        for (const auto& it : applyCount[MoveType::Inter]) {
            fmt::print("{}: {}\n", it.first, it.second);
        }
    }

    /**
     * @brief Resets all statistics
     */
    static void reset() { instance().applyCount.clear(); }

   private:
    // Move type detection now handled by MoveTraits
};
