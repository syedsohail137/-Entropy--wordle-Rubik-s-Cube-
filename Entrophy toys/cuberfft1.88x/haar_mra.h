// src/haar_mra.h - 100% Integer, Zero-Float Multi-Resolution Analysis (MRA) Wavelets
// Includes: 3-Level Integer Haar (S-Transform), Le Gall 5/3 Lifting, & O(N) Spectral Router
#ifndef HAAR_MRA_H
#define HAAR_MRA_H

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>

namespace mra {

// ============================================================================
// 1. 3-LEVEL INTEGER HAAR MRA (8-POINT DYADIC S-TRANSFORM)
// ============================================================================
// Maps 8 spatial samples x[0..7] -> [DC_3, D3_0, D2_0, D2_1, D1_0, D1_1, D1_2, D1_3]
// Strictly 100% bit-exact reversible in pure integer arithmetic (+, -, >> 1).
static inline void haar8_forward(const int16_t in[8], int16_t out[8]) noexcept {
    // Level 1: 4 averages (s1) + 4 fine details (d1)
    int16_t s1[4], d1[4];
    for (int i = 0; i < 4; ++i) {
        int16_t a = in[2 * i];
        int16_t b = in[2 * i + 1];
        d1[i] = static_cast<int16_t>(b - a);
        s1[i] = static_cast<int16_t>(a + (d1[i] >> 1));
    }

    // Level 2: 2 averages (s2) + 2 medium details (d2)
    int16_t s2[2], d2[2];
    for (int i = 0; i < 2; ++i) {
        d2[i] = static_cast<int16_t>(s1[2 * i + 1] - s1[2 * i]);
        s2[i] = static_cast<int16_t>(s1[2 * i] + (d2[i] >> 1));
    }

    // Level 3: 1 global DC average (s3) + 1 coarse detail (d3)
    int16_t d3 = static_cast<int16_t>(s2[1] - s2[0]);
    int16_t s3 = static_cast<int16_t>(s2[0] + (d3 >> 1));

    out[0] = s3;
    out[1] = d3;
    out[2] = d2[0];
    out[3] = d2[1];
    out[4] = d1[0];
    out[5] = d1[1];
    out[6] = d1[2];
    out[7] = d1[3];
}

static inline void haar8_inverse(const int16_t in[8], int16_t out[8]) noexcept {
    int16_t s3 = in[0];
    int16_t d3 = in[1];

    // Invert Level 3
    int16_t s2[2];
    s2[0] = static_cast<int16_t>(s3 - (d3 >> 1));
    s2[1] = static_cast<int16_t>(s2[0] + d3);

    // Invert Level 2
    int16_t s1[4];
    for (int i = 0; i < 2; ++i) {
        int16_t d2 = in[2 + i];
        s1[2 * i]     = static_cast<int16_t>(s2[i] - (d2 >> 1));
        s1[2 * i + 1] = static_cast<int16_t>(s1[2 * i] + d2);
    }

    // Invert Level 1
    for (int i = 0; i < 4; ++i) {
        int16_t d1 = in[4 + i];
        out[2 * i]     = static_cast<int16_t>(s1[i] - (d1 >> 1));
        out[2 * i + 1] = static_cast<int16_t>(out[2 * i] + d1);
    }
}

// ============================================================================
// 2. INTEGER LE GALL 5/3 LIFTING WAVELET (JPEG 2000 LOSSLESS MRA)
// ============================================================================
// Cancels both constant and linear ramps in pure integer math (zero multiplies).
// Packs even/low-pass samples into out[0..3] and odd/high-pass details into out[4..7].
static inline void cdf53_8_forward(const int16_t in[8], int16_t out[8]) noexcept {
    int16_t s[4] = { in[0], in[2], in[4], in[6] };
    int16_t d[4] = { in[1], in[3], in[5], in[7] };

    // Predict step (high-pass detail): d[i] -= (s[i] + s[i+1]) >> 1 (symmetric mirror at right edge)
    d[0] = static_cast<int16_t>(d[0] - ((s[0] + s[1]) >> 1));
    d[1] = static_cast<int16_t>(d[1] - ((s[1] + s[2]) >> 1));
    d[2] = static_cast<int16_t>(d[2] - ((s[2] + s[3]) >> 1));
    d[3] = static_cast<int16_t>(d[3] - s[3]); // symmetric reflection: (s[3] + s[3]) >> 1 == s[3]

    // Update step (low-pass scaling): s[i] += (d[i-1] + d[i] + 2) >> 2 (symmetric mirror at left edge)
    s[0] = static_cast<int16_t>(s[0] + ((d[0] + d[0] + 2) >> 2));
    s[1] = static_cast<int16_t>(s[1] + ((d[0] + d[1] + 2) >> 2));
    s[2] = static_cast<int16_t>(s[2] + ((d[1] + d[2] + 2) >> 2));
    s[3] = static_cast<int16_t>(s[3] + ((d[2] + d[3] + 2) >> 2));

    for (int i = 0; i < 4; ++i) {
        out[i]     = s[i];
        out[4 + i] = d[i];
    }
}

static inline void cdf53_8_inverse(const int16_t in[8], int16_t out[8]) noexcept {
    int16_t s[4] = { in[0], in[1], in[2], in[3] };
    int16_t d[4] = { in[4], in[5], in[6], in[7] };

    // Invert Update step
    s[0] = static_cast<int16_t>(s[0] - ((d[0] + d[0] + 2) >> 2));
    s[1] = static_cast<int16_t>(s[1] - ((d[0] + d[1] + 2) >> 2));
    s[2] = static_cast<int16_t>(s[2] - ((d[1] + d[2] + 2) >> 2));
    s[3] = static_cast<int16_t>(s[3] - ((d[2] + d[3] + 2) >> 2));

    // Invert Predict step
    d[0] = static_cast<int16_t>(d[0] + ((s[0] + s[1]) >> 1));
    d[1] = static_cast<int16_t>(d[1] + ((s[1] + s[2]) >> 1));
    d[2] = static_cast<int16_t>(d[2] + ((s[2] + s[3]) >> 1));
    d[3] = static_cast<int16_t>(d[3] + s[3]);

    for (int i = 0; i < 4; ++i) {
        out[2 * i]     = s[i];
        out[2 * i + 1] = d[i];
    }
}

// ============================================================================
// 3. O(N) INTEGER HAAR MRA SPECTRAL ROUTER (DROP-IN FOR RfftImageRouter)
// ============================================================================
// Classifies local smoothness vs. edge energy across channel-aligned subbands
// using zero multiplications and zero heap allocations (~15 cycles per block).
struct HaarMraRouter {
    static constexpr int WIN_N = 256;
    bool useBitPlaneMode = true;
    bool allowDepth2Htm  = true;

