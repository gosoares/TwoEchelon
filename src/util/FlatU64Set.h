#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

/**
 * @brief Flat open-addressing (linear probing) hash set of 64-bit keys.
 *
 * Slots store `key + 1` so that `0` marks an empty slot (`UINT64_MAX` is
 * remapped to `1`). Callers are expected to supply already well-mixed keys
 * (e.g., via splitmix/mix64), so the raw key is used directly as the probe
 * index. Provides bounded memory via a hard entry cap.
 */
struct FlatU64Set {
    std::vector<uint64_t> tab;  ///< Backing table; slot value = key + 1 (0 = empty)
    size_t mask = 0;            ///< Bitmask `tab.size() - 1` when allocated
    size_t count = 0;           ///< Number of stored keys

    /// Hard entry cap: on overflow the whole table is cleared.
    static constexpr size_t HARD_CAP = 1u << 20;
    /// Grow the table when load factor would exceed this percentage.
    static constexpr unsigned LOAD_PCT = 65;

    /**
     * @brief Check whether a key is present in the set.
     * @param key Pre-mixed 64-bit key to look up.
     * @return true if the key is stored, false otherwise.
     */
    bool contains(uint64_t key) const {
        if (mask == 0) return false;
        uint64_t want = key + 1;
        if (want == 0) want = 1;  // remap the wrap key UINT64_MAX
        size_t i = static_cast<size_t>(key) & mask;
        while (tab[i]) {
            if (tab[i] == want) return true;
            i = (i + 1) & mask;
        }
        return false;
    }

    /**
     * @brief Insert a key into the set (no-op if already present).
     * @param key Pre-mixed 64-bit key to insert.
     */
    void insert(uint64_t key) {
        if (count >= HARD_CAP) clear();
        if (tab.empty() || (count + 1) * 100 > tab.size() * LOAD_PCT) grow();
        uint64_t want = key + 1;
        if (want == 0) want = 1;
        size_t i = static_cast<size_t>(key) & mask;
        while (tab[i]) {
            if (tab[i] == want) return;
            i = (i + 1) & mask;
        }
        tab[i] = want;
        ++count;
    }

    /**
     * @brief Remove all entries and release backing storage.
     */
    void clear() {
        tab.clear();
        tab.shrink_to_fit();
        mask = 0;
        count = 0;
    }

    /**
     * @brief Double the backing table capacity (initial capacity 4096) and rehash.
     */
    void grow() {
        const size_t newCap = tab.empty() ? (size_t(1) << 12) : tab.size() * 2;
        std::vector<uint64_t> nt(newCap, 0);
        const size_t nm = newCap - 1;
        for (uint64_t v : tab) {
            if (!v) continue;
            size_t i = static_cast<size_t>(v - 1) & nm;
            while (nt[i]) i = (i + 1) & nm;
            nt[i] = v;
        }
        tab.swap(nt);
        mask = nm;
    }
};
