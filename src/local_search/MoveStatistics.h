#pragma once

#include <fmt/format.h>

#include <string>
#include <type_traits>
#include <unordered_map>
#include <vector>

#include "data/EchelonData.h"
#include "data/Route.h"
#include "local_search/MoveTraits.h"

/**
 * @brief Tracks statistics about move applications
 */
struct MoveStatistics {
    std::unordered_map<MoveType, std::unordered_map<std::string, size_t> > feApplyCount;
    std::unordered_map<MoveType, std::unordered_map<std::string, size_t> > seApplyCount;

    static MoveStatistics& instance() {
        static MoveStatistics stats;
        return stats;
    }

    /**
     * @brief Records a move application
     * @tparam Move The move type
     */
    template <typename Move, typename V>
    static void record() {
        if constexpr (std::is_same_v<V, FeVertex>) {
            instance().feApplyCount[MoveTraits<Move>::type()][MoveTraits<Move>::name()]++;
        } else {
            instance().seApplyCount[MoveTraits<Move>::type()][MoveTraits<Move>::name()]++;
        }
    }

    void clear() {
        feApplyCount[MoveType::Intra].clear();
        feApplyCount[MoveType::Inter].clear();
        seApplyCount[MoveType::Intra].clear();
        seApplyCount[MoveType::Inter].clear();
    }

    /**
     * @brief Resets all statistics
     */
    static void reset() { instance().clear(); }

   private:
    MoveStatistics() { clear(); }
};
