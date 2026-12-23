// ============================================================================
// PureCubeImage.cpp - Standalone 48-Bit Kociemba Cube Image Codec (No LZ77)
// Compile: g++ -std=c++20 -O3 -march=native -DNDEBUG src/PureCubeImage.cpp -o purecube.exe
// Run    : purecube.exe your_test_file.bmp
// ============================================================================
//#include "haar_mra.h"
#include "fft.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <fstream>
#include <vector>

namespace purecube {

struct CubeStats {
	uint64_t totalCubes       = 0;
	uint64_t bitplaneCubes    = 0;
	uint64_t directCubes      = 0;
	uint64_t zeroMoveCubes    = 0;
	uint64_t oneMoveCubes     = 0;
	uint64_t twoMoveCubes     = 0;
	uint64_t zeroFacesBefore  = 0;
	uint64_t zeroFacesAfter   = 0;
	uint64_t bitsMoves        = 0;
	uint64_t bitsMask         = 0;
	uint64_t bitsFaces        = 0;
};

// Symmetric Q32 RFFT Spectral Router: runs identically on past decoded pixels
// in both encoder and decoder to select Bit-Plane Mode vs Direct-Face Mode.
struct RfftImageRouter {
	static constexpr int FFT_N = 256;
	bool useBitPlaneMode = false;
	bool allowDepth2Htm  = true;

	void analyzeWindow(const uint8_t* win256, uint32_t channelStride) {
		std::vector<rfft::i64> samples(FFT_N);
		rfft::i64 mean = 0;
		for (int i = 0; i < FFT_N; ++i) mean += win256[i];
		mean /= FFT_N;

		for (int i = 0; i < FFT_N; ++i) {
			samples[i] = static_cast<rfft::i64>(win256[i]) - mean;
		}

		std::vector<rfft::Cplx> spec;
		rfft::forward(samples, spec);

		for (int k = 0; k < FFT_N; ++k) {
			rfft::i64 re = spec[k].re >> 16;
			rfft::i64 im = spec[k].im >> 16;
			spec[k].re = re * re + im * im;
			spec[k].im = 0;
		}

		rfft::inverse(spec);
		rfft::i64 r0 = spec[0].re;
		if (r0 <= 0) {
			useBitPlaneMode = true;
			allowDepth2Htm  = false;
			return;
		}

		uint32_t lag = std::clamp<uint32_t>(channelStride, 1u, 64u);
		rfft::i64 rLag = spec[lag].re;

		// High correlation at pixel stride -> smooth/structured gradient -> Bit-Plane MSB Cube
		useBitPlaneMode = (rLag * 100 > r0 * 35);
		// Moderate-to-high structure -> enable non-commutative Depth-2 HTM search
		allowDepth2Htm  = (rLag * 100 > r0 * 15);
	}
};


struct BitModel {
	uint16_t prob = 2048;

	void update(int bit, int rate = 5) noexcept {
		if (bit == 0) {
			prob = static_cast<uint16_t>(prob + ((4096 - prob) >> rate));
		} else {
			prob = static_cast<uint16_t>(prob - (prob >> rate));
		}
		if (prob < 1)    prob = 1;
		if (prob > 4095) prob = 4095;
	}
};

class RangeEncoder {
public:
	void init() {
		low_    = 0;
		range_  = 0xFFFFFFFFu;
		out_.clear();
		bitAcc_ = nullptr;
	}

	void setMeter(uint64_t* meter) noexcept {
		bitAcc_ = meter;
	}

	uint64_t approxBits() const noexcept {
		uint64_t bytesBits = static_cast<uint64_t>(out_.size()) * 8ull;
		uint32_t r = range_;
		uint64_t frac = 0;
		while (r < 0x80000000u && r > 0u) {
			r <<= 1;
			++frac;
		}
		return bytesBits + frac;
	}

	void putBit(BitModel& model, int bit, int rate = 5) {
		if (bitAcc_) {
			uint64_t b0 = approxBits();
			putBitRaw(model.prob, bit);
			uint64_t b1 = approxBits();
			if (b1 > b0) *bitAcc_ += (b1 - b0);
		} else {
			putBitRaw(model.prob, bit);
		}
		model.update(bit, rate);
	}

	void putRawBit(int bit) {
		putBitRaw(2048u, bit);
	}

