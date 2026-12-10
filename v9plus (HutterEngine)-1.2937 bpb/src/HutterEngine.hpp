// ============================================================================
// BLOCK 1 OF 6: HUTTERENGINE HEADER, INCLUDES & CLASS DECLARATION (v9)
// ============================================================================
#pragma once

#include "CoreTypes.hpp"
#include "ArithmeticCoder.hpp"
#include "ParserFSM.hpp"
#include "ContextExperts.hpp"
#include "MultiMatchModel.hpp"
#include "OnlineLexicon.hpp"
#include "Utf8CodepointExpert.hpp"
#include "WpmeMorphExpert.hpp"
#include "WordBigramCache.hpp"
#include "NewSignings.hpp"
#include "CoachMixer.hpp"
#include "Telemetry.hpp"
#include "TraceRLOptimizer.hpp"

#include <vector>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cmath>
#include <chrono>
#include <algorithm>

namespace v9plus {

class HutterEngine {
public:
	explicit HutterEngine(
	    const SquadTuningKnobs& squadKnobs = SquadTuningKnobs{},
	    const std::array<BucketTuningKnob, NUM_BUCKETS>& bucketKnobs = DEFAULT_BUCKET_KNOBS,
	    const std::array<float, NUM_EXPERTS>& expertGains = DEFAULT_EXPERT_GAINS)
		: squadKnobs_(squadKnobs),
		  ctxExperts_(squadKnobs),
		  coach_(bucketKnobs, expertGains)
	{
		reset();
	}

	void reset() noexcept;

	void setTelemetryEnabled(bool enabled) noexcept {
		collectTelemetry_ = enabled;
	}
	void setProgressEnabled(bool enabled) noexcept  {
		showProgress_     = enabled;
	}
	void setTraceRecorder(TraceStore* store) noexcept {
		traceStore_     = store;
	}

	const SquadTelemetrySnapshot& telemetry() const noexcept {
		return telemetry_;
	}
	uint32_t trieNodes() const noexcept {
		return lexicon_.nodeCount();
	}
	uint64_t trieWords() const noexcept {
		return lexicon_.totalWordsInserted();
	}

	std::vector<uint8_t> compress(const uint8_t* data, size_t size);
	std::vector<uint8_t> decompress(const uint8_t* compData, size_t compSize, size_t rawSize);

private:
	SquadTuningKnobs       squadKnobs_{};
	ParserFSM              parser_{};
	ContextExperts         ctxExperts_;
	MultiMatchModel        multiMatch_{};
	OnlineWordTrie         lexicon_{};
	Utf8CodepointExpert    utf8Expert_{};
	WpmeMorphExpert        wpmeMorph_{};
	WordBigramCacheExpert  bigramCache_{};
	NewSigningsSquad       teamE_{};
	CoachMixer             coach_;

	ExpertProbArray        probs_{};
	SquadTelemetrySnapshot telemetry_{};
	bool                   collectTelemetry_ = true;
	bool                   showProgress_     = true;
	TraceStore*            traceStore_       = nullptr;

