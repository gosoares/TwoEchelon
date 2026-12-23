#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <vector>

#include "data/EchelonData.h"
#include "data/Route.h"

/**
 * @brief Cached geometric and capacity summary of one second-echelon route for exact pair pruning.
 *
 * Pure function of the problem distance matrix and the route contents, keyed by the route's
 * content signature (`DescentState::routeSig`). Holds no search history.
 *
 * Precomputes single-customer blocks, cumulative load extrema, and the two farthest anchors from
 * the route's satellite (`w1`, `w2`). Two- and three-customer blocks, pairwise removal savings,
 * and the farthest anchor at least 3 positions away from `w1` (`wFar`) are filled lazily on demand.
 */
struct RouteSummary {
    /// Summary of a contiguous block of customers inside a route.
    struct Block {
        int first = -1;       ///< First customer vertex id of the block
        int last = -1;        ///< Last customer vertex id of the block
        int load = 0;         ///< Total demand of the block
        double inner = 0.0;   ///< Internal path length along the block (0 for single customers)
        double saving = 0.0;  ///< Distance saved by removing the block from its route
    };

    uint64_t sig = 0;       ///< Content signature of the summarized route
    bool valid = false;     ///< True once `build()` has populated this summary
    bool hasTwo = false;    ///< True once 2-blocks, `pairSaving`, and `wFar` are built
    bool hasThree = false;  ///< True once 3-blocks and `wFar` are built

    int source = -1;  ///< Satellite id serving this route
    int size = 0;     ///< Number of customer stops on this route
    int load = 0;     ///< Total delivered demand on this route
    double cost = 0.0;

    int w1 = -1;        ///< Customer id farthest from `source`
    int w2 = -1;        ///< Second farthest customer id from `source` (-1 if `size < 2`)
    int wFar = -1;      ///< Farthest customer id at index distance >= 3 from `w1Pos` (-1 if none)
    int w1Pos = 0;      ///< Position of `w1` in the route
    double r1 = 0.0;    ///< `d(source, w1)`
    double r2 = 0.0;    ///< `d(source, w2)` (0 if `w2 < 0`)
    double rFar = 0.0;  ///< `d(source, wFar)` (0 if `wFar < 0`)

    std::array<std::vector<Block>, 4> blocks;  ///< Contiguous k-blocks for k in {1, 2, 3}
    std::array<int, 4> minLoad{};              ///< Lightest k-block demand for k in {1, 2, 3}
    int maxLoad1 = 0;                          ///< Heaviest single customer demand
    int maxLoad2 = 0;                          ///< Heaviest 2-block demand (or total load if `size < 2`)
    int maxLoad3 = 0;                          ///< Heaviest 3-block demand (or total load if `size < 3`)
    std::vector<double> pairSaving;            ///< Max distance saved removing `i` together with any other stop
    std::vector<double> edges;                 ///< Length of each of the `size + 1` route arcs

    /**
     * @brief Populate base route statistics, 1-blocks, load extrema, and primary anchors (`w1`, `w2`).
     * @param data Second-echelon problem data.
     * @param route Non-empty customer route to summarize.
     * @param signature Content signature identifying `route`.
     */
    void build(const EchelonData& data, const Route<int>& route, uint64_t signature) {
        const auto& dist = data.distances;
        this->sig = signature;
        this->valid = true;
        this->hasTwo = false;
        this->hasThree = false;
        this->source = route.source;
        this->size = static_cast<int>(route.size());
        this->load = route.load();
        this->cost = route.costViol.cost;

        this->minLoad.fill(std::numeric_limits<int>::max());
        this->maxLoad1 = 0;
        this->maxLoad2 = 0;
        this->maxLoad3 = 0;
        this->w1 = -1;
        this->w2 = -1;
        this->wFar = -1;
        this->w1Pos = 0;
        this->r1 = 0.0;
        this->r2 = 0.0;
        this->rFar = 0.0;
        this->blocks[1].resize(static_cast<size_t>(this->size));
        this->edges.resize(static_cast<size_t>(this->size + 1));

        if (this->size == 0) return;

        const int* cum = route.cumulativeLoad.data();
        const double* ds = dist[this->source].data();
        this->edges[0] = ds[route[0]];

        for (int i = 0; i < this->size; ++i) {
            const int v = route[i];
            const double* dv = dist[v].data();
            const double radius = ds[v];
            const int dem = cum[i + 1] - cum[i];

            if (this->w1 < 0 || radius > this->r1) {
                this->r2 = this->r1;
                this->w2 = this->w1;
                this->r1 = radius;
                this->w1 = v;
                this->w1Pos = i;
            } else if (this->w2 < 0 || radius > this->r2) {
                this->r2 = radius;
                this->w2 = v;
            }

            const int prev = i > 0 ? route[i - 1] : this->source;
            const int next = i + 1 < this->size ? route[i + 1] : this->source;
            this->edges[i + 1] = dv[next];
            this->blocks[1][i] = {v, v, dem, 0.0, this->edges[i] + this->edges[i + 1] - dist[prev][next]};

            this->minLoad[1] = std::min(this->minLoad[1], dem);
            this->maxLoad1 = std::max(this->maxLoad1, dem);
            if (i >= 1) {
                const int load2 = cum[i + 1] - cum[i - 1];
                this->minLoad[2] = std::min(this->minLoad[2], load2);
                this->maxLoad2 = std::max(this->maxLoad2, load2);
            }
            if (i >= 2) {
                const int load3 = cum[i + 1] - cum[i - 2];
                this->minLoad[3] = std::min(this->minLoad[3], load3);
                this->maxLoad3 = std::max(this->maxLoad3, load3);
            }
        }
        if (this->size < 2) this->maxLoad2 = this->load;
        if (this->size < 3) this->maxLoad3 = this->load;
    }