	std::vector<uint8_t> finish() {
		for (int i = 0; i < 4; ++i) {
			out_.push_back(static_cast<uint8_t>(low_ >> 24));
			low_ <<= 8;
		}
		return std::move(out_);
	}

private:
	void putBitRaw(uint16_t prob, int bit) {
		uint32_t bound = (range_ >> 12) * prob;
		if (bit == 0) {
			range_ = bound;
		} else {
			low_   += bound;
			range_ -= bound;
		}
		while ((low_ ^ (low_ + range_)) < 0x01000000u || range_ < 0x00010000u) {
			if ((low_ ^ (low_ + range_)) >= 0x01000000u && range_ < 0x00010000u) {
				range_ = (~low_ + 1u) & 0x0000FFFFu;
			}
			out_.push_back(static_cast<uint8_t>(low_ >> 24));
			low_   <<= 8;
			range_ <<= 8;
		}
	}

	uint32_t             low_    = 0;
	uint32_t             range_  = 0xFFFFFFFFu;
	std::vector<uint8_t> out_;
	uint64_t*            bitAcc_ = nullptr;
};

class RangeDecoder {
public:
	void init(const uint8_t* data, size_t len) {
		data_  = data;
		len_   = len;
		pos_   = 0;
		low_   = 0;
		range_ = 0xFFFFFFFFu;
		code_  = 0;
		for (int i = 0; i < 4; ++i) {
			code_ = (code_ << 8) | nextByte();
		}
	}

	int getBit(BitModel& model, int rate = 5) {
		int bit = getBitRaw(model.prob);
		model.update(bit, rate);
		return bit;
	}

	int getRawBit() {
		return getBitRaw(2048u);
	}

private:
	int getBitRaw(uint16_t prob) {
		uint32_t bound = (range_ >> 12) * prob;
		int bit;
		if (code_ < bound) {
			bit    = 0;
			range_ = bound;
		} else {
			bit    = 1;
			low_   += bound;
			range_ -= bound;
			code_  -= bound;
		}
		while ((low_ ^ (low_ + range_)) < 0x01000000u || range_ < 0x00010000u) {
			if ((low_ ^ (low_ + range_)) >= 0x01000000u && range_ < 0x00010000u) {
				range_ = (~low_ + 1u) & 0x0000FFFFu;
			}
			low_   <<= 8;
			range_ <<= 8;
			code_   = (code_ << 8) | nextByte();
		}
		return bit;
	}

	uint8_t nextByte() noexcept {
		return (pos_ < len_) ? data_[pos_++] : 0u;
	}

	const uint8_t* data_  = nullptr;
	size_t         len_   = 0;
	size_t         pos_   = 0;
	uint32_t       low_   = 0;
	uint32_t       range_ = 0xFFFFFFFFu;
	uint32_t       code_  = 0;
};
// ============================================================================
// BLOCK 2 OF 6: 48-BIT KOCIEMBA HTM PERMUTATION ENGINE & DEPTH-2 SEARCH
// ============================================================================
class Cube48Engine {
public:
	using Cube48 = uint64_t;

	struct MoveSpec {
		uint8_t axis;
		int8_t  layer;
		int8_t  turns;
	};

	static constexpr std::array<MoveSpec, 18> HTM_MOVES = {{
		{ 1,  1, -1 }, { 1,  1,  1 }, { 1,  1,  2 }, // 0..2:   U, U', U2
		{ 1, -1,  1 }, { 1, -1, -1 }, { 1, -1,  2 }, // 3..5:   D, D', D2
		{ 0,  1, -1 }, { 0,  1,  1 }, { 0,  1,  2 }, // 6..8:   R, R', R2
		{ 0, -1,  1 }, { 0, -1, -1 }, { 0, -1,  2 }, // 9..11:  L, L', L2
		{ 2,  1, -1 }, { 2,  1,  1 }, { 2,  1,  2 }, // 12..14: F, F', F2
		{ 2, -1,  1 }, { 2, -1, -1 }, { 2, -1,  2 }  // 15..17: B, B', B2
	}};

	static constexpr uint8_t inverseMove(uint8_t m) noexcept {
		uint8_t face = m / 3u;
		uint8_t rem  = m % 3u;
		if (rem == 0) return static_cast<uint8_t>(face * 3u + 1u);
		if (rem == 1) return static_cast<uint8_t>(face * 3u + 0u);
		return m;
	}

