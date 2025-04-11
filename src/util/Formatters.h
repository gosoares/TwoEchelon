#pragma once

#include <fmt/ostream.h>

#include "data/CostViol.h"
#include "data/EchelonData.h"
#include "data/Route.h"
#include "data/Solution.h"
#include "data/SolutionHistory.h"
#include "data/Vertex.h"

// #### FeVertex
inline std::ostream& operator<<(std::ostream& os, const FeVertex& vertex) {
    return os << fmt::format("{}[{}]", vertex.id, vertex.demand);
}
template <>
struct fmt::formatter<FeVertex> : fmt::ostream_formatter {};

// #### CostViol
inline std::ostream& operator<<(std::ostream& os, const CostViol& costViol) {
    return os << fmt::format("{{{:9.4f}, {:d}}}", costViol.cost, costViol.violation);
}
template <>
struct fmt::formatter<CostViol> : fmt::ostream_formatter {};

// #### Route
template <typename V>
std::ostream& operator<<(std::ostream& os, const Route<V>& route) {
    std::string verticesStr;
    for (const V& v : route) {
        verticesStr += fmt::format(" {}", v);
    }

    return os << fmt::format(
               "Route(Source={}, Load={:4d}, CostViol={}): {}", route.source, route.load(), route.costViol, verticesStr
           );
}
template <typename V>
struct fmt::formatter<Route<V>> : fmt::ostream_formatter {};

// #### EchelonSolution
template <typename V>
std::ostream& operator<<(std::ostream& os, const EchelonSolution<V>& solution) {
    for (const Route<V>& route : solution) {
        os << route << "\n";
    }
    return os;
}
template <typename V>
struct fmt::formatter<EchelonSolution<V>> : fmt::ostream_formatter {};

// #### Solution
inline std::ostream& operator<<(std::ostream& os, const Solution& solution) {
    os << "Solution(CostViol=" << solution.costViol << "):\n\n";
    os << "First echelon routes:\n" << solution.fe;
    os << "\nSecond echelon routes:\n" << solution.se;
    return os;
}

template <>
struct fmt::formatter<Solution> : fmt::ostream_formatter {};

// #### SolutionHistoryItem
inline std::ostream& operator<<(std::ostream& os, const SolutionHistoryItem& s) {
    os << fmt::format(
        "IT: {:>3}  C: {:8.2f}{}  T: {:6} ms",
        s.iteration,
        s.solution.costViol.cost,
        s.solution.isFeasible() ? "" : fmt::format("({} viol)", s.solution.costViol.violation),
        s.time
    );
    return os;
}

template <>
struct fmt::formatter<SolutionHistoryItem> : fmt::ostream_formatter {};
