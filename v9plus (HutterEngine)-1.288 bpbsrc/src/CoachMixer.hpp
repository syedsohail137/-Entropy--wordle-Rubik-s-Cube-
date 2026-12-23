// ============================================================================
// BLOCK 1 OF 6: LOGIT BLENDING & POWER-OF-2 RESIDUAL-DAMPED APM (v9 AVX2)
// ============================================================================
#pragma once

#include "CoreTypes.hpp"
#include "ParserFSM.hpp"
#include <vector>
#include <array>
#include <cstdint>
#include <cmath>
#include <algorithm>

#if defined(__AVX2__)
#include <immintrin.h>
#endif

namespace v9plus {

inline uint16_t logitBlend(uint16_t pA, uint16_t pB, uint32_t weightB_outOf128) noexcept {
	const int lA = stretch(pA);
	const int lB = stretch(pB);
	const int wB = static_cast<int>(std::min<uint32_t>(weightB_outOf128, 128u));
	const int blended = ((128 - wB) * lA + wB * lB + 64) >> 7;
	return squash(blended);
}

// ============================================================================
// RESIDUAL-DAMPED ADAPTIVE PROBABILITY MAP (Power-of-2 Bitmask Indexed)
// ============================================================================
class ResidualDampedAPM {
public:
	explicit ResidualDampedAPM(size_t numContexts = 4096) {
		size_t pow2 = 1;
		while (pow2 < numContexts) pow2 <<= 1;
		numCtx_  = pow2;
		ctxMask_ = static_cast<uint32_t>(pow2 - 1);
		table_.assign(numCtx_ * 33, PROB_HALF);
		reset();
	}

	void reset() noexcept {
		for (size_t c = 0; numCtx_ > c; ++c) {
			for (int bin = 0; 32 >= bin; ++bin) {
				uint16_t p = static_cast<uint16_t>((bin * 4096) / 32);
				table_[c * 33 + static_cast<size_t>(bin)] = clampProb(static_cast<int>(p));
			}
		}
		lastIdx0_ = 0;
		lastIdx1_ = 0;
		lastFrac_ = 0;
	}

	uint16_t predict(uint16_t baseProb, uint32_t ctx) noexcept {
		const size_t   c       = static_cast<size_t>(ctx & ctxMask_);
		const int      lg      = stretch(baseProb);
		const int      shifted = lg + 2048;
		const size_t   bin     = static_cast<size_t>(shifted >> 7);
		const uint32_t frac    = static_cast<uint32_t>(shifted & 127);
		lastIdx0_ = c * 33 + bin;
		lastIdx1_ = lastIdx0_ + 1;
		lastFrac_ = frac;
		const uint32_t p0     = table_[lastIdx0_];
		const uint32_t p1     = table_[lastIdx1_];
		const uint32_t interp = ((128u - frac) * p0 + frac * p1 + 64u) >> 7;
		return clampProb(static_cast<int>(interp));
	}

//
	void update(int bit, uint8_t shift = 4) noexcept {
		const int target = ((bit & 1) != 0) ? static_cast<int>(PROB_MAX) : static_cast<int>(PROB_MIN);
		const int p0 = static_cast<int>(table_[lastIdx0_]);
		const int p1 = static_cast<int>(table_[lastIdx1_]);

		const int w1 = static_cast<int>(lastFrac_);
		const int w0 = 128 - w1;
		const int d0 = (((target - p0) * w0) + 64) >> (shift + 7);
		const int d1 = (((target - p1) * w1) + 64) >> (shift + 7);

		table_[lastIdx0_] = clampProb(p0 + d0);
		table_[lastIdx1_] = clampProb(p1 + d1);
	}

//
private:
	size_t                numCtx_   = 4096;
	uint32_t              ctxMask_  = 4095;
	std::vector<uint16_t> table_;
	size_t                lastIdx0_ = 0;
	size_t                lastIdx1_ = 0;
	uint32_t              lastFrac_ = 0;
};

// ============================================================================
// BLOCK 2 OF 6: 2-TIER HIERARCHICAL OCTAL WORD-ONSET SIMPLEX APM (B0_SENTENCE_GRAM)
// ============================================================================

//
class QuatSimplexAPM {
public:
	explicit QuatSimplexAPM(uint8_t indexBits = 17)
		: numBuckets_(1u << indexBits),
		  mask_((1u << indexBits) - 1u),
		  counts_(1u << indexBits),
		  posFallbackCounts_(8192u)
	{
		reset();
	}