	static constexpr std::array<std::array<uint8_t, 48>, 18> buildHtmPermTable() noexcept {
		std::array<std::array<uint8_t, 48>, 18> table{};
		constexpr int8_t normals[6][3] = {
			{ 0,  1,  0}, { 1,  0,  0}, { 0,  0,  1},
			{ 0, -1,  0}, {-1,  0,  0}, { 0,  0, -1}
		};
		constexpr int8_t ring[8][2] = {
			{-1, -1}, { 0, -1}, { 1, -1}, { 1,  0},
			{ 1,  1}, { 0,  1}, {-1,  1}, {-1,  0}
		};

		int8_t sx[48]{}, sy[48]{}, sz[48]{};
		int8_t nx[48]{}, ny[48]{}, nz[48]{};
		for (int f = 0; f < 6; ++f) {
			for (int k = 0; k < 8; ++k) {
				int idx = f * 8 + k;
				nx[idx] = normals[f][0];
				ny[idx] = normals[f][1];
				nz[idx] = normals[f][2];
				int8_t c1 = ring[k][0], c2 = ring[k][1];
				if (nx[idx] != 0)      { sx[idx] = nx[idx]; sy[idx] = c1; sz[idx] = c2; }
				else if (ny[idx] != 0) { sx[idx] = c1; sy[idx] = ny[idx]; sz[idx] = c2; }
				else                   { sx[idx] = c1; sy[idx] = c2; sz[idx] = nz[idx]; }
			}
		}

		auto rot90 = [](uint8_t axis, int8_t dir, int8_t& vx, int8_t& vy, int8_t& vz) noexcept {
			int8_t ox = vx, oy = vy, oz = vz;
			if (axis == 0) {
				if (dir == 1) { vy = -oz; vz =  oy; } else { vy =  oz; vz = -oy; }
			} else if (axis == 1) {
				if (dir == 1) { vx =  oz; vz = -ox; } else { vx = -oz; vz =  ox; }
			} else {
				if (dir == 1) { vx = -oy; vy =  ox; } else { vx =  oy; vy = -ox; }
			}
		};

		for (int m = 0; m < 18; ++m) {
			const auto& spec = HTM_MOVES[m];
			int steps = (spec.turns == 2) ? 2 : 1;
			int8_t dir = (spec.turns == 2) ? 1 : spec.turns;
			for (int i = 0; i < 48; ++i) {
				int8_t tx = sx[i], ty = sy[i], tz = sz[i];
				int8_t tnx = nx[i], tny = ny[i], tnz = nz[i];
				bool inLayer = (spec.axis == 0 && tx == spec.layer) ||
				               (spec.axis == 1 && ty == spec.layer) ||
				               (spec.axis == 2 && tz == spec.layer);
				if (inLayer) {
					for (int s = 0; s < steps; ++s) {
						rot90(spec.axis, dir, tx, ty, tz);
						rot90(spec.axis, dir, tnx, tny, tnz);
					}
				}
				uint8_t dest = static_cast<uint8_t>(i);
				for (int j = 0; j < 48; ++j) {
					if (sx[j] == tx && sy[j] == ty && sz[j] == tz &&
					    nx[j] == tnx && ny[j] == tny && nz[j] == tnz) {
						dest = static_cast<uint8_t>(j);
						break;
					}
				}
				table[m][dest] = static_cast<uint8_t>(i);
			}
		}
		return table;
	}

	static const std::array<std::array<uint8_t, 48>, 18> HTM_PERM;

	static inline Cube48 applyMove(Cube48 state, uint8_t m) noexcept {
		Cube48 out = 0;
		const auto& perm = HTM_PERM[m];
		for (uint8_t dst = 0; dst < 48; ++dst) {
			out |= (((state >> perm[dst]) & 1ULL) << dst);
		}
		return out;
	}

	// Score Cube48: empty faces (0x00) cost ~1 bit, uniform (0xFF) cost ~2 bits,
	// sparse faces cost proportionally to minority bit count.
	static inline int scoreCube(Cube48 state) noexcept {
		int bits = 0;
		for (int f = 0; f < 6; ++f) {
			uint8_t fb = static_cast<uint8_t>((state >> (f * 8)) & 0xFFu);
			if (fb == 0x00u) {
				bits += 1;
			} else if (fb == 0xFFu) {
				bits += 2;
			} else {
				int ones = __builtin_popcount(fb);
				int minority = (ones < 8 - ones) ? ones : (8 - ones);
				bits += 2 + minority * 2;
			}
		}
		return bits;
	}

	struct SearchResult {
		uint8_t len = 0;
		std::array<uint8_t, 2> moves{};
		Cube48  cube = 0;
		int     cost = 0;
	};

