#ifndef ROUTE_H
#define ROUTE_H
#pragma once

#include <algorithm>
#include <concepts>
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
struct Route {
    int source;               ///< Starting vertex of the route (depot or satellite)
    std::vector<V> vertices;  ///< Sequence of vertices in the route

    Route(int source, std::vector<V> vertices = {})
        : source(source)
        , vertices(std::move(vertices)) {}

    // Computed values
    int load = 0;
    CostViol costViol = CostViol::zero();

    /** @brief Get vertex id at given position */
    int id(size_t index) const { return VertexTraits<V>::id(vertices[index]); }

    /** @brief Get delivered demand at given position */
    int demand(size_t index, const EchelonData data) const { return VertexTraits<V>::demand(vertices[index], data); }

    /** @brief Get the id of the vertex after `index` */
    int getPrevId(size_t index) const { return index == 0 ? source : id(index - 1); }

    /** @brief Get the id of the vertex before `index` */
    int getNextId(size_t index) const { return index == vertices.size() - 1 ? source : id(index + 1); }

    bool isFeasible() const { return costViol.isFeasible(); }

    /** @brief Counts how many routes in `routes` depart from `source` */
    static int nbFromSource(const std::vector<Route<V> >& routes, int source) {
        return std::ranges::count_if(routes, [source](const Route<V>& r) { return r.source == source; });
    }

    void syncStats(const EchelonData& data) {
        double cost = 0.0;
        this->load = 0;
        int prev = this->source;

        for (const auto& vertex : this->vertices) {
            cost += data.distances[prev][VertexTraits<V>::id(vertex)];
            this->load += VertexTraits<V>::demand(vertex, data);
            prev = VertexTraits<V>::id(vertex);
        }
        cost += data.distances[prev][this->source];

        this->costViol.cost = cost;
        this->costViol.violation = std::max(0, this->load - data.vehicleCapacity);
    }

    // Vector-like interface
    size_t size() const { return vertices.size(); }
    void push_back(const V& vertex) { vertices.push_back(vertex); }
    void push_back(V&& vertex) { vertices.push_back(vertex); }
    void emplace_back(V&& vertex) { vertices.emplace_back(source, vertices); }
    void pop_back() { vertices.pop_back(); }
    bool empty() const { return vertices.empty(); }
    void clear() { vertices.clear(); }
    auto erase(const std::vector<V>::iterator& pos) { return vertices.erase(pos); }
    auto erase(const std::vector<V>::iterator& first, const std::vector<V>::iterator& last) {
        return vertices.erase(first, last);
    }
    auto& back() { return vertices.back(); }
    const auto& back() const { return vertices.back(); }
    auto insert(const std::vector<V>::iterator& pos, const V& vertex) { return vertices.insert(pos, vertex); }
    auto insert(const std::vector<V>::iterator& pos, V&& vertex) { return vertices.insert(pos, vertex); }
    template <typename InputIt>
    auto insert(const std::vector<V>::iterator& pos, InputIt first, InputIt last) {
        return vertices.insert(pos, first, last);
    }
    auto& operator[](size_t index) { return vertices[index]; }
    const auto& operator[](size_t index) const { return vertices[index]; }
    const auto begin() const { return vertices.begin(); }
    const auto end() const { return vertices.end(); }
    auto begin() { return vertices.begin(); }
    auto end() { return vertices.end(); }
};

/** @brief First echelon route type with split delivery support */
using FeRoute = Route<FeVertex>;

/** @brief Second echelon route type */
using SeRoute = Route<int>;

#endif  // ROUTE_H
