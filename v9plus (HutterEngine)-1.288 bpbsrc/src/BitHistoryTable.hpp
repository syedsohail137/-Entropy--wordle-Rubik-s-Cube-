#pragma once

#include "CoreTypes.hpp"
#include <array>
#include <vector>
#include <cstdint>
#include <algorithm>

namespace v9plus {

// ============================================================================
// v9 256-STATE BIT-HISTORY FSM (PAQ / Mahoney Stationary-Adaptive Counter)
// Maps each 8-bit state ID s in [0..255] to:
//   - n0, n1      : capped bit counts
//   - next0, next1: deterministic state transitions on observing bit 0 or 1
// ============================================================================
struct BitStateEntry {
    uint8_t n0;
    uint8_t n1;
    uint8_t next0;
    uint8_t next1;
};

class BitStateFSM {
public:
    BitStateFSM() noexcept {
        // State 0: virgin (0, 0) -> transitions to state 1 (1, 0) or state 2 (0, 1)
        table_ = { 0, 0, 1, 2 };

        // Populate bounded count lattice (n0 + n1 <= 21) with aging on saturation
        std::array<std::array<uint8_t, 22>, 22> grid{};
        for (auto& row : grid) row.fill(0);

        uint16_t nextId = 1;
        for (int total = 1; total <= 21 && nextId < 256; ++total) {
            for (int c1 = 0; c1 <= total && nextId < 256; ++c1) {
                int c0 = total - c1;
                grid[c0][c1] = static_cast<uint8_t>(nextId);
                table_[nextId].n0 = static_cast<uint8_t>(c0);
                table_[nextId].n1 = static_cast<uint8_t>(c1);
                ++nextId;
            }
        }

        // Fill remaining states (253..255) as high-confidence run states
        while (nextId < 256) {
            table_[nextId] = { 0, 21, 1, static_cast<uint8_t>(nextId) };
            ++nextId;
        }

        // Wire state transitions (with asymmetric count discounting on streak reversal)
        for (int s = 1; s < 256; ++s) {
            int c0 = table_[s].n0;
            int c1 = table_[s].n1;

            // On bit == 0: increment c0, discount c1 if c1 > 2
            int n0_on0 = c0 + 1;
            int n1_on0 = (c1 > 2) ? ((c1 >> 1) + 1) : c1;
            while (n0_on0 + n1_on0 > 21) {
                if (n0_on0 > n1_on0) --n0_on0;
                else                 --n1_on0;
            }
            table_[s].next0 = grid[n0_on0][n1_on0];

            // On bit == 1: increment c1, discount c0 if c0 > 2
            int n0_on1 = (c0 > 2) ? ((c0 >> 1) + 1) : c0;
            int n1_on1 = c1 + 1;
            while (n0_on1 + n1_on1 > 21) {
                if (n1_on1 > n0_on1) --n1_on1;
                else                 --n0_on1;
            }
            table_[s].next1 = grid[n0_on1][n1_on1];
        }
    }

    const BitStateEntry& operator[](uint8_t state) const noexcept {
        return table_[state];
    }

private:
    std::array<BitStateEntry, 256> table_{};
};

inline const BitStateFSM& getBitStateFSM() noexcept {
    static const BitStateFSM fsm;
    return fsm;
}
// ============================================================================
// 4-WAY PROTECTED SET-ASSOCIATIVE BIT-HISTORY TABLE
// Prevents hash collisions from destroying learned contexts while keeping
// per-lookup memory footprint compact (8 bytes per bucket = 4 ways x 2 bytes).
// ============================================================================
class BitHistoryTable {
public:
    explicit BitHistoryTable(uint8_t indexBits = 18)
        : numSets_(1u << std::clamp<uint8_t>(indexBits, 10, 24)),
          setMask_((1u << std::clamp<uint8_t>(indexBits, 10, 24)) - 1u),
          buckets_(1u << std::clamp<uint8_t>(indexBits, 10, 24)),
          lastSetIdx_(0),
          lastWay_(0),
          lastState_(0)
    {
        // Initialize adaptive state-to-probability map with smoothed Laplace prior
        const auto& fsm = getBitStateFSM();
        for (int s = 0; s < 256; ++s) {
            uint32_t c0 = fsm[static_cast<uint8_t>(s)].n0;
            uint32_t c1 = fsm[static_cast<uint8_t>(s)].n1;
            uint32_t p  = ((c1 * 4u + 1u) * 4096u) / ((c0 + c1) * 4u + 2u);
            stateProb_[s] = clampProb(static_cast<int>(p));
        }
        reset();
    }

    void reset() noexcept;

    // Sub-functions implemented in Blocks 3..6:
    uint16_t predict(uint64_t ctxHash, uint16_t fallbackProb = PROB_HALF) noexcept;
    void     update(int bit, uint8_t fastShift = 4) noexcept;

private:
    // 4-way cache bucket (8 bytes total, cache-line aligned)
    struct alignas(8) Bucket4Way {
        std::array<uint8_t, 4> tags{};   // 8-bit secondary checksum tag
        std::array<uint8_t, 4> states{}; // 8-bit BitStateFSM state ID
    };

    uint32_t numSets_;
    uint32_t setMask_;
    std::vector<Bucket4Way>   buckets_;
    std::array<uint16_t, 256> stateProb_{};