    /** @brief Lazily build 2-blocks, pairwise removal savings, and `wFar`. */
    void ensureTwo(const EchelonData& data) {
        if (this->hasTwo) return;
        this->hasTwo = true;
        this->buildBlocks(data, 2);
        if (!this->hasThree) this->computeAnchorFar(data);

        this->pairSaving.assign(static_cast<size_t>(this->size), 0.0);
        for (int i = 0; i < this->size; ++i) {
            for (int j = i + 1; j < this->size; ++j) {
                const double sav =
                    (j == i + 1) ? this->blocks[2][i].saving : (this->blocks[1][i].saving + this->blocks[1][j].saving);
                this->pairSaving[i] = std::max(this->pairSaving[i], sav);
                this->pairSaving[j] = std::max(this->pairSaving[j], sav);
            }
        }
    }

    /** @brief Lazily build 3-blocks and `wFar`. */
    void ensureThree(const EchelonData& data) {
        if (this->hasThree) return;
        this->hasThree = true;
        this->buildBlocks(data, 3);
        if (!this->hasTwo) this->computeAnchorFar(data);
    }

   private:
    /** @brief Find the customer farthest from `source` that cannot share a 3-block with `w1Pos`. */
    void computeAnchorFar(const EchelonData& data) {
        this->wFar = -1;
        this->rFar = 0.0;
        const double* ds = data.distances[this->source].data();
        for (int i = 0; i < this->size; ++i) {
            if (i >= this->w1Pos + 3 || i + 3 <= this->w1Pos) {
                const int v = this->blocks[1][i].first;
                const double radius = ds[v];
                if (this->wFar < 0 || radius > this->rFar) {
                    this->rFar = radius;
                    this->wFar = v;
                }
            }
        }
    }

    /** @brief Build contiguous k-blocks (k in {2, 3}) from precomputed 1-blocks and arc lengths. */
    void buildBlocks(const EchelonData& data, int k) {
        auto& out = this->blocks[static_cast<size_t>(k)];
        out.clear();
        if (this->size < k) return;

        const auto& dist = data.distances;
        out.reserve(static_cast<size_t>(this->size - k + 1));
        for (int i = 0; i + k <= this->size; ++i) {
            double inner = 0.0;
            int blkLoad = 0;
            for (int q = i; q < i + k; ++q) {
                blkLoad += this->blocks[1][q].load;
                if (q > i) inner += this->edges[q];
            }
            const int prev = i > 0 ? this->blocks[1][i - 1].first : this->source;
            const int next = i + k < this->size ? this->blocks[1][i + k].first : this->source;
            const double saving = this->edges[i] + inner + this->edges[i + k] - dist[prev][next];
            out.push_back({this->blocks[1][i].first, this->blocks[1][i + k - 1].first, blkLoad, inner, saving});
        }
    }
};

/**
 * @brief Exact route-pair triangle-inequality lower bounds for feasible second-echelon routes.
 *
 * Every predicate returns `false` only when it is mathematically impossible for any move of that
 * class to strictly improve total distance under symmetric triangle-inequality distances
 * (`data.metricDistances == true`) between two capacity-feasible routes.
 *
 * When a block X (endpoints h, l, internal path length `inner`, removal saving `sav`) moves from
 * route A into route B (satellite t, length L_B) while customer w of B remains on B:
 * - Removing X and inserting arbitrary stops into A saves at most `sav(X)` (metric insertions >= 0).
 * - The resulting tour of B visits t, w, and X (in either orientation), so its length is at least
 *   `inner + d(t, w) + min(d(t, h) + d(l, w), d(t, l) + d(h, w))`.
 * Taking the minimum over two anchors that cannot both be removed (`w1, w2` when one stop leaves B,
 * or `w1, wFar` when up to three consecutive stops leave B) gives an exact lower bound on total delta.
 */
struct RoutePairBounds {
    /// Floating-point safety margin on lower-bound inequalities.
    static constexpr double FLOOR_EPS = 1e-9;

    /// Bitmask returned by `singles()`: bit 0 = any single can enter, bit 1 = also fits 1-relocation / chain.
    static constexpr uint8_t SINGLE_ANY = 1u << 0;
    static constexpr uint8_t SINGLE_RELOC_CAP = 1u << 1;