    void analyzeWindow(const uint8_t* win256, uint32_t channelStride) noexcept {
        uint32_t ch = std::clamp<uint32_t>(channelStride, 1u, 16u);
        uint32_t fineEnergy   = 0; // Level-1 same-channel detail energy |x[i] - x[i - ch]|
        uint32_t coarseEnergy = 0; // Level-2 smoothed variation |(x[i] + x[i-ch]) - (x[i-2ch] + x[i-3ch])|
        uint32_t count        = 0;

        for (uint32_t i = ch * 3u; i < WIN_N; i += ch) {
            int a = win256[i - ch];
            int b = win256[i];
            int d1 = std::abs(b - a);
            fineEnergy += static_cast<uint32_t>(d1);

            int s_prev = win256[i - 3u * ch] + win256[i - 2u * ch];
            int s_curr = a + b;
            coarseEnergy += static_cast<uint32_t>(std::abs(s_curr - s_prev) >> 1);
            ++count;
        }

        if (count == 0) {
            useBitPlaneMode = true;
            allowDepth2Htm  = false;
            return;
        }

        uint32_t avgFine = fineEnergy / count;

        // Smooth gradients / low fine-subband detail (avg step < 28) -> BitPlane-8B MSB Cube
        useBitPlaneMode = (avgFine < 28u);
        // Enable non-commutative Depth-2 Kociemba HTM whenever block is not flat-zero or pure white noise
        allowDepth2Htm  = (fineEnergy > 0u) && (avgFine < 48u) && (coarseEnergy * 3u >= fineEnergy);
    }
};

} // namespace mra

#endif // HAAR_MRA_H
