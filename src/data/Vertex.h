#pragma once

#include <type_traits>

/**
 * @brief Vertex type for first echelon routes that support split delivery
 */
struct FeVertex {
    int id;
    int demand;
    operator int() const = delete;  // Prevent implicit conversion to int
    bool operator==(const FeVertex&) const = default;  // Compares id and demand
};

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
 */
template <>
struct VertexTraits<int> {
    static int id(int v) { return v; }
};

/**
 * @brief The FeVertex type has its own id property
 * It is used for first echelon routes with split delivery
 */
template <>
struct VertexTraits<FeVertex> {
    static int id(const FeVertex& v) { return v.id; }
};
