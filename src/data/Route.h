#pragma once

#include <algorithm>
#include <concepts>
#include <format>
#include <print>
#include <ranges>
#include <type_traits>
#include <vector>

#include "data/CostViol.h"
#include "data/EchelonData.h"
#include "data/FeVertex.h"

/**
 * @brief Concept that defines valid vertex types for routes
 * Valid types are: int (for second echelon) and FeVertex (for first echelon)
 */
template <typename T>
concept IsVertex = std::is_same_v<T, int> || std::is_same_v<T, FeVertex>;

/**
 * @brief Traits for accessing vertex properties in a uniform way
 * Specializations provide id and demand access for each vertex type
 */
template <typename T>
    requires IsVertex<T>
struct VertexTraits;

/**
 * @brief The int vertex type represents the vertex id directly
 * It is used for second echelon routes
 * The demand is obtained from the EchelonData object
 */
template <>
struct VertexTraits<int> {
    static int id(int v) { return v; }
    static int demand(int v, const EchelonData& data) { return data.demands[v]; }
};

/**
 * @brief The FeVertex type has its own id and demand properties
 * It is used for first echelon routes with split delivery
 */
template <>
struct VertexTraits<FeVertex> {
    static int id(const FeVertex& v) { return v.id; }
    static int demand(const FeVertex& v, const EchelonData&) { return v.demand; }
};

/**
 * @brief Generic route representation that works with both echelons
 * @tparam V Vertex type, must satisfy IsVertex concept (int or FeVertex)
 *
 * Provides uniform access to vertex properties through VertexTraits and
 * implements a vector-like interface for route manipulation
 */
template <typename V>
    requires IsVertex<V>
struct Route : private std::vector<V> {
    using Base = std::vector<V>;
    int source;  ///< Starting vertex of the route (depot or satellite)

    // Computed values
    int load = 0;
    CostViol costViol = CostViol::zero();

    Route(int source, std::vector<V> vertices = {})
        : Base(std::move(vertices))
        , source(source) {}

    /** @brief Get vertex id at given position */
    int id(size_t index) const { return VertexTraits<V>::id((*this)[index]); }

    /** @brief Get delivered demand at given position */
    int demand(size_t index, const EchelonData& data) const { return VertexTraits<V>::demand((*this)[index], data); }

    /** @brief Get the id of the vertex after `index` */
    int getPrevId(size_t index) const { return index == 0 ? source : id(index - 1); }

    /** @brief Get the id of the vertex before `index` */
    int getNextId(size_t index) const { return index == this->size() - 1 ? source : id(index + 1); }

    bool isFeasible() const { return costViol.isFeasible(); }

    /** @brief Counts how many routes in `routes` depart from `source` */
    static int nbFromSource(const std::vector<Route<V>>& routes, int source) {
        return std::ranges::count_if(routes, [source](const Route<V>& r) { return r.source == source; });
    }

    void syncStats(const EchelonData& data) {
        double cost = 0.0;
        this->load = 0;
        int prev = this->source;

        for (const auto& vertex : *this) {
            cost += data.distances[prev][VertexTraits<V>::id(vertex)];
            this->load += VertexTraits<V>::demand(vertex, data);
            prev = VertexTraits<V>::id(vertex);
        }
        cost += data.distances[prev][this->source];

        this->costViol.cost = cost;
        this->costViol.violation = std::max(0, this->load - data.vehicleCapacity);
    }

    // Make selected vector operations public
    using Base::back;
    using Base::begin;
    using Base::clear;
    using Base::empty;
    using Base::end;
    using Base::erase;
    using Base::insert;
    using Base::pop_back;
    using Base::push_back;
    using Base::size;
    using Base::operator[];
};

/** @brief First echelon route type with split delivery support */
using FeRoute = Route<FeVertex>;

/** @brief Second echelon route type */
using SeRoute = Route<int>;

template <typename V>
struct std::hash<Route<V>> {
    size_t operator()(const Route<V>& route) const noexcept {
        auto int_hash = std::hash<int>{};
        size_t seed = int_hash(route.source);

        // Hash combine function similar to boost's implementation
        auto hash_combine = [](size_t& seed, size_t hash) { seed ^= hash + 0x9e3779b9 + (seed << 6) + (seed >> 2); };

        // Combine with each vertex ID in sequence
        for (size_t i = 0; i < route.size(); ++i) {
            hash_combine(seed, int_hash(route.id(i)));
        }

        return seed;
    }
};
