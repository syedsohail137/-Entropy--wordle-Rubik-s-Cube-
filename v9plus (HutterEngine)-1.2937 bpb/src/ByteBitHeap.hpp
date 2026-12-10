// ============================================================================
// BLOCK 1 OF 6: HEADER & O(1) PER-BIT PROBABILITY SEGMENT TREE DECLARATION
// ============================================================================
#pragma once

#include "CoreTypes.hpp"
#include <array>
#include <cstdint>

namespace v9plus {

// ============================================================================
// O(1) PER-BIT PROBABILITY SEGMENT TREE (64-Bit Overflow-Safe)
// Leaf nodes [256..511] store byte weights c = 0..255.
// Internal nodes [1..255] store exact 64-bit subtree sums; for any bitIdx (0..7)
// and MSB-masked prefix, node = (1 << bitIdx) | topBits gives exact
// left-child (bit=0) at [node * 2] and right-child (bit=1) at [node * 2 + 1].
// ============================================================================
struct ByteBitHeap {
    std::array<uint64_t, 512> tree{};
    uint64_t totalWeight = 0;

    void clear() noexcept;

    template <typename WeightT>
    void buildFromWeights(const std::array<WeightT, 256>& weights) noexcept;

    uint16_t predictBit(
        uint8_t  bitIdx,
        uint8_t  partialByte,
        uint32_t priorNum = 1u,
        uint32_t priorDen = 2u) const noexcept;
};

// ============================================================================
// BLOCK 2 OF 6: CLEAR & 64-BIT LEAF WEIGHT INITIALIZATION
// ============================================================================
inline void ByteBitHeap::clear() noexcept {
    tree.fill(0ull);
    totalWeight = 0ull;
}

template <typename WeightT>
inline void ByteBitHeap::buildFromWeights(const std::array<WeightT, 256>& weights) noexcept {
    for (uint32_t c = 0; c < 256u; ++c) {
        tree[256u + c] = static_cast<uint64_t>(weights[c]);
    }
// ============================================================================
// BLOCK 3 OF 6: BOTTOM-UP SEGMENT TREE SUMMATION
// ============================================================================
    for (uint32_t node = 255u; node >= 1u; --node) {
        tree[node] = tree[node << 1] + tree[(node << 1) | 1u];
    }
    totalWeight = tree[1];
}

// ============================================================================
// BLOCK 4 OF 6: O(1) BIT QUERY PREFIX RESOLUTION & GUARD CHECKS
// ============================================================================
inline uint16_t ByteBitHeap::predictBit(
    uint8_t  bitIdx,
    uint8_t  partialByte,
    uint32_t priorNum,
    uint32_t priorDen) const noexcept
{
    if (totalWeight == 0ull || bitIdx > 7u) return PROB_HALF;

    // Top `bitIdx` bits of MSB-aligned partialByte select the exact subtree root
    const uint32_t prefixBits = (bitIdx == 0u)
        ? 0u
        : (static_cast<uint32_t>(partialByte) >> (8u - bitIdx));
    const uint32_t node = (1u << bitIdx) | prefixBits;
// ============================================================================
// BLOCK 5 OF 6: 64-BIT OVERFLOW-SAFE PROBABILITY COMPUTATION
// ============================================================================
    const uint64_t w0  = tree[node << 1];
    const uint64_t w1  = tree[(node << 1) | 1u];
    const uint64_t tot = w0 + w1;
    if (tot == 0ull) return PROB_HALF;

    const uint64_t num = (w1 + static_cast<uint64_t>(priorNum)) * 4096ull;
    const uint64_t den = tot + static_cast<uint64_t>(priorDen);
    const uint32_t p   = static_cast<uint32_t>(num / den);

// ============================================================================
// BLOCK 6 OF 6: PROBABILITY CLAMPING & NAMESPACE CLOSURE
// ============================================================================
    return clampProb(static_cast<int32_t>(p));
}

} // namespace v9plus
