// src/fft.h - Fixed-Point Q32 & Rational FFT Header with Twiddle Cache (Part 1 of 2)

#ifndef RFFT_H
#define RFFT_H

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <stdexcept>
#include <unordered_map>
#include <vector>

namespace rfft {

using i64  = int64_t;
using i128 = __int128_t;

static constexpr i64 PI_NUM       = 103993; // Best 64-bit coprime rational pi (~5.7e-10 error)
static constexpr i64 PI_DEN       = 33102;
static constexpr i64 PI_NUM_SMALL = 355;    // Compact 16-bit rational pi (~2.6e-7 error)
static constexpr i64 PI_DEN_SMALL = 113;

static constexpr int SHIFT    = 32;
static constexpr i64 ONE_Q32  = 1LL << SHIFT;
static constexpr i64 HALF_Q32 = 1LL << (SHIFT - 1);

struct Cplx {
    i64 re; // Q32 fixed-point
    i64 im; // Q32 fixed-point
};

struct Rational {
    i64 num;
    i64 den;
};

struct Triple {
    i64 m, n, a, b, c;
};

static constexpr Triple BEST_TRIPLES[] = {
    {2, 1, 3, 4, 5},
    {5, 2, 21, 20, 29},
    {12, 5, 119, 120, 169},
    {70, 29, 4059, 4060, 5741},
    {169, 70, 23661, 23660, 33461},
    {408, 169, 137903, 137904, 195025},
    {985, 408, 803761, 803760, 1136689},
    {5741, 2378, 27301485, 27301484, 38613925},
    {33461, 13860, 927763921, 927763920, 1312093001LL},
};

static inline i64 mul_q32(i64 a, i64 b) {
    return static_cast<i64>((static_cast<i128>(a) * b) >> SHIFT);
}

static inline void best_coprime(double x, i64 max_den, i64& out_m, i64& out_n) {
    double v = x;
    i64 p0 = 0, p1 = 1;
    i64 q0 = 1, q1 = 0;

    for (int i = 0; i < 20; ++i) {
        i64 a = static_cast<i64>(v);
        double f = v - static_cast<double>(a);
        i64 p = a * p1 + p0;
        i64 q = a * q1 + q0;
        if (q > max_den) break;
        p0 = p1; p1 = p;
        q0 = q1; q1 = q;
        if (f < 1e-15) break;
        v = 1.0 / f;
    }

    out_m = q1;
    out_n = p1;
    i64 g = std::gcd(out_m, out_n);
    if (g > 0) {
        out_m /= g;
        out_n /= g;
    }
}

static inline Cplx twiddle_from_triplet(i64 m, i64 n) {
    i128 m2      = static_cast<i128>(m) * m;
    i128 n2      = static_cast<i128>(n) * n;
    i128 c       = m2 + n2;
    i128 cos_num = m2 - n2;
    i128 sin_num = static_cast<i128>(2) * m * n;

    Cplx w;
    w.re = static_cast<i64>((cos_num << SHIFT) / c);
    w.im = static_cast<i64>((sin_num << SHIFT) / c);
    return w;
}
// src/fft.h - Fixed-Point Q32 & Rational FFT Header with Twiddle Cache (Part 2 of 2)
static inline const std::vector<Cplx>& get_cached_twiddles(int N, bool inverse = false) {
    static std::unordered_map<int, std::vector<Cplx>> cache;
    int key = inverse ? -N : N;
    auto it = cache.find(key);
    if (it != cache.end()) {
        return it->second;
    }

    std::vector<Cplx> W(N / 2);
    const double pi_d = static_cast<double>(PI_NUM) / static_cast<double>(PI_DEN);

    for (int k = 0; k < N / 2; ++k) {
        double theta = 2.0 * pi_d * k / N;
        double t = std::tan(theta * 0.5);

        i64 m = 1, n = 0;
        if (t < 1e-12) {
            m = 1; n = 0;
        } else if (t > 1e12) {
            m = 0; n = 1;
        } else {
            best_coprime(t, 1000000, m, n);
        }

        if (m == 0) {
            W[k] = {0, inverse ? ONE_Q32 : -ONE_Q32};
        } else if (n == 0) {
            W[k] = {ONE_Q32, 0};
        } else {
            W[k] = twiddle_from_triplet(m, n);
            if (!inverse) {
                W[k].im = -W[k].im;
            }
        }
    }

    auto inserted = cache.emplace(key, std::move(W));
    return inserted.first->second;
}

static inline void fft_inplace(std::vector<Cplx>& data, bool inverse = false) {
    int N = static_cast<int>(data.size());
    if (N <= 1) return;
    if ((N & (N - 1)) != 0) {
        throw std::invalid_argument("FFT length N must be a power of 2");
    }

    for (int i = 1, j = 0; i < N; ++i) {
        int bit = N >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(data[i], data[j]);
    }

    const auto& W = get_cached_twiddles(N, inverse);

    for (int len = 2; len <= N; len <<= 1) {
        int half = len >> 1;
        int step = N / len;
        for (int i = 0; i < N; i += len) {
            for (int j = 0; j < half; ++j) {
                Cplx u = data[i + j];
                Cplx v = data[i + j + half];
                Cplx w = W[j * step];

                i64 vr = mul_q32(v.re, w.re) - mul_q32(v.im, w.im);
                i64 vi = mul_q32(v.re, w.im) + mul_q32(v.im, w.re);

                data[i + j].re        = u.re + vr;
                data[i + j].im        = u.im + vi;
                data[i + j + half].re = u.re - vr;
                data[i + j + half].im = u.im - vi;
            }
        }
    }

    if (inverse) {
        for (auto& x : data) {
            x.re = (x.re >= 0) ? (x.re + (N / 2)) / N : (x.re - (N / 2)) / N;
            x.im = (x.im >= 0) ? (x.im + (N / 2)) / N : (x.im - (N / 2)) / N;
        }
    }
}

static inline void forward(const std::vector<i64>& in, std::vector<Cplx>& out) {
    int N = static_cast<int>(in.size());
    out.resize(N);
    for (int i = 0; i < N; ++i) {
        out[i].re = in[i] << SHIFT;
        out[i].im = 0;
    }
    fft_inplace(out, false);
}

static inline void inverse(std::vector<Cplx>& spectrum) {
    fft_inplace(spectrum, true);
}

static inline Rational fourier_b_n_sawtooth(i64 n) {
    return {66204, 103993 * n};
}

static inline Rational fourier_b_n_square(i64 n) {
    if ((n & 1) == 0) return {0, 1};
    return {132408, 103993 * n};
}

} // namespace rfft

#endif // RFFT_H
