#pragma once

#include <cstddef>

/**
 * @brief Represents a contiguous block of indices in a route
 *
 * Provides functionality to access and manipulate fixed-size blocks of vertices:
 * - Access first/last indices of the block
 * - Check adjacency with other blocks
 * - Index-based access to positions within the block
 *
 * @tparam B Size of the block
 */
template <size_t B>
struct Block {
    const size_t pos;  ///< Starting position of the block in the route

    /// @brief Returns the index of the first element in the block
    inline size_t first() const { return pos; }

    /// @brief Returns the index of the last element in the block
    inline size_t last() const { return pos + B - 1; }

    /**
     * @brief Checks if this block is adjacent to another block
     *
     * @tparam B2 Size of the other block
     * @param other The block to check adjacency with
     * @return true if blocks are adjacent, false otherwise
     */
    template <size_t B2>
    inline bool adjacent(const Block<B2>& other) const {
        return (last() + 1 == other.first()) || (other.last() + 1 == first());
    }

    /**
     * @brief Checks if this block is before another block
     * @note This method assumes that the blocks do not overlap
     *
     * @tparam B2 Size of the other block
     * @param other The block to check against
     * @return true if this block is before the other block, false otherwise
     */
    template <size_t B2>
    inline bool isBefore(const Block<B2>& other) const {
        return isBefore(other.pos);
    }

    /**
     * @brief Checks if this block is before a position
     * @note This method assumes that the position is not within the block
     *
     * @param pos The position to check against
     * @return true if this block is before the position, false otherwise
     */
    inline bool isBefore(size_t pos) const { return this->pos < pos; }

    /**
     * @brief Access operator to get the i-th position in the block
     * @param i Index within the block [0, B-1]
     * @return Actual position in the route for the i-th element
     */
    size_t operator[](size_t i) const { return pos + i; }
};