    /** @brief Exact length-change lower bound of `to` when `block` enters and anchor `w` stays. */
    static double anchorFloor(
        const RouteSummary::Block& block, const double* ds, const double* dw, double rw, double targetCost
    ) {
        return block.inner + rw - targetCost +
               std::min(ds[block.first] + dw[block.last], ds[block.last] + dw[block.first]);
    }

    /**
     * @brief Test whether any single customer of `from` can improve by entering `to` while <= 1 stop leaves `to`.
     * @return Bitmask combining `SINGLE_ANY` (ignoring capacity) and `SINGLE_RELOC_CAP` (capacity-feasible for
     *         single-customer relocation or 3-route ejection chain).
     */
    static uint8_t singles(const EchelonData& data, const RouteSummary& from, const RouteSummary& to) {
        if (from.size == 0 || to.size == 0) return 0;

        const auto& dist = data.distances;
        const double* ds = dist[to.source].data();
        const double* d1 = dist[to.w1].data();
        const double* d2 = to.w2 >= 0 ? dist[to.w2].data() : ds;
        const int cap = data.vehicleCapacity - to.load + to.maxLoad1;

        uint8_t mask = 0;
        for (const RouteSummary::Block& x : from.blocks[1]) {
            if (x.load > cap && (mask & SINGLE_ANY) != 0) continue;
            const double base = ds[x.first] - to.cost - x.saving;
            if (base + ds[x.first] >= FLOOR_EPS) continue;
            if (base + std::min(d1[x.first] + to.r1, d2[x.first] + to.r2) < FLOOR_EPS) {
                mask |= SINGLE_ANY;
                if (x.load <= cap) return SINGLE_ANY | SINGLE_RELOC_CAP;
            }
        }
        return mask;
    }

    /**
     * @brief Test whether any k-block of `from` can enter `to` while up to 3 consecutive stops leave `to`.
     * @pre `from.ensureTwo()` (if k == 2) or `from.ensureThree()` (if k == 3) and `to.wFar` initialized.
     */
    static bool blocks(const EchelonData& data, const RouteSummary& from, const RouteSummary& to, int k) {
        if (from.size < k || to.size == 0) return false;

        const auto& dist = data.distances;
        const double* ds = dist[to.source].data();
        const double* d1 = dist[to.w1].data();
        const double* df = to.wFar >= 0 ? dist[to.wFar].data() : ds;
        const int cap = data.vehicleCapacity - to.load + std::max({to.maxLoad1, to.maxLoad2, to.maxLoad3});

        for (const RouteSummary::Block& x : from.blocks[static_cast<size_t>(k)]) {
            if (x.load > cap) continue;
            if (x.inner - to.cost + ds[x.first] + ds[x.last] >= x.saving + FLOOR_EPS) continue;
            const double lb =
                std::min(anchorFloor(x, ds, d1, to.r1, to.cost), anchorFloor(x, ds, df, to.rFar, to.cost));
            if (lb < x.saving + FLOOR_EPS) return true;
        }
        return false;
    }

    /**
     * @brief Test whether some single customer of `from` beats the empty-target floor into `to`.
     *
     * Used for SWAP*'s capacity-blocked exchange where two customers leave `to` (so no anchor of
     * `to` is guaranteed to remain).
     */
    static bool farIn(const EchelonData& data, const RouteSummary& from, const RouteSummary& to) {
        if (from.size == 0 || to.size == 0) return false;
        const double* ds = data.distances[to.source].data();
        for (const RouteSummary::Block& x : from.blocks[1]) {
            if (2.0 * ds[x.first] - to.cost < x.saving + FLOOR_EPS) return true;
        }
        return false;
    }

    /**
     * @brief Test whether some customer of `from` can enter `to` (<= 1 stop leaves `to`) when two stops leave `from`.
     * @pre `from.ensureTwo()` has been called.
     */
    static bool ejects(const EchelonData& data, const RouteSummary& from, const RouteSummary& to) {
        if (from.size < 2 || to.size == 0) return false;

        const auto& dist = data.distances;
        const double* ds = dist[to.source].data();
        const double* d1 = dist[to.w1].data();
        const double* d2 = to.w2 >= 0 ? dist[to.w2].data() : ds;
        for (int i = 0; i < from.size; ++i) {
            const int v = from.blocks[1][i].first;
            if (ds[v] - to.cost + std::min(d1[v] + to.r1, d2[v] + to.r2) < from.pairSaving[i] + FLOOR_EPS) {
                return true;
            }
        }
        return false;
    }

    /** @brief Test whether a SWAP* capacity-blocked exchange (either direction) can possibly improve. */
    static bool blockedExchangePossible(const EchelonData& data, RouteSummary& a, RouteSummary& b) {
        a.ensureTwo(data);
        b.ensureTwo(data);
        return (farIn(data, a, b) && ejects(data, b, a)) || (farIn(data, b, a) && ejects(data, a, b));
    }
};