	void reset() noexcept {
		for (auto& c : counts_) {
			c.fill(1);
		}
		for (auto& c : posFallbackCounts_) {
			c.fill(1);
		}
		lastBucket_    = 0;
		lastPosBucket_ = 0;
		prefixBits_    = 0;
	}

	uint16_t refine(uint16_t baseProb, const ContextSnapshot& snap) noexcept {
		if (snap.bitIdx == 0) {
			const uint32_t gramFlags =
			    (snap.sentenceStart      ? 1u  : 0u) |
			    (snap.prevWordInPage     ? 2u  : 0u) |
			    (snap.atDelimiter        ? 4u  : 0u) |
			    (snap.clauseHasVerb      ? 8u  : 0u) |
			    (snap.subjectIsPlural    ? 16u : 0u) |
			    (snap.inProperNounPhrase ? 32u : 0u);

			const uint32_t posSig =
			    (static_cast<uint32_t>(snap.prevDelimiter)  << 24) |
			    (static_cast<uint32_t>(snap.prevCategory)   << 21) |
			    (gramFlags                                  << 15) |
			    (static_cast<uint32_t>(snap.markupLeadMask) << 10) |
			    ((static_cast<uint32_t>(snap.prevPos) & 31u) << 5) |
			    (static_cast<uint32_t>(snap.prev2Category)  << 2)  |
			    (snap.b1 >> 6);
			lastPosBucket_ = mix32(posSig) & 8191u;
			lastBucket_    = mix32(posSig ^ snap.prevWordHash) & mask_;

			prefixBits_    = 0;
		}

		const auto& cA = counts_[lastBucket_];
		const auto& cB = posFallbackCounts_[lastPosBucket_];
		const size_t span = 16u >> snap.bitIdx;
		const size_t base0 = static_cast<size_t>(prefixBits_) << (5u - snap.bitIdx);
		const size_t base1 = base0 + span;

		uint32_t w0A = 0, w1A = 0;
		uint32_t w0B = 0, w1B = 0;
		for (size_t i = 0; i < span; ++i) {
			w0A += cA[base0 + i];
			w1A += cA[base1 + i];
			w0B += cB[base0 + i];
			w1B += cB[base1 + i];
		}

		const uint32_t w0 = w0A * 3u + w0B;
		const uint32_t w1 = w1A * 3u + w1B;
		const uint16_t simProb  = clampProb(static_cast<int>((w1 * 4096u) / (w0 + w1)));
		const uint32_t totalObs = w0A + w1A + ((w0B + w1B) >> 2);
		const uint32_t wSim     = (totalObs >= 48u) ? 48u : totalObs;
		return logitBlend(baseProb, simProb, wSim);
	}