	void     prepareByte() noexcept;
	uint16_t predictBit() noexcept;
	void     updateModels(int bit, uint16_t finalProb) noexcept;
};

// ============================================================================
// BLOCK 2 OF 6: RESET & MASK-GATED TIER-0 AMORTIZED BYTE PREPARATION
// ============================================================================
inline void HutterEngine::reset() noexcept {
	parser_.reset();
	ctxExperts_.reset();
	multiMatch_.reset();
	lexicon_.reset();
	utf8Expert_.reset();
	wpmeMorph_.reset();
	bigramCache_.reset();
	teamE_.reset();
	coach_.reset();
	resetExpertProbs(probs_);
	telemetry_ = SquadTelemetrySnapshot{};
}

inline void HutterEngine::prepareByte() noexcept {
	const ContextSnapshot& snap = parser_.snapshot();
	const uint64_t mask = snap.activeExpertMask;

	coach_.prepareByte(snap);
	ctxExperts_.prepareByte(snap);

	if (isExpertActive(mask, E24_MultiMatch)) {
		multiMatch_.prepareByte(snap, squadKnobs_.minMultiMatch);
	}
	if (isExpertActive(mask, E29_OnlineLexicon)) {
		lexicon_.prepareByte(snap);
	}
	if (isExpertActive(mask, E30_Utf8Codepoint)) {
		utf8Expert_.prepareByte(snap);
	}
	if (isExpertActive(mask, E31_WpmeMorph)) {
		wpmeMorph_.prepareByte(snap);
	}
	if (isExpertActive(mask, E32_WordBigramCache)) {
		bigramCache_.prepareByte(snap);
	}
	teamE_.prepareByte(snap);
}


// ============================================================================
// BLOCK 3 OF 6: TIER-1..TIER-4 BIT-LEVEL INFERENCE & MODEL UPDATE PIPELINE
// ============================================================================
inline uint16_t HutterEngine::predictBit() noexcept {
	const ContextSnapshot& snap = parser_.snapshot();
	const uint64_t mask = snap.activeExpertMask;

	resetExpertProbs(probs_);

	// Tier 1: Query active specialists across Teams A..E
	ctxExperts_.predictAll(probs_, snap);

	if (isExpertActive(mask, E24_MultiMatch)) {
		probs_[E24_MultiMatch] = multiMatch_.predictBit(snap);
	}
	if (isExpertActive(mask, E29_OnlineLexicon)) {
		probs_[E29_OnlineLexicon] = lexicon_.predictCachedBit(snap.bitIdx, snap.partialByte, snap.partialMask);
	}
	if (isExpertActive(mask, E30_Utf8Codepoint)) {
		probs_[E30_Utf8Codepoint] = utf8Expert_.predictBit(snap);
	}
	if (isExpertActive(mask, E31_WpmeMorph)) {
		probs_[E31_WpmeMorph] = wpmeMorph_.predictBit(snap);
	}
	if (isExpertActive(mask, E32_WordBigramCache)) {
		probs_[E32_WordBigramCache] = bigramCache_.predictBit(snap);
	}
	teamE_.predictAll(probs_, snap);

	// Tier 2 & Tier 3: 6-Context Logit Mixer + Team Interaction + Simplex + APM Cascade
	uint16_t prob = coach_.predictAndCalibrate(probs_, snap);

	// Tier 4: Hard bit-level structural & linguistic domain guardrails
	if (squadKnobs_.enableLangMask) {
		prob = parser_.applyBitLevelLanguageMask(prob, snap.bitIdx);
	}

	return clampProb(static_cast<int32_t>(prob));
}

inline void HutterEngine::updateModels(int bit, uint16_t finalProb) noexcept {
	const ContextSnapshot& snap = parser_.snapshot();
	const uint64_t mask = snap.activeExpertMask;

	// 1. Update bit-level history tables & mixer weights
	ctxExperts_.updateAll(bit, snap);
	if (isExpertActive(mask, E24_MultiMatch)) {
		multiMatch_.updateBit(bit);
	}
	if (isExpertActive(mask, E30_Utf8Codepoint)) {
		utf8Expert_.updateBit(bit);
	}
	teamE_.updateAll(bit, snap);
	coach_.update(bit, snap.bitIdx);

	// 2. Record per-bucket & per-specialist telemetry
	if (collectTelemetry_) {
		const size_t bktIdx = static_cast<size_t>(snap.activeBucket) % NUM_BUCKETS;
		auto& bt = telemetry_.buckets[bktIdx];
		bt.bitsProcessed += 1;

		const double pTrue = bit ? (static_cast<double>(finalProb) / 4096.0)
		                     : (static_cast<double>(4096u - finalProb) / 4096.0);
		bt.totalBitsCost += -std::log2(std::max(pTrue, 1e-9));

		const double sign = bit ? 1.0 : -1.0;
		constexpr double INV_LOG2 = 1.4426950408889634;
		for (size_t e = 0; e < NUM_EXPERTS; ++e) {
			if (isExpertActive(mask, static_cast<int>(e))) {
				auto& et = telemetry_.experts[e];
				et.activeBits += 1;
				if (probs_[e] != PROB_HALF) {
					et.nonNeutralBits += 1;
					const double lg = static_cast<double>(stretch(probs_[e])) / static_cast<double>(LOGIT_SCALE);
					et.netLogitGain += sign * lg * INV_LOG2;
				}
			}
		}
	}

	// 3. Advance bit inside byte; if byte completed (bitIdx == 7), commit byte across all models
	if (snap.bitIdx < 7u) {
		parser_.advanceBit(bit);
	} else {
		const uint8_t completedByte = static_cast<uint8_t>(snap.partialByte | (bit & 1));
		ctxExperts_.advanceByte(completedByte, snap);
		multiMatch_.advanceByte(completedByte);
		lexicon_.advanceByte(completedByte, snap);
		utf8Expert_.advanceByte(completedByte, snap);
		wpmeMorph_.advanceByte(completedByte, snap);
		bigramCache_.advanceByte(completedByte, snap);
		teamE_.advanceByte(completedByte, snap);
		parser_.advanceByte(completedByte);
	}
}

// ============================================================================
// BLOCK 4 OF 6: LOSSLESS COMPRESSION LOOP WITH LIVE PROGRESS & TRACE CAPTURE
// ============================================================================
inline std::vector<uint8_t> HutterEngine::compress(const uint8_t* data, size_t size) {
	reset();
	std::vector<uint8_t> compData;
	if (size == 0) return compData;
	compData.reserve(size / 2 + 1024);

	ArithmeticEncoder coder(compData);
	const auto t0 = std::chrono::steady_clock::now();
	const size_t reportStep = std::max<size_t>(size / 200, 65536);

	for (size_t i = 0; i < size; ++i) {
		prepareByte();
		if (traceStore_) {
			traceStore_->onByteBoundary(i, parser_.snapshot().activeBucket);
		}
		const uint8_t byte = data[i];

		for (uint8_t b = 0; b < 8u; ++b) {
			const int      bit = (byte >> (7u - b)) & 1;
			const uint16_t p1  = predictBit();

			if (traceStore_) {
				traceStore_->appendBit(bit, probs_, parser_.snapshot());
			}

			coder.encodeBit(p1, bit);
			updateModels(bit, p1);
		}

		if (showProgress_ && ((i + 1) % reportStep == 0 || i + 1 == size)) {
			const auto now = std::chrono::steady_clock::now();
			const double sec = std::chrono::duration<double>(now - t0).count();
			const double pct = (100.0 * (double)(i + 1)) / (double)(size);
			const double kbps = (sec > 1e-6) ? ((double)(i + 1) / 1024.0) / sec : 0.0;
			const double eta  = (kbps > 1e-6) ? ((double)(size - (i + 1)) / 1024.0) / kbps : 0.0;
			std::fprintf(stderr, "\r[v9 Enc] %5.1f%% (%zu / %zu B) | Elapsed: %6.1fs | ETA: %6.1fs | %6.2f KB/s   ",
			             pct, i + 1, size, sec, eta, kbps);
		}
	}

	if (showProgress_) std::fprintf(stderr, "\n");
	coder.flush();
	return compData;
}

// ============================================================================
// BLOCK 5 OF 6: BIT-EXACT LOSSLESS DECOMPRESSION LOOP
// ============================================================================
inline std::vector<uint8_t> HutterEngine::decompress(
    const uint8_t* compData, size_t compSize, size_t rawSize)
{
	reset();
	std::vector<uint8_t> out;
	out.resize(rawSize, 0);
	if (rawSize == 0) return out;
	ArithmeticDecoder coder(compData, compSize);
	const auto t0 = std::chrono::steady_clock::now();
	const size_t reportStep = std::max<size_t>(rawSize / 200, 65536);
	const bool savedTelemetry = collectTelemetry_;
	collectTelemetry_ = false;
	for (size_t i = 0; i < rawSize; ++i) {
		prepareByte();
		uint8_t byte = 0;
		for (uint8_t b = 0; b < 8u; ++b) {
			const uint16_t p1  = predictBit();
			const int      bit = coder.decodeBit(p1);
			byte = static_cast<uint8_t>((byte << 1) | (bit & 1));
			updateModels(bit, p1);
		}
		out[i] = byte;
		if (showProgress_ && ((i + 1) % reportStep == 0 || i + 1 == rawSize)) {
			const auto now = std::chrono::steady_clock::now();
			const double sec = std::chrono::duration<double>(now - t0).count();
			const double pct = (100.0 * (double)(i + 1)) / (double)(rawSize);
			const double kbps = (sec > 1e-6) ? ((double)(i + 1) / 1024.0) / sec : 0.0;
			const double eta  = (kbps > 1e-6) ? ((double)(rawSize - (i + 1)) / 1024.0) / kbps : 0.0;
			std::fprintf(stderr, "\r[v9 Dec] %5.1f%% (%zu / %zu B) | Elapsed: %6.1fs | ETA: %6.1fs | %6.2f KB/s   ",
			             pct, i + 1, rawSize, sec, eta, kbps);
		}
	}
	if (showProgress_) std::fprintf(stderr, "\n");
	collectTelemetry_ = savedTelemetry;
	return out;
}

// ============================================================================
// BLOCK 6 OF 6: END OF NAMESPACE V9PLUS
// ============================================================================
} // namespace v9plus