	// Adaptive 0-, 1-, and RFFT-gated non-commutative 2-move HTM search
	static SearchResult findBestRotation(Cube48 startCube, bool allowDepth2) noexcept {
		SearchResult best;
		best.len  = 0;
		best.cube = startCube;
		best.cost = scoreCube(startCube);
		if (startCube == 0 || startCube == 0x0000FFFFFFFFFFFFULL) return best;

		for (uint8_t m1 = 0; m1 < 18; ++m1) {
			Cube48 c1 = applyMove(startCube, m1);
			int cost1 = scoreCube(c1) + 4;
			if (cost1 < best.cost) {
				best.cost     = cost1;
				best.cube     = c1;
				best.len      = 1;
				best.moves[0] = m1;
			}

			if (!allowDepth2) continue;

			uint8_t f1 = m1 / 3u;
			for (uint8_t m2 = 0; m2 < 18; ++m2) {
				if ((m2 / 3u) == f1) continue; // skip same-face pairs
				Cube48 c2 = applyMove(c1, m2);
				int cost2 = scoreCube(c2) + 8;
				if (cost2 < best.cost) {
					best.cost     = cost2;
					best.cube     = c2;
					best.len      = 2;
					best.moves[0] = m1;
					best.moves[1] = m2;
				}
			}
		}
		return best;
	}


///

};

inline constexpr std::array<std::array<uint8_t, 48>, 18> Cube48Engine::HTM_PERM =
	Cube48Engine::buildHtmPermTable();
// ============================================================================
// BLOCK 3 OF 6: BMP GEOMETRY PARSER, CHANNEL-ALIGNED PAETH & CONTEXT MODELS
// ============================================================================
struct ImageLayout {
	uint32_t dataOffset    = 0;
	uint32_t channelStride = 3;    // 3 for 24-bit RGB, 4 for RGBA, 1 for grayscale
	uint32_t rowStride     = 3072; // Bytes per scanline (including BMP 4-byte padding)
};

static inline ImageLayout detectImageLayout(const uint8_t* data, size_t len) noexcept {
	ImageLayout layout{};
	layout.dataOffset    = 0;
	layout.channelStride = 0;
	layout.rowStride     = 0;
	// Standard Windows BITMAPFILEHEADER (14B) + BITMAPINFOHEADER (>=40B)
	if (len >= 54 && data[0] == 'B' && data[1] == 'M') {
		uint32_t pixelOffset = 0;
		int32_t  width       = 0;
		uint16_t bpp         = 0;
		std::memcpy(&pixelOffset, data + 10, 4);
		std::memcpy(&width,       data + 18, 4);
		std::memcpy(&bpp,         data + 28, 2);

		if (pixelOffset < len && width > 0 && (bpp == 8 || bpp == 24 || bpp == 32)) {
			layout.dataOffset    = pixelOffset;
			layout.channelStride = static_cast<uint32_t>(bpp / 8);
			// BMP rows are padded to a 4-byte boundary
			layout.rowStride     = ((static_cast<uint32_t>(width) * bpp + 31u) / 32u) * 4u;
			return layout;
		}
	}
	// Fallback for raw headerless binary / PGM / planar grids
	layout.dataOffset    = 0;
	layout.channelStride = 3;
	layout.rowStride     = 3072;
	return layout;
}

// Classic PNG/JPEG-LS Paeth spatial predictor (strictly uses already-decoded pixels)
static inline uint8_t paethPredictor(uint8_t a, uint8_t b, uint8_t c) noexcept {
	int p  = static_cast<int>(a) + static_cast<int>(b) - static_cast<int>(c);
	int pa = std::abs(p - static_cast<int>(a));
	int pb = std::abs(p - static_cast<int>(b));
	int pc = std::abs(p - static_cast<int>(c));
	if (pa <= pb && pa <= pc) return a;
	if (pb <= pc) return b;
	return c;
}

static inline uint8_t predictSpatialByte(
    const uint8_t* buf, size_t pos, const ImageLayout& layout) noexcept
{
	if (pos < layout.dataOffset) {
		return (pos > 0) ? buf[pos - 1] : 0u;
	}
	size_t rel = pos - layout.dataOffset;
	size_t ch  = layout.channelStride;
	size_t row = layout.rowStride;

	bool hasLeft    = (rel >= ch);
	bool hasUp      = (rel >= row);
	bool hasUpLeft  = (rel >= row + ch);

	if (hasLeft && hasUp && hasUpLeft) {
		return paethPredictor(buf[pos - ch], buf[pos - row], buf[pos - row - ch]);
	}
	if (hasLeft) return buf[pos - ch];
	if (hasUp)   return buf[pos - row];
	return 0u;
}

///
struct CubeModels {
	std::vector<BitModel> moveLenModels;  // 4 * 4: move count 0, 1, or 2
	std::vector<BitModel> moveValModels;  // 19 * 32: move index 0..17
	std::vector<BitModel> maskModels;     // 4 * 64 * 64: 6-bit non-zero face mask
	std::vector<BitModel> faceByteModels; // 6 * 64 * 256: face byte tree conditioned on face & mask
	std::vector<BitModel> plane0Models;   // 256 * 256: LSB plane 0 for 8-byte bit-plane mode
	std::vector<BitModel> plane1Models;   // 512 * 256: LSB plane 1 for 8-byte bit-plane mode