	void update(int bit, uint8_t bitIdx) noexcept {
		prefixBits_ = static_cast<uint8_t>((prefixBits_ << 1) | (bit & 1));
		if (4u > bitIdx) return;
		const size_t sym = static_cast<size_t>(prefixBits_ & 31u);
		auto& cA = counts_[lastBucket_];
		if (240u > cA[sym]) {
			cA[sym] = static_cast<uint8_t>(cA[sym] + 3u);
		} else {
			for (size_t i = 0; 32u > i; ++i) {
				cA[i] = static_cast<uint8_t>((cA[i] >> 1) + 1u);
			}
		}
		auto& cB = posFallbackCounts_[lastPosBucket_];
		if (240u > cB[sym]) {
			cB[sym] = static_cast<uint8_t>(cB[sym] + 2u);
		} else {
			for (size_t i = 0; 32u > i; ++i) {
				cB[i] = static_cast<uint8_t>((cB[i] >> 1) + 1u);
			}
		}
	}

private:
	size_t   numBuckets_;
	uint32_t mask_;
	std::vector<std::array<uint8_t, 32>> counts_;
	std::vector<std::array<uint8_t, 32>> posFallbackCounts_;
	uint32_t lastBucket_    = 0;
	uint32_t lastPosBucket_ = 0;
	uint8_t  prefixBits_    = 0;
};




//


// ============================================================================
// BLOCK 3 OF 6: AVX2 SIMD 6-CONTEXT ORTHOGONAL LOGIT MIXER (33 Specialists)
// ============================================================================
class DynamicLogitMixer {
public:
	static constexpr size_t NUM_TABLES = 6;
	static constexpr size_t STRIDE     = 40; // Multiple of 8 floats (32B AVX2 vector width)
	DynamicLogitMixer() {
		constexpr std::array<uint32_t, NUM_TABLES> sizes = {{ 2048, 4096, 4096, 2048, 4096, 2048 }};
		for (size_t t = 0; NUM_TABLES > t; ++t) {
			tableSizes_[t] = sizes[t];
			tableMasks_[t] = sizes[t] - 1u;
			weights_[t].assign(sizes[t] * STRIDE, 0.0f);
			rowVisits_[t].assign(sizes[t], 0u);
		}
		reset();
	}
	void reset() noexcept {
		for (size_t t = 0; NUM_TABLES > t; ++t) {
			std::fill(weights_[t].begin(), weights_[t].end(), 0.0f);
			std::fill(rowVisits_[t].begin(), rowVisits_[t].end(), 0u);
			const float initW = 1.0f / static_cast<float>(NUM_EXPERTS);
			for (size_t r = 0; tableSizes_[t] > r; ++r) {
				float* row = &weights_[t][r * STRIDE];
				for (size_t e = 0; NUM_EXPERTS > e; ++e) {
					row[e] = initW;
				}
			}
		}
		logitsF_.fill(0.0f);
		byteKeys_.fill(0u);
		lastIndices_.fill(0u);
		lastRowPtrs_.fill(nullptr);
		lastMixedProb_ = PROB_HALF;
	}
	void prepareByte(const ContextSnapshot& snap) noexcept {
		const uint32_t bkt = static_cast<uint32_t>(snap.activeBucket);
		// 4-bit sub-mode separating Escape, XML, Entity, WikiLinkPipe, WikiMarkup, UTF-8, ISO-8601, Delimiter & SentenceStart
		uint32_t subMode = 0u;
		if (snap.inEscapeSeq)            subMode = 1u;
		else if (snap.inXmlTag)          subMode = 2u;
		else if (snap.inXmlEntity)       subMode = 3u;
		else if (snap.inWikiLinkPipe)    subMode = 4u;
		else if (snap.inWikiMarkup)      subMode = 5u;
		else if (snap.utf8Remaining > 0) subMode = 6u + (snap.utf8Remaining & 3u);
		else if (snap.isoState >= 4u)    subMode = 10u;
		else if (snap.atDelimiter)       subMode = 11u;
		else if (snap.sentenceStart)     subMode = 12u;

		byteKeys_[0] = (bkt << 12) | (subMode << 8);
		byteKeys_[1] = (bkt << 11) | (subMode << 14) | (static_cast<uint32_t>(snap.prevCategory) << 18);
		byteKeys_[2] = (static_cast<uint32_t>(snap.b1) << 11) | (subMode << 19);
		byteKeys_[3] = (subMode << 18) |
		               (static_cast<uint32_t>(snap.infoboxValType)         << 15) |
		               ((static_cast<uint32_t>(snap.prevPos) & 31u) << 10) |
		               (static_cast<uint32_t>(snap.clauseHasVerb ? 1u : 0u)<< 9)  |
		               (static_cast<uint32_t>(snap.subjectIsPlural ? 1u:0u)<< 8)  |
		               (static_cast<uint32_t>(snap.wordShape)              << 5);
		byteKeys_[4] = (subMode << 24) | (static_cast<uint32_t>(snap.b2) << 16) | (static_cast<uint32_t>(snap.b1) << 8);
		byteKeys_[5] = (subMode << 22) |
		               (static_cast<uint32_t>(snap.prevDelimiter)             << 14) |
		               ((static_cast<uint32_t>(snap.prevPos) & 31u) << 9) |
		               (static_cast<uint32_t>(snap.clauseHasVerb ? 1u : 0u)   << 8)  |
		               (static_cast<uint32_t>(snap.subjectIsPlural ? 1u : 0u) << 7)  |
		               (static_cast<uint32_t>(snap.inProperNounPhrase ? 1u:0u)<< 6)  |
		               (static_cast<uint32_t>(snap.prevWordInPage ? 1u : 0u)  << 5)  | bkt;
	}
	uint16_t mix(const ExpertLogitArray& logits, const ContextSnapshot& snap) noexcept {
		constexpr float INV_SCALE = 1.0f / static_cast<float>(LOGIT_SCALE);
		for (size_t e = 0; NUM_EXPERTS > e; ++e) {
			logitsF_[e] = static_cast<float>(logits[e]) * INV_SCALE;
		}
		// Lanes 33..39 remain 0.0f so 5x8=40-lane AVX2 dot products are exact

		const uint32_t bIdx   = snap.bitIdx;
		const uint32_t pByt   = snap.partialByte;
		const uint32_t bitSuf = (bIdx << 8) | pByt;
		const std::array<uint32_t, NUM_TABLES> indices = {{
				mix32(byteKeys_[0] | bitSuf) & tableMasks_[0],
				mix32(byteKeys_[1] | bitSuf) & tableMasks_[1],
				mix32(byteKeys_[2] | bitSuf) & tableMasks_[2],
				mix32(byteKeys_[3] | (bIdx << 4) | (pByt >> 4)) & tableMasks_[3],
				mix32(byteKeys_[4] | bIdx) & tableMasks_[4],
				mix32(byteKeys_[5] | pByt) & tableMasks_[5]
			}
		};

		float totalLogit = 0.0f;
#if defined(__AVX2__)
		const __m256 vL0 = _mm256_load_ps(&logitsF_[0]);
		const __m256 vL1 = _mm256_load_ps(&logitsF_[8]);
		const __m256 vL2 = _mm256_load_ps(&logitsF_[16]);
		const __m256 vL3 = _mm256_load_ps(&logitsF_[24]);
		const __m256 vL4 = _mm256_load_ps(&logitsF_[32]);
		__m256 vAcc = _mm256_setzero_ps();

		for (size_t t = 0; NUM_TABLES > t; ++t) {
			lastIndices_[t] = indices[t];
			float* __restrict row = &weights_[t][indices[t] * STRIDE];
			lastRowPtrs_[t] = row;

			vAcc = _mm256_add_ps(vAcc, _mm256_mul_ps(_mm256_loadu_ps(row + 0),  vL0));
			vAcc = _mm256_add_ps(vAcc, _mm256_mul_ps(_mm256_loadu_ps(row + 8),  vL1));
			vAcc = _mm256_add_ps(vAcc, _mm256_mul_ps(_mm256_loadu_ps(row + 16), vL2));
			vAcc = _mm256_add_ps(vAcc, _mm256_mul_ps(_mm256_loadu_ps(row + 24), vL3));
			vAcc = _mm256_add_ps(vAcc, _mm256_mul_ps(_mm256_loadu_ps(row + 32), vL4));
		}
		__m128 vLo  = _mm256_castps256_ps128(vAcc);
		__m128 vHi  = _mm256_extractf128_ps(vAcc, 1);
		__m128 vSum = _mm_add_ps(vLo, vHi);
		vSum = _mm_hadd_ps(vSum, vSum);
		vSum = _mm_hadd_ps(vSum, vSum);
		totalLogit = _mm_cvtss_f32(vSum);
#else
		for (size_t t = 0; NUM_TABLES > t; ++t) {
			lastIndices_[t] = indices[t];
			const float* __restrict row = &weights_[t][indices[t] * STRIDE];
			lastRowPtrs_[t] = const_cast<float*>(row);
			float sum = 0.0f;
			for (size_t e = 0; NUM_EXPERTS > e; ++e) {
				sum += row[e] * logitsF_[e];
			}
			totalLogit += sum;
		}
#endif
		const float scaled = totalLogit * static_cast<float>(LOGIT_SCALE);
		const int   lgInt  = static_cast<int>(scaled + (scaled >= 0.0f ? 0.5f : -0.5f));
		lastMixedProb_ = squash(lgInt);
		return lastMixedProb_;
	}
//

