#pragma once

#include "CoreTypes.hpp"
#include <vector>
#include <array>
#include <cstdint>
#include <cstddef>

namespace v9plus {

// ============================================================================
// v9 TIER-4 32-BIT BIT-RENORMALIZED ARITHMETIC CODER (100% Lossless Invariant)
// Uses 32-bit [low, high] interval with E1/E2/E3 underflow scaling.
// Guaranteed never to underflow or desynchronize for any p1 in [1..4095].
// ============================================================================
class ArithmeticEncoder {
public:
    explicit ArithmeticEncoder(std::vector<uint8_t>& outputBuffer) noexcept
        : out_(outputBuffer) {}

    // Encodes a single binary outcome (0 or 1) given 12-bit probability p1 = P(bit == 1)
    void encodeBit(uint16_t p1, int bit) noexcept {
        const uint32_t prob1 = clampProb(static_cast<int>(p1));
        const uint32_t prob0 = 4096u - prob1;

        const uint64_t span   = static_cast<uint64_t>(high_ - low_) + 1ull;
        uint64_t       offset = (span * prob0) >> 12;
        if (offset == 0ull)      offset = 1ull;
        else if (offset >= span) offset = span - 1ull;
        const uint32_t mid    = low_ + static_cast<uint32_t>(offset - 1ull);

        if ((bit & 1) == 0) {
            high_ = mid;
        } else {
            low_  = mid + 1u;
        }

        // E1/E2 MSB convergence and E3 underflow straddle renormalization
        while (true) {
            if ((high_ & 0x80000000u) == (low_ & 0x80000000u)) {
                int outBit = static_cast<int>(high_ >> 31);
                emitBit(outBit);
                while (pendingBits_ > 0) {
                    emitBit(outBit ^ 1);
                    --pendingBits_;
                }
            } else if ((low_ & 0x40000000u) != 0u && (high_ & 0x40000000u) == 0u) {
                ++pendingBits_;
                low_  &= 0x3FFFFFFFu;
                high_ |= 0x40000000u;
            } else {
                break;
            }
            low_  <<= 1;
            high_ = (high_ << 1) | 1u;
        }
    }
    // Terminates the compressed bitstream and flushes remaining interval bits
    void flush() noexcept {
        if (flushed_) return;
        flushed_ = true;

        ++pendingBits_;
        int finalBit = ((low_ & 0x40000000u) != 0u) ? 1 : 0;
        emitBit(finalBit);
        while (pendingBits_ > 0) {
            emitBit(finalBit ^ 1);
            --pendingBits_;
        }

        // Flush remaining 30 bits of low_ so the final byte interval is 100% unambiguous
        for (int shift = 29; shift >= 0; --shift) {
            emitBit(static_cast<int>((low_ >> shift) & 1u));
        }
        if (bitCount_ > 0) {
            out_.push_back(static_cast<uint8_t>(bitBuf_ << (8 - bitCount_)));
            bitBuf_   = 0;
            bitCount_ = 0;
        }
        for (int i = 0; i < 4; ++i) out_.push_back(0u);
    }

private:
    std::vector<uint8_t>& out_;
    uint32_t low_         = 0x00000000u;
    uint32_t high_        = 0xFFFFFFFFu;
    uint32_t pendingBits_ = 0u;
    uint8_t  bitBuf_      = 0u;
    uint8_t  bitCount_    = 0u;
    bool     flushed_     = false;

    void emitBit(int b) noexcept {
        bitBuf_ = static_cast<uint8_t>((bitBuf_ << 1) | (b & 1));
        if (++bitCount_ == 8) {
            out_.push_back(bitBuf_);
            bitBuf_   = 0;
            bitCount_ = 0;
        }
    }
};
// ============================================================================
// v9 TIER-4 32-BIT BIT-RENORMALIZED ARITHMETIC DECODER
// ============================================================================
class ArithmeticDecoder {
public:
    ArithmeticDecoder(const uint8_t* inputData, size_t inputSize) noexcept
        : data_(inputData), size_(inputSize)
    {
        for (int i = 0; i < 32; ++i) {
            code_ = (code_ << 1) | readBit();
        }
    }