    // Cached slot from predict() so update() executes in O(1) without re-hashing
    uint32_t lastSetIdx_ = 0;
    uint8_t  lastWay_    = 0;
    uint8_t  lastState_  = 0;

    uint8_t selectVictimWay(const Bucket4Way& bkt) const noexcept;
};
// ============================================================================
// SUB-FUNCTION: TABLE RESET & ADAPTIVE STATE-TO-PROBABILITY INITIALIZATION
// ============================================================================
inline void BitHistoryTable::reset() noexcept {
    const auto& fsm = getBitStateFSM();
    for (int s = 0; s < 256; ++s) {
        uint32_t c0 = fsm[static_cast<uint8_t>(s)].n0;
        uint32_t c1 = fsm[static_cast<uint8_t>(s)].n1;
        uint32_t p  = ((c1 * 4u + 1u) * 4096u) / ((c0 + c1) * 4u + 2u);
        stateProb_[s] = clampProb(static_cast<int>(p));
    }

    std::fill(buckets_.begin(), buckets_.end(), Bucket4Way{});
    lastSetIdx_ = 0;
    lastWay_    = 0;
    lastState_  = 0;
}
// ============================================================================
// SUB-FUNCTION: PROTECTED LOWEST-COUNT VICTIM EVICTION
// Evicts empty ways first; otherwise evicts the way with the lowest total
// observation count (n0 + n1) so high-confidence contexts survive collisions.
// ============================================================================
inline uint8_t BitHistoryTable::selectVictimWay(const Bucket4Way& bkt) const noexcept {
    // 1. Prefer any empty way (state == 0)
    for (uint8_t w = 0; w < 4; ++w) {
        if (bkt.states[w] == 0) {
            return w;
        }
    }

    // 2. Evict the way with the lowest total observation count (n0 + n1)
    const auto& fsm = getBitStateFSM();
    uint8_t  victimWay = 0;
    uint16_t minWeight = 0xFFFFu;

    for (uint8_t w = 0; w < 4; ++w) {
        const auto& entry = fsm[bkt.states[w]];
        uint16_t weight = static_cast<uint16_t>(entry.n0) + static_cast<uint16_t>(entry.n1);
        if (weight < minWeight) {
            minWeight = weight;
            victimWay = w;
        }
    }

    return victimWay;
}
// ============================================================================
// SUB-FUNCTION: 4-WAY PROTECTED ASSOCIATIVE BIT PREDICTION
// ============================================================================
inline uint16_t BitHistoryTable::predict(uint64_t ctxHash, uint16_t fallbackProb) noexcept {
    const uint32_t setIdx = static_cast<uint32_t>(ctxHash) & setMask_;
    uint8_t tag = static_cast<uint8_t>((ctxHash >> 32) ^ (ctxHash >> 48));
    if (tag == 0) tag = 1u;

    Bucket4Way& bkt = buckets_[setIdx];

    for (uint8_t w = 0; w < 4; ++w) {
        if (bkt.tags[w] == tag) {
            lastSetIdx_ = setIdx;
            lastWay_    = w;
            lastState_  = bkt.states[w];
            // Blend virgin/low-count state 0 with hierarchical fallback
            return (lastState_ == 0) ? fallbackProb : stateProb_[lastState_];
        }
    }

    const uint8_t victim = selectVictimWay(bkt);
    bkt.tags[victim]   = tag;
    bkt.states[victim] = 0;

    lastSetIdx_ = setIdx;
    lastWay_    = victim;
    lastState_  = 0;

    return fallbackProb;
}

// ============================================================================
// SUB-FUNCTION: O(1) DUAL FSM TRANSITION & ADAPTIVE PROBABILITY CALIBRATION
// ============================================================================
inline void BitHistoryTable::update(int bit, uint8_t fastShift) noexcept {
    const auto& fsm   = getBitStateFSM();
    const auto& entry = fsm[lastState_];

    // 1. Advance 256-state BitStateFSM in the cached 4-way slot
    const uint8_t nextState = ((bit & 1) != 0) ? entry.next1 : entry.next0;
    buckets_[lastSetIdx_].states[lastWay_] = nextState;

    // 2. Refine adaptive state-to-probability mapping (state 0 stays fixed at PROB_HALF)
    if (lastState_ != 0) {
        const uint8_t shift  = std::clamp<uint8_t>(fastShift, 2, 8);
        const int     target = ((bit & 1) != 0) ? static_cast<int>(PROB_MAX) : static_cast<int>(PROB_MIN);
        const int     curP   = static_cast<int>(stateProb_[lastState_]);
        const int     delta  = (target - curP) >> shift;

        stateProb_[lastState_] = clampProb(curP + delta);
    }
}
// ============================================================================
// SUB-FUNCTION: MEMORY FOOTPRINT INSPECTOR & NAMESPACE CLOSURE
// ============================================================================
inline size_t estimateBitHistoryTableBytes(uint8_t indexBits) noexcept {
    uint8_t clampedBits = std::clamp<uint8_t>(indexBits, 10, 24);
    return (static_cast<size_t>(1u) << clampedBits) * 8u + 512u;
}

} // namespace v9plus