	void update(int bit, uint8_t lrInt) noexcept {
		const float target = ((bit & 1) != 0) ? 1.0f : 0.0f;
		const float pred   = static_cast<float>(lastMixedProb_) * (1.0f / 4096.0f);
		const float err    = target - pred;
		const float baseLr = static_cast<float>(lrInt);

#if defined(__AVX2__)
		const __m256 vL0  = _mm256_load_ps(&logitsF_[0]);
		const __m256 vL1  = _mm256_load_ps(&logitsF_[8]);
		const __m256 vL2  = _mm256_load_ps(&logitsF_[16]);
		const __m256 vL3  = _mm256_load_ps(&logitsF_[24]);
		const __m256 vL4  = _mm256_load_ps(&logitsF_[32]);
		const __m256 vMin = _mm256_set1_ps(-0.25f);
		const __m256 vMax = _mm256_set1_ps(1.35f);

		for (size_t t = 0; NUM_TABLES > t; ++t) {
			float* __restrict row = lastRowPtrs_[t];
			if (!row) continue;
			uint8_t& vis = rowVisits_[t][lastIndices_[t]];
			const float scale = (64u > vis)
			                    ? (0.00055f - static_cast<float>(vis) * ((0.00055f - 0.00018f) / 64.0f))
			                    : 0.00018f;
			if (255u > vis) ++vis;
			const __m256 vStep = _mm256_set1_ps((baseLr * scale) * err);

			__m256 w0 = _mm256_add_ps(_mm256_loadu_ps(row + 0),  _mm256_mul_ps(vStep, vL0));
			__m256 w1 = _mm256_add_ps(_mm256_loadu_ps(row + 8),  _mm256_mul_ps(vStep, vL1));
			__m256 w2 = _mm256_add_ps(_mm256_loadu_ps(row + 16), _mm256_mul_ps(vStep, vL2));
			__m256 w3 = _mm256_add_ps(_mm256_loadu_ps(row + 24), _mm256_mul_ps(vStep, vL3));
			__m256 w4 = _mm256_add_ps(_mm256_loadu_ps(row + 32), _mm256_mul_ps(vStep, vL4));

			_mm256_storeu_ps(row + 0,  _mm256_min_ps(_mm256_max_ps(w0, vMin), vMax));
			_mm256_storeu_ps(row + 8,  _mm256_min_ps(_mm256_max_ps(w1, vMin), vMax));
			_mm256_storeu_ps(row + 16, _mm256_min_ps(_mm256_max_ps(w2, vMin), vMax));
			_mm256_storeu_ps(row + 24, _mm256_min_ps(_mm256_max_ps(w3, vMin), vMax));
			_mm256_storeu_ps(row + 32, _mm256_min_ps(_mm256_max_ps(w4, vMin), vMax));
		}
#else
		for (size_t t = 0; NUM_TABLES > t; ++t) {
			float* __restrict row = lastRowPtrs_[t];
			if (!row) continue;
			uint8_t& vis = rowVisits_[t][lastIndices_[t]];
			const float scale = (64u > vis)
			                    ? (0.00055f - static_cast<float>(vis) * ((0.00055f - 0.00018f) / 64.0f))
			                    : 0.00018f;
			if (255u > vis) ++vis;
			const float step = (baseLr * scale) * err;
			for (size_t e = 0; NUM_EXPERTS > e; ++e) {
				float w = row[e] + step * logitsF_[e];
				if (-0.25f > w)     w = -0.25f;
				else if (w > 1.35f) w = 1.35f;
				row[e] = w;
			}
		}
#endif
	}




	
	//
	const std::array<float, STRIDE>& normalizedLogits() const noexcept {
		return logitsF_;
	}
private:
	std::array<uint32_t, NUM_TABLES>   tableSizes_{};
	std::array<uint32_t, NUM_TABLES>   tableMasks_{};
	std::array<uint32_t, NUM_TABLES>   byteKeys_{};
	std::array<uint32_t, NUM_TABLES>   lastIndices_{};
	std::array<std::vector<float>, NUM_TABLES>   weights_{};
	std::array<std::vector<uint8_t>, NUM_TABLES> rowVisits_{};
	std::array<float*, NUM_TABLES>     lastRowPtrs_{};
	alignas(32) std::array<float, STRIDE> logitsF_{};
	uint16_t                           lastMixedProb_ = PROB_HALF;
};

// ============================================================================
// BLOCK 4 OF 6: STAGE 2 v9 2-SQUAD SEMI-FINAL ARBITER (Words vs. Sentences)
// ============================================================================
class TeamInteractionMixer {
public:
	static constexpr size_t NUM_FEATS = 8;
	static constexpr size_t NUM_ROWS  = 4096;
	TeamInteractionMixer() : weights_(NUM_ROWS * NUM_FEATS, 0.0f) {
		reset();
	}
	void reset() noexcept {
		std::fill(weights_.begin(), weights_.end(), 0.0f);
		for (size_t r = 0; NUM_ROWS > r; ++r) {
			weights_[r * NUM_FEATS + 0] = 1.0f;
		}
		feats_.fill(0.0f);
		lastRow_  = 0;
		lastProb_ = PROB_HALF;
	}
	uint16_t refine(uint16_t stage1Prob, const std::array<float, 40>& logitsF, const ContextSnapshot& snap,
	                const std::array<float, NUM_EXPERTS>& expertGains = DEFAULT_EXPERT_GAINS) noexcept {
		constexpr float INV_SCALE = 1.0f / static_cast<float>(LOGIT_SCALE);
		const float l1 = static_cast<float>(stretch(stage1Prob)) * INV_SCALE;
		float sumWords = 0.0f, absWords = 0.0f, wSumWords = 0.0f;
		float sumSents = 0.0f, absSents = 0.0f, wSumSents = 0.0f;
		for (size_t e = 0; NUM_EXPERTS > e; ++e) {
			const float v = logitsF[e];
			if (v == 0.0f) continue;
			const float av = (v >= 0.0f) ? v : -v;
			const float gw = expertGains[e] * expertGains[e];


			if (((SQUAD_WORDS_MASK >> e) & 1ULL) != 0ULL) {
				sumWords  += gw * v;
				absWords  += gw * av;
				wSumWords += gw;
			} else {
				sumSents  += gw * v;
				absSents  += gw * av;
				wSumSents += gw;
			}
		}
		const float wordLogit = (wSumWords > 0.0f) ? (sumWords / wSumWords) : 0.0f;
		const float sentLogit = (wSumSents > 0.0f) ? (sumSents / wSumSents) : 0.0f;
		const float wordConf  = (wSumWords > 0.0f) ? (absWords / wSumWords) : 0.0f;
		const float sentConf  = (wSumSents > 0.0f) ? (absSents / wSumSents) : 0.0f;
		const float diff        = wordLogit - sentLogit;
		const float conflictGap = (diff >= 0.0f) ? diff : -diff;
		const float prodWS      = std::clamp(wordLogit * sentLogit, -2.5f, 2.5f);
		feats_[0] = l1;
		feats_[1] = wordLogit;
		feats_[2] = sentLogit;
		feats_[3] = prodWS;
		feats_[4] = std::clamp(l1 * conflictGap, -3.0f, 3.0f);
		feats_[5] = std::clamp(wordConf * wordLogit, -3.0f, 3.0f);
		feats_[6] = std::clamp(sentConf * sentLogit, -3.0f, 3.0f);
		feats_[7] = 1.0f;


//		
		
		const uint32_t structTag =
		    (snap.inEscapeSeq ? 1u : 0u) |
		    (snap.inXmlTag ? 2u : 0u) |
		    (snap.inWikiMarkup ? 4u : 0u) |
		    ((snap.utf8Remaining > 0) ? 8u : 0u);
		lastRow_ = mix32((static_cast<uint32_t>(snap.activeBucket)          << 16) |
		                 (structTag                                         << 12) |
		                 (static_cast<uint32_t>(snap.clauseHasVerb ? 1u : 0u) << 11) |
		                 (static_cast<uint32_t>(snap.prevCategory)          << 8)  |
		                 (static_cast<uint32_t>(snap.bitIdx)                << 4)  |
		                 (snap.partialByte >> 4)) & (NUM_ROWS - 1u);
		float* __restrict row = &weights_[lastRow_ * NUM_FEATS];
#if defined(__AVX2__)
		__m256 vProd = _mm256_mul_ps(_mm256_loadu_ps(row), _mm256_load_ps(feats_.data()));
		__m128 vSum  = _mm_add_ps(_mm256_castps256_ps128(vProd), _mm256_extractf128_ps(vProd, 1));
		vSum = _mm_hadd_ps(vSum, vSum);
		vSum = _mm_hadd_ps(vSum, vSum);
		const float outL = _mm_cvtss_f32(vSum);
#else
		float outL = 0.0f;
		for (size_t f = 0; NUM_FEATS > f; ++f) outL += row[f] * feats_[f];
#endif
		const float scaled = outL * static_cast<float>(LOGIT_SCALE);
		const int   lgInt  = static_cast<int>(scaled + (scaled >= 0.0f ? 0.5f : -0.5f));
		lastProb_ = squash(lgInt);
		return lastProb_;
	}
	void update(int bit, uint8_t stage2LR) noexcept {
		const float target = ((bit & 1) != 0) ? 1.0f : 0.0f;
		const float pred   = static_cast<float>(lastProb_) * (1.0f / 4096.0f);
		const float step   = (static_cast<float>(stage2LR) * 0.00025f) * (target - pred);
		float* __restrict row = &weights_[lastRow_ * NUM_FEATS];
#if defined(__AVX2__)
		__m256 vW = _mm256_add_ps(_mm256_loadu_ps(row),
		                          _mm256_mul_ps(_mm256_set1_ps(step), _mm256_load_ps(feats_.data())));
		vW = _mm256_min_ps(_mm256_max_ps(vW, _mm256_set1_ps(-1.0f)), _mm256_set1_ps(2.0f));
		_mm256_storeu_ps(row, vW);
#else
		for (size_t f = 0; NUM_FEATS > f; ++f) {
			float w = row[f] + step * feats_[f];
			if (-1.0f > w)     w = -1.0f;
			else if (w > 2.0f) w = 2.0f;
			row[f] = w;
		}
#endif
	}
private:
	std::vector<float>                       weights_;
	alignas(32) std::array<float, NUM_FEATS> feats_{};
	size_t                                   lastRow_  = 0;
	uint16_t                                 lastProb_ = PROB_HALF;
};
// ============================================================================
// BLOCK 5 OF 6: STAGE 3 4-STAGE SERIAL CONTEXT-CHAINED APM CASCADE (Logit Blend)
// ============================================================================
class ChainedAPMCascade {
public:
	ChainedAPMCascade()
		: apmRegime_(4096),
		  apmByteTrans_(16384),
		  apmSyntax_(16384),
		  apmGlobal_(1024)
	{
		reset();
	}
	void reset() noexcept {
		apmRegime_.reset();
		apmByteTrans_.reset();
		apmSyntax_.reset();
		apmGlobal_.reset();
	}
	uint16_t refine(uint16_t baseProb, const ContextSnapshot& snap, uint8_t blendAlpha) noexcept {
		const uint32_t bkt = static_cast<uint32_t>(snap.activeBucket);
//		// Stage 3.1: Regime + bit prefix calibration
		// Stage 3.1: Regime + bit prefix calibration
		const uint32_t ctx0 = (bkt << 9) | (static_cast<uint32_t>(snap.bitIdx) << 6) | (snap.partialByte >> 2);
		const uint16_t p1   = apmRegime_.predict(baseProb, ctx0);
		const uint16_t b1   = logitBlend(baseProb, p1, 64u);
		// Stage 3.2: Exact byte transition + structural/UTF-8 state + bit prefix calibration
		const uint32_t subTag = (snap.inEscapeSeq ? 1u : 0u) |
		                        (snap.inXmlTag ? 2u : 0u) |
		                        ((snap.utf8Remaining & 3u) << 2) |
		                        (snap.inWikiLinkPipe ? 16u : 0u);
		const uint32_t ctx1 = mix32((subTag << 19) |
		                            (static_cast<uint32_t>(snap.b1) << 11) |
		                            (static_cast<uint32_t>(snap.bitIdx) << 8) |
		                            snap.partialByte);
		const uint16_t p2   = apmByteTrans_.predict(b1, ctx1);
		const uint16_t b2   = logitBlend(b1, p2, 64u);
		// Stage 3.3: Clause-Verb, Agreement, Proper-Noun, POS, Word Shape & Infobox Calibration
		const uint32_t ctx2 = mix32(
		                          (static_cast<uint32_t>(snap.infoboxValType)            << 26) |
		                          (static_cast<uint32_t>(snap.inProperNounPhrase ? 1u:0u)<< 25) |
		                          (static_cast<uint32_t>(snap.subjectIsPlural ? 1u : 0u) << 24) |
		                          (static_cast<uint32_t>(snap.clauseHasVerb ? 1u : 0u)   << 23) |
		                          (static_cast<uint32_t>(snap.prevCategory)              << 20) |
		                          (static_cast<uint32_t>(snap.atWordStart)               << 19) |
		                          ((static_cast<uint32_t>(snap.prevPos) & 31u) << 13) |
		                          (static_cast<uint32_t>(snap.wordShape)                 << 9)  |
		                          (bkt << 4) | snap.bitIdx);
		const uint16_t p3   = apmSyntax_.predict(b2, ctx2);
		// Stage 3.4: Slow-adapting global tail calibrator
		const uint32_t ctx3 = (bkt << 4) | snap.bitIdx;
		const uint16_t p4   = apmGlobal_.predict(p3, ctx3);
		const uint16_t chainOut = logitBlend(p3, p4, 32u);



//

		// Taper APM override earlier on B4 (750) so sharp structural/UTF-8 predictions stay crisp
		const int taperStart = (snap.activeBucket == Bucket::NUM_STRUCT_UTF8) ? 750 : 1100;
		const int absLogit   = std::abs(static_cast<int>(stretch(baseProb)));
		uint32_t effAlpha    = std::min<uint32_t>(blendAlpha, 128u);
		if (absLogit > taperStart) {
			const uint32_t damp = static_cast<uint32_t>(std::min(absLogit - taperStart, 900));
			effAlpha = (effAlpha * (1024u - damp)) >> 10;
		}
		return logitBlend(baseProb, chainOut, effAlpha);
	}
	void update(int bit) noexcept {
		apmRegime_.update(bit, 4);
		apmByteTrans_.update(bit, 3);
		apmSyntax_.update(bit, 4);
		apmGlobal_.update(bit, 5);
	}
private:
	ResidualDampedAPM apmRegime_;
	ResidualDampedAPM apmByteTrans_;
	ResidualDampedAPM apmSyntax_;
	ResidualDampedAPM apmGlobal_;
};

// ============================================================================
// BLOCK 6 OF 6: MASTER TIER-2 & TIER-3 COACH MIXER (5-Regime Isolated Weight Banks)
// ============================================================================
class CoachMixer {
public:
	explicit CoachMixer(
	    const std::array<BucketTuningKnob, NUM_BUCKETS>& bucketKnobs = DEFAULT_BUCKET_KNOBS,
	    const std::array<float, NUM_EXPERTS>& expertGains = DEFAULT_EXPERT_GAINS)
		: bucketKnobs_(bucketKnobs),
		  expertGains_(expertGains)
	{
		reset();
	}
	void reconfigure(
	    const std::array<BucketTuningKnob, NUM_BUCKETS>& bucketKnobs,
	    const std::array<float, NUM_EXPERTS>& expertGains) noexcept {
		bucketKnobs_ = bucketKnobs;
		expertGains_ = expertGains;
		reset();
	}
	void reset() noexcept {
		for (size_t b = 0; NUM_BUCKETS > b; ++b) mixers_[b].reset();
		stage2_.reset();
		quatAPM_.reset();
		chainedAPM_.reset();
		lastLogits_.fill(0);
		lastBucket_ = 0;
		usedQuat_   = false;
	}