    // Decodes a single binary outcome given identical 12-bit probability p1 = P(bit == 1)
    int decodeBit(uint16_t p1) noexcept {
        const uint32_t prob1 = clampProb(static_cast<int>(p1));
        const uint32_t prob0 = 4096u - prob1;

        const uint64_t span   = static_cast<uint64_t>(high_ - low_) + 1ull;
        uint64_t       offset = (span * prob0) >> 12;
        if (offset == 0ull)      offset = 1ull;
        else if (offset >= span) offset = span - 1ull;
        const uint32_t mid    = low_ + static_cast<uint32_t>(offset - 1ull);

        int bit = 0;
        if (code_ <= mid) {
            bit   = 0;
            high_ = mid;
        } else {
            bit  = 1;
            low_ = mid + 1u;
        }
        // Symmetric E1/E2 MSB shift and E3 underflow straddle renormalization
        while (true) {
            if ((high_ & 0x80000000u) == (low_ & 0x80000000u)) {
                // MSB matches: shift out
            } else if ((low_ & 0x40000000u) != 0u && (high_ & 0x40000000u) == 0u) {
                code_ ^= 0x40000000u;
                low_  &= 0x3FFFFFFFu;
                high_ |= 0x40000000u;
            } else {
                break;
            }
            low_  <<= 1;
            high_ = (high_ << 1) | 1u;
            code_ = (code_ << 1) | readBit();
        }
        return bit;
    }

private:
    const uint8_t* data_    = nullptr;
    size_t         size_    = 0u;
    size_t         bytePos_ = 0u;
    uint8_t        bitMask_ = 0u;
    uint8_t        curByte_ = 0u;
    uint32_t       low_     = 0x00000000u;
    uint32_t       high_    = 0xFFFFFFFFu;
    uint32_t       code_    = 0x00000000u;

    uint32_t readBit() noexcept {
        if (bitMask_ == 0u) {
            curByte_ = (bytePos_ < size_) ? data_[bytePos_++] : 0u;
            bitMask_ = 0x80u;
        }
        uint32_t b = ((curByte_ & bitMask_) != 0u) ? 1u : 0u;
        bitMask_ >>= 1;
        return b;
    }
};
// ============================================================================
// SUB-FUNCTION: STARTUP ROUND-TRIP INVARIANT VERIFIER
// Exercises 512 pseudo-random 12-bit probabilities [1..4095] across extreme
// skews and E1/E2/E3 renormalization boundaries to guarantee 0-bit drift.
// ============================================================================
inline bool verifyArithmeticCoderRoundTrip() noexcept {
    std::vector<uint8_t> stream;
    ArithmeticEncoder enc(stream);

    uint32_t seed = 0x12345678u;
    std::array<uint16_t, 512> probs{};
    std::array<int, 512>      bits{};

    for (size_t i = 0; i < 512; ++i) {
        seed     = seed * 1664525u + 1013904223u;
        probs[i] = clampProb(static_cast<int>((seed >> 20) & 0x0FFFu));
        bits[i]  = static_cast<int>((seed >> 19) & 1u);
        enc.encodeBit(probs[i], bits[i]);
    }
    enc.flush();

    ArithmeticDecoder dec(stream.data(), stream.size());
    for (size_t i = 0; i < 512; ++i) {
        if (dec.decodeBit(probs[i]) != bits[i]) {
            return false;
        }
    }
    return true;
}
// ============================================================================
// SUB-FUNCTION: EXTREME-PROBABILITY BOUNDARY VERIFIER (p1 = 1 & p1 = 4095)
// ============================================================================
inline bool verifyArithmeticCoderExtremes() noexcept {
    std::vector<uint8_t> stream;
    ArithmeticEncoder enc(stream);

    for (int i = 0; i < 128; ++i) {
        uint16_t p = (i & 1) ? PROB_MAX : PROB_MIN;
        int      b = (i >> 1) & 1;
        enc.encodeBit(p, b);
    }
    enc.flush();

    ArithmeticDecoder dec(stream.data(), stream.size());
    for (int i = 0; i < 128; ++i) {
        uint16_t p = (i & 1) ? PROB_MAX : PROB_MIN;
        int      b = (i >> 1) & 1;
        if (dec.decodeBit(p) != b) {
            return false;
        }
    }
    return true;
}

} // namespace v9plus