	CubeModels()
		: moveLenModels(4 * 4),
		  moveValModels(19 * 32),
		  maskModels(4 * 64 * 64),
		  faceByteModels(6 * 64 * 256),
		  plane0Models(256 * 256),
		  plane1Models(512 * 256) {}
};

///
static inline void encodeTreeBits(RangeEncoder& rc, BitModel* tree, uint32_t val, int numBits) {
	uint32_t ctx = 1;
	for (int b = numBits - 1; b >= 0; --b) {
		int bit = (val >> b) & 1;
		rc.putBit(tree[ctx], bit);
		ctx = (ctx << 1) | bit;
	}
}

static inline uint32_t decodeTreeBits(RangeDecoder& rd, BitModel* tree, int numBits) {
	uint32_t ctx = 1;
	for (int b = numBits - 1; b >= 0; --b) {
		int bit = rd.getBit(tree[ctx]);
		ctx = (ctx << 1) | bit;
	}
	return ctx & ((1u << numBits) - 1u);
}

static inline void encodeFaceByte(RangeEncoder& rc, BitModel* tree, uint8_t val) {
	uint32_t ctx = 1;
	for (int b = 7; b >= 0; --b) {
		int bit = (val >> b) & 1;
		rc.putBit(tree[ctx], bit, 5);
		ctx = (ctx << 1) | bit;
	}
}

static inline uint8_t decodeFaceByte(RangeDecoder& rd, BitModel* tree) {
	uint32_t ctx = 1;
	for (int b = 7; b >= 0; --b) {
		int bit = rd.getBit(tree[ctx], 5);
		ctx = (ctx << 1) | bit;
	}
	return static_cast<uint8_t>(ctx & 0xFFu);
}


// ============================================================================
// BLOCK 4 OF 6: RFFT-ROUTED DUAL-MODE CUBE COMPRESSOR (BIT-PLANE + DIRECT)
// ============================================================================
static std::vector<uint8_t> compressPureCube(
    const uint8_t* data, size_t len, CubeStats& stats)
{
	stats = CubeStats{};
	ImageLayout layout = detectImageLayout(data, len);

	RangeEncoder rc;
	rc.init();

	for (int i = 0; i < 64; ++i) rc.putRawBit((len >> i) & 1);
	for (int i = 0; i < 32; ++i) rc.putRawBit((layout.dataOffset >> i) & 1);
	for (int i = 0; i < 16; ++i) rc.putRawBit((layout.channelStride >> i) & 1);
	for (int i = 0; i < 32; ++i) rc.putRawBit((layout.rowStride >> i) & 1);

	CubeModels models;
	RfftImageRouter router;
//	mra::HaarMraRouter router;
	uint8_t prevMoveLen = 0;
	uint8_t prevMask    = 0x3Fu;
	uint8_t prevPlane0  = 0;
	uint8_t prevPlane1  = 0;
	size_t  nextRfftPos = 256;

	size_t pos = 0;
	while (pos < len) {
		while (pos >= nextRfftPos) {
			router.analyzeWindow(data + nextRfftPos - 256, layout.channelStride);
			nextRfftPos += 256;
		}

		bool bitplaneMode = router.useBitPlaneMode && (pos + 8 <= len);
		Cube48Engine::Cube48 rawCube = 0;
		uint8_t planes[8]{};

		if (bitplaneMode) {
			// Mode A (Smooth/Periodic): ZigZag-encode signed spatial deltas so both
			// +1 and -1 map to small unsigned values (0x02, 0x01), zeroing MSB planes!
			for (size_t b = 0; b < 8; ++b) {
				uint8_t pred = predictSpatialByte(data, pos + b, layout);
				int8_t  sres = static_cast<int8_t>(data[pos + b] - pred);
				uint8_t zz   = static_cast<uint8_t>((static_cast<uint8_t>(sres) << 1) ^ (sres >> 7));
				for (int p = 0; p < 8; ++p) {
					planes[p] |= static_cast<uint8_t>(((zz >> p) & 1u) << b);
				}
			}

			for (int f = 0; f < 6; ++f) {
				rawCube |= (static_cast<uint64_t>(planes[f + 2]) << (f * 8));
			}
			stats.bitplaneCubes += 1;
		} else {
			// Mode B (High-Frequency Edges/Noise): 6 bytes directly onto Faces 0..5
			size_t chunk = std::min<size_t>(6, len - pos);
			for (size_t f = 0; f < chunk; ++f) {
				uint8_t pred = predictSpatialByte(data, pos + f, layout);
				uint8_t res  = static_cast<uint8_t>(data[pos + f] - pred);
				rawCube |= (static_cast<uint64_t>(res) << (f * 8));
			}
			stats.directCubes += 1;
		}

		int zerosBefore = 0;
		for (int f = 0; f < 6; ++f) {
			if (((rawCube >> (f * 8)) & 0xFFu) == 0) ++zerosBefore;
		}
		stats.zeroFacesBefore += static_cast<uint64_t>(zerosBefore);

		auto best = Cube48Engine::findBestRotation(rawCube, router.allowDepth2Htm);

		stats.totalCubes += 1;
		if (best.len == 0) stats.zeroMoveCubes += 1;
		else if (best.len == 1) stats.oneMoveCubes += 1;
		else stats.twoMoveCubes += 1;

		uint8_t faceMask = 0;
		int zerosAfter = 0;
		for (uint8_t f = 0; f < 6; ++f) {
			uint8_t fb = static_cast<uint8_t>((best.cube >> (f * 8)) & 0xFFu);
			if (fb != 0) faceMask |= static_cast<uint8_t>(1u << f);
			else ++zerosAfter;
		}
		stats.zeroFacesAfter += static_cast<uint64_t>(zerosAfter);

		rc.setMeter(&stats.bitsMoves);
		encodeTreeBits(rc, &models.moveLenModels[(prevMoveLen & 0x03u) * 4u], best.len, 2);
		uint8_t lastM = 18;
		for (uint8_t step = 0; step < best.len; ++step) {
			encodeTreeBits(rc, &models.moveValModels[static_cast<size_t>(lastM) * 32u], best.moves[step], 5);
			lastM = best.moves[step];
		}

		rc.setMeter(&stats.bitsMask);
		size_t maskCtx = (static_cast<size_t>(best.len & 0x03u) * 64u + (prevMask & 0x3Fu)) * 64u;
		encodeTreeBits(rc, &models.maskModels[maskCtx], faceMask, 6);

		rc.setMeter(&stats.bitsFaces);
		if (bitplaneMode) {
			encodeFaceByte(rc, &models.plane0Models[static_cast<size_t>(prevPlane0) * 256u], planes[0]);
			size_t p1Ctx = ((static_cast<size_t>(planes[0] != 0 ? 1u : 0u) << 8) | prevPlane1) * 256u;
			encodeFaceByte(rc, &models.plane1Models[p1Ctx], planes[1]);
			prevPlane0 = planes[0];
			prevPlane1 = planes[1];
		}

		for (uint8_t f = 0; f < 6; ++f) {
			if ((faceMask & (1u << f)) != 0) {
				uint8_t fb = static_cast<uint8_t>((best.cube >> (f * 8)) & 0xFFu);
				size_t fCtx = (static_cast<size_t>(f) * 64u + (faceMask & 0x3Fu)) * 256u;
				encodeFaceByte(rc, &models.faceByteModels[fCtx], fb);
			}
		}

		rc.setMeter(nullptr);
		prevMoveLen = best.len;
		prevMask    = faceMask;
		pos        += bitplaneMode ? 8 : std::min<size_t>(6, len - pos);
	}

	return rc.finish();
}

// ============================================================================
// BLOCK 5 OF 6: BIT-EXACT LOSSLESS RFFT-ROUTED CUBE DECOMPRESSOR
// ============================================================================
static std::vector<uint8_t> decompressPureCube(const uint8_t* comp, size_t compLen) {
	RangeDecoder rd;
	rd.init(comp, compLen);

	size_t origLen = 0;
	for (int i = 0; i < 64; ++i) {
		origLen |= (static_cast<size_t>(rd.getRawBit()) << i);
	}

	ImageLayout layout{};
	layout.dataOffset    = 0;
	layout.channelStride = 0;
	layout.rowStride     = 0;
	for (int i = 0; i < 32; ++i) {
		layout.dataOffset |= (static_cast<uint32_t>(rd.getRawBit()) << i);
	}
	for (int i = 0; i < 16; ++i) {
		layout.channelStride |= (static_cast<uint32_t>(rd.getRawBit()) << i);
	}
	for (int i = 0; i < 32; ++i) {
		layout.rowStride |= (static_cast<uint32_t>(rd.getRawBit()) << i);
	}

	std::vector<uint8_t> out;
	out.reserve(origLen);

	CubeModels models;
	RfftImageRouter router;
	uint8_t prevMoveLen = 0;
	uint8_t prevMask    = 0x3Fu;
	uint8_t prevPlane0  = 0;
	uint8_t prevPlane1  = 0;
	size_t  nextRfftPos = 256;

	while (out.size() < origLen) {
		size_t pos = out.size();

		while (pos >= nextRfftPos) {
			router.analyzeWindow(out.data() + nextRfftPos - 256, layout.channelStride);
			nextRfftPos += 256;
		}

		bool bitplaneMode = router.useBitPlaneMode && (pos + 8 <= origLen);

		uint8_t moveLen = static_cast<uint8_t>(
			decodeTreeBits(rd, &models.moveLenModels[(prevMoveLen & 0x03u) * 4u], 2));

		std::array<uint8_t, 2> moves{};
		uint8_t lastM = 18;
		for (uint8_t step = 0; step < moveLen; ++step) {
			moves[step] = static_cast<uint8_t>(
				decodeTreeBits(rd, &models.moveValModels[static_cast<size_t>(lastM) * 32u], 5));
			lastM = moves[step];
		}

		size_t maskCtx = (static_cast<size_t>(moveLen & 0x03u) * 64u + (prevMask & 0x3Fu)) * 64u;
		uint8_t faceMask = static_cast<uint8_t>(
			decodeTreeBits(rd, &models.maskModels[maskCtx], 6));

		uint8_t planes[8]{};
		if (bitplaneMode) {
			planes[0] = decodeFaceByte(rd, &models.plane0Models[static_cast<size_t>(prevPlane0) * 256u]);
			size_t p1Ctx = ((static_cast<size_t>(planes[0] != 0 ? 1u : 0u) << 8) | prevPlane1) * 256u;
			planes[1] = decodeFaceByte(rd, &models.plane1Models[p1Ctx]);
			prevPlane0 = planes[0];
			prevPlane1 = planes[1];
		}

		Cube48Engine::Cube48 permutedCube = 0;
		for (uint8_t f = 0; f < 6; ++f) {
			if ((faceMask & (1u << f)) != 0) {
				size_t fCtx = (static_cast<size_t>(f) * 64u + (faceMask & 0x3Fu)) * 256u;
				uint8_t fb = decodeFaceByte(rd, &models.faceByteModels[fCtx]);
				permutedCube |= (static_cast<uint64_t>(fb) << (f * 8));
			}
		}

		Cube48Engine::Cube48 rawCube = permutedCube;
		for (int step = static_cast<int>(moveLen) - 1; step >= 0; --step) {
			rawCube = Cube48Engine::applyMove(rawCube, Cube48Engine::inverseMove(moves[step]));
		}

		if (bitplaneMode) {
			for (int f = 0; f < 6; ++f) {
				planes[f + 2] = static_cast<uint8_t>((rawCube >> (f * 8)) & 0xFFu);
			}
			for (size_t b = 0; b < 8; ++b) {
				uint8_t zz = 0;
				for (int p = 0; p < 8; ++p) {
					zz |= static_cast<uint8_t>(((planes[p] >> b) & 1u) << p);
				}
				uint8_t res  = static_cast<uint8_t>((zz >> 1) ^ -static_cast<int8_t>(zz & 1u));
				uint8_t pred = predictSpatialByte(out.data(), pos + b, layout);
				out.push_back(static_cast<uint8_t>(res + pred));
			}
		} else {

			size_t chunk = std::min<size_t>(6, origLen - pos);
			for (size_t f = 0; f < chunk; ++f) {
				uint8_t res  = static_cast<uint8_t>((rawCube >> (f * 8)) & 0xFFu);
				uint8_t pred = predictSpatialByte(out.data(), pos + f, layout);
				out.push_back(static_cast<uint8_t>(res + pred));
			}
		}

		prevMoveLen = moveLen;
		prevMask    = faceMask;
	}

	return out;
}

///

} // namespace purecube
// ============================================================================
// BLOCK 6 OF 6: STANDALONE PURE CUBE BENCHMARK HARNESS
// ============================================================================
int main(int argc, char** argv) {
	const char* path = "your_test_file.bmp";
	if (argc >= 3 && std::strcmp(argv[1], "bench") == 0) path = argv[2];
	else if (argc >= 2) path = argv[1];

	std::ifstream ifs(path, std::ios::binary | std::ios::ate);
	if (!ifs) {
		std::printf("Error: Cannot open input file '%s'\n", path);
		std::fflush(stdout);
		return 1;
	}

	const size_t rawSize = static_cast<size_t>(ifs.tellg());
	ifs.seekg(0, std::ios::beg);
	std::vector<uint8_t> rawData(rawSize);
	ifs.read(reinterpret_cast<char*>(rawData.data()), static_cast<std::streamsize>(rawSize));

	try {
		purecube::CubeStats stats{};

		auto t0 = std::chrono::steady_clock::now();
		std::vector<uint8_t> compressed = purecube::compressPureCube(
			rawData.data(), rawSize, stats);
		auto t1 = std::chrono::steady_clock::now();

		std::vector<uint8_t> restored = purecube::decompressPureCube(
			compressed.data(), compressed.size());
		auto t2 = std::chrono::steady_clock::now();

		const bool exactMatch = (restored.size() == rawData.size()) &&
		                        (rawSize == 0 || std::memcmp(restored.data(), rawData.data(), rawSize) == 0);

		const double encSec = std::chrono::duration<double>(t1 - t0).count();
		const double decSec = std::chrono::duration<double>(t2 - t1).count();
		const double bpb    = (rawSize > 0) ? (static_cast<double>(compressed.size()) * 8.0) / static_cast<double>(rawSize) : 0.0;
		const double avgZ0  = (stats.totalCubes > 0) ? static_cast<double>(stats.zeroFacesBefore) / stats.totalCubes : 0.0;
		const double avgZ1  = (stats.totalCubes > 0) ? static_cast<double>(stats.zeroFacesAfter) / stats.totalCubes : 0.0;

		std::printf("======================================================================\n");
		std::printf("  PURE 48-BIT KOCIEMBA CUBE IMAGE BENCHMARK (ZERO LZ77)\n");
		std::printf("======================================================================\n");
		std::printf("  Input File         : %s\n", path);
		std::printf("  Raw Size           : %zu bytes\n", rawSize);
		std::printf("  Compressed Size    : %zu bytes\n", compressed.size());
		std::printf("  Compression        : %.4f bpb (%.2fx ratio)\n", bpb, compressed.empty() ? 0.0 : static_cast<double>(rawSize) / compressed.size());
		std::printf("  Total 48-Bit Cubes : %llu (BitPlane-8B: %llu | Direct-6B: %llu)\n",
		            static_cast<unsigned long long>(stats.totalCubes),
		            static_cast<unsigned long long>(stats.bitplaneCubes),
		            static_cast<unsigned long long>(stats.directCubes));
		std::printf("  Kociemba HTM Moves : 0-move: %llu | 1-move: %llu | 2-move: %llu\n",
		            static_cast<unsigned long long>(stats.zeroMoveCubes),
		            static_cast<unsigned long long>(stats.oneMoveCubes),
		            static_cast<unsigned long long>(stats.twoMoveCubes));

		std::printf("  Zero-Faces / Cube  : %.3f before -> %.3f after Kociemba HTM\n", avgZ0, avgZ1);
		std::printf("  --------------------------------------------------------------------\n");
		std::printf("  BIT BUDGET BREAKDOWN:\n");
		std::printf("    HTM Move Stream  : %9llu bytes (%.4f bpb)\n",
		            static_cast<unsigned long long>(stats.bitsMoves / 8),
		            rawSize > 0 ? static_cast<double>(stats.bitsMoves) / rawSize : 0.0);
		std::printf("    6-Bit Face Masks : %9llu bytes (%.4f bpb)\n",
		            static_cast<unsigned long long>(stats.bitsMask / 8),
		            rawSize > 0 ? static_cast<double>(stats.bitsMask) / rawSize : 0.0);
		std::printf("    Active Face Data : %9llu bytes (%.4f bpb)\n",
		            static_cast<unsigned long long>(stats.bitsFaces / 8),
		            rawSize > 0 ? static_cast<double>(stats.bitsFaces) / rawSize : 0.0);
		std::printf("  --------------------------------------------------------------------\n");
		std::printf("  Throughput         : Encode %.2f KB/s | Decode %.2f KB/s\n",
		            encSec > 0.0 ? (rawSize / 1024.0) / encSec : 0.0,
		            decSec > 0.0 ? (rawSize / 1024.0) / decSec : 0.0);
		std::printf("  Lossless Check     : %s\n", exactMatch ? "PASS (100% Bit-Exact)" : "FAIL");
		std::printf("======================================================================\n");
		std::fflush(stdout);

		return exactMatch ? 0 : 1;
	} catch (const std::exception& ex) {
		std::printf("Runtime Exception: %s\n", ex.what());
		std::fflush(stdout);
		return 1;
	}
}