	void prepareByte(const ContextSnapshot& snap) noexcept {
		lastBucket_ = static_cast<size_t>(snap.activeBucket) % NUM_BUCKETS;
		mixers_[lastBucket_].prepareByte(snap);
	}
	uint16_t predictAndCalibrate(const ExpertProbArray& probs, const ContextSnapshot& snap) noexcept {
		lastBucket_ = static_cast<size_t>(snap.activeBucket) % NUM_BUCKETS;
		const uint64_t mask = snap.activeExpertMask;
		for (size_t e = 0; NUM_EXPERTS > e; ++e) {
			if (((mask >> e) & 1ULL) != 0ULL) {
				float scaled = static_cast<float>(stretch(probs[e])) * expertGains_[e];
				if (scaled > 2047.0f)       scaled = 2047.0f;
				else if (-2048.0f > scaled) scaled = -2048.0f;
				lastLogits_[e] = static_cast<int16_t>(scaled);
			} else {
				lastLogits_[e] = 0;
			}
		}
		uint16_t pStage1 = mixers_[lastBucket_].mix(lastLogits_, snap);
		uint16_t pStage2 = stage2_.refine(pStage1, mixers_[lastBucket_].normalizedLogits(), snap, expertGains_);


//
		
		const auto& knob = bucketKnobs_[lastBucket_];
		usedQuat_ = (knob.useQuatBoundary && 5u > snap.bitIdx);
		if (usedQuat_) {
			pStage2 = quatAPM_.refine(pStage2, snap);
		}



		
//		
		return chainedAPM_.refine(pStage2, snap, knob.apmBlendAlpha);
	}
	void update(int bit, uint8_t bitIdx) noexcept {
		const auto& knob = bucketKnobs_[lastBucket_];
		mixers_[lastBucket_].update(bit, knob.stage1LR);
		stage2_.update(bit, knob.stage2LR);
		if (usedQuat_) quatAPM_.update(bit, bitIdx);
		chainedAPM_.update(bit);
	}
	const ExpertLogitArray& lastLogits() const noexcept {
		return lastLogits_;
	}
private:
	std::array<BucketTuningKnob, NUM_BUCKETS>  bucketKnobs_{};
	std::array<float, NUM_EXPERTS>             expertGains_{};
	std::array<DynamicLogitMixer, NUM_BUCKETS> mixers_{};
	TeamInteractionMixer stage2_{};
	QuatSimplexAPM       quatAPM_{};
	ChainedAPMCascade    chainedAPM_{};
	ExpertLogitArray     lastLogits_{};
	size_t               lastBucket_ = 0;
	bool                 usedQuat_   = false;
};

} // namespace v9plus
