// ============================================================================
// BLOCK 1 OF 6: HEADER & MULTIMATCHMODEL CLASS DECLARATION (Team B: E24 v9)
// ============================================================================
#pragma once

#include "CoreTypes.hpp"
#include "BitHistoryTable.hpp"
#include <vector>
#include <array>
#include <cstdint>
#include <algorithm>

namespace v9plus {

class MultiMatchModel {
public:
	static constexpr size_t   RING_SIZE     = 1u << 26; // 64 MB ring buffer (saves 320 MB RAM & L3/TLB thrashing)
	static constexpr uint32_t RING_MASK     = RING_SIZE - 1u;
	static constexpr size_t   HASH3_SIZE    = 1u << 18; // 256K 3-byte local-article LZP heads
	static constexpr uint32_t HASH3_MASK    = HASH3_SIZE - 1u;
	static constexpr size_t   HASH6_SIZE    = 1u << 22; // 4M 6-byte phrase heads
	static constexpr uint32_t HASH6_MASK    = HASH6_SIZE - 1u;
	static constexpr size_t   ANCHOR12_SIZE = 1u << 20; // 1M 2-way 12-byte template anchors
	static constexpr uint32_t ANCHOR12_MASK = ANCHOR12_SIZE - 1u;
	static constexpr size_t   MAX_HEADS     = 8;
	static constexpr uint32_t MAX_MATCH_LEN = 1024;
	static constexpr uint32_t SAFE_MAX_DIST = RING_SIZE - (MAX_MATCH_LEN * 2u);

	MultiMatchModel()
		: ring_(RING_SIZE, 0),
		  head3_(HASH3_SIZE, 0xFFFFFFFFu),
		  head6_(HASH6_SIZE, 0xFFFFFFFFu),
		  anchor12_(ANCHOR12_SIZE, {
		{
			0xFFFFFFFFu, 0xFFFFFFFFu
		}
	}),
	prev_(RING_SIZE, 0xFFFFFFFFu),
	mMatchHistory_(22)
	{
		reset();
	}

	void reset() noexcept;
	void prepareByte(const ContextSnapshot& snap, uint8_t minMatchLen) noexcept;
	uint16_t predictBit(const ContextSnapshot& snap) noexcept;
	void updateBit(int bit) noexcept;
	void advanceByte(uint8_t byte) noexcept;

private:
	struct MatchHead {
		uint8_t  nextByte = 0;
		uint32_t weight   = 0;
		uint32_t matchLen = 0;
	};

/* 	std::vector<uint8_t>                  ring_;
	std::vector<uint32_t>                 head3_;
	std::vector<uint32_t>                 head6_; */
	std::vector<uint8_t>                  ring_;
	std::array<uint32_t, 65536>           head2_{};
	std::vector<uint32_t>                 head3_;
	std::vector<uint32_t>                 head6_;

	std::vector<std::array<uint32_t, 2>>  anchor12_;
	std::vector<uint32_t>                 prev_;
	BitHistoryTable                       mMatchHistory_;

	uint32_t pos_             = 0;
	uint64_t last8_           = 0;
	uint64_t last12Lo_        = 0;
	uint32_t last12Hi_        = 0;
	uint8_t  effectiveMinLen_ = 4;

	std::array<MatchHead, MAX_HEADS> heads_{};
	size_t   headCount_       = 0;
	uint32_t longestLen_      = 0;
	uint8_t  primaryNextByte_ = 0;
	bool     hasActiveMatch_  = false;

	uint32_t computeBackwardMatchLen(uint32_t histPos, uint32_t curPos) const noexcept;
	void     addOrMergeHead(uint8_t nextByte, uint32_t weight, uint32_t len) noexcept;
};

// ============================================================================
// BLOCK 2 OF 6: RESET & BACKWARD RING-BUFFER MATCH LENGTH SCANNER
// ============================================================================
inline void MultiMatchModel::reset() noexcept {
/* 	std::fill(ring_.begin(),     ring_.end(),     0);
	std::fill(head3_.begin(),    head3_.end(),    0xFFFFFFFFu); */
	std::fill(ring_.begin(),     ring_.end(),     0);
	head2_.fill(0xFFFFFFFFu);
	std::fill(head3_.begin(),    head3_.end(),    0xFFFFFFFFu);

	std::fill(head6_.begin(),    head6_.end(),    0xFFFFFFFFu);
	std::fill(anchor12_.begin(), anchor12_.end(), std::array<uint32_t, 2> {{ 0xFFFFFFFFu, 0xFFFFFFFFu }});
	std::fill(prev_.begin(),     prev_.end(),     0xFFFFFFFFu);
	mMatchHistory_.reset();

	pos_             = 0;
	last8_           = 0;
	last12Lo_        = 0;
	last12Hi_        = 0;
	effectiveMinLen_ = 4;
	headCount_       = 0;
	longestLen_      = 0;
	primaryNextByte_ = 0;
	hasActiveMatch_  = false;
}

inline uint32_t MultiMatchModel::computeBackwardMatchLen(uint32_t histPos, uint32_t curPos) const noexcept {
	uint32_t len = 0;
	uint32_t maxPossible = std::min<uint32_t>(MAX_MATCH_LEN, histPos);
	while (len < maxPossible) {
		if (ring_[(histPos - 1u - len) & RING_MASK] != ring_[(curPos - 1u - len) & RING_MASK]) break;
		++len;
	}
	return len;
}

// ============================================================================
// BLOCK 3 OF 6: CANDIDATE HEAD MERGING & TIER-0 64MB RING PROBES
// ============================================================================
inline void MultiMatchModel::addOrMergeHead(uint8_t nextByte, uint32_t weight, uint32_t len) noexcept {
	for (size_t i = 0; i < headCount_; ++i) {
		if (heads_[i].nextByte == nextByte) {
			heads_[i].weight += weight;
			if (len > heads_[i].matchLen) heads_[i].matchLen = len;
			return;
		}
	}
	if (headCount_ < MAX_HEADS) {
		heads_[headCount_++] = MatchHead{ nextByte, weight, len };
	} else {
		size_t minIdx = 0;
		for (size_t i = 1; i < MAX_HEADS; ++i) {
			if (heads_[i].weight < heads_[minIdx].weight) minIdx = i;
		}
		if (weight > heads_[minIdx].weight) {
			heads_[minIdx] = MatchHead{ nextByte, weight, len };
		}
	}
}

inline void MultiMatchModel::prepareByte(const ContextSnapshot& snap, uint8_t minMatchLen) noexcept {
	(void)snap;
	headCount_       = 0;
	longestLen_      = 0;
	primaryNextByte_ = 0;
	hasActiveMatch_  = false;
	effectiveMinLen_ = std::max<uint8_t>(4u, minMatchLen);

	if (pos_ < 12u) return;

	// 1. 2-way 12-byte deep template anchor probe
	const uint64_t sig12  = last12Lo_ ^ (static_cast<uint64_t>(last12Hi_) << 32);
	const uint32_t h12    = static_cast<uint32_t>(mix64(sig12)) & ANCHOR12_MASK;
	for (size_t slot = 0; slot < 2u; ++slot) {
		const uint32_t cand12 = anchor12_[h12][slot];
		if (cand12 != 0xFFFFFFFFu && pos_ > cand12 && (pos_ - cand12) < SAFE_MAX_DIST) {
			uint32_t len = computeBackwardMatchLen(cand12, pos_);
			if (len >= 10u) {
				uint8_t nextByte = ring_[cand12 & RING_MASK];
				addOrMergeHead(nextByte, len * len * 4u, len);
			}
		}
	}

	// 2. 3-byte intra-article local LZP probe (within 32 KB window)
	const uint32_t sig3  = static_cast<uint32_t>(last8_ & 0x00FFFFFFULL);
	const uint32_t h3    = mix32(sig3) & HASH3_MASK;
	const uint32_t cand3 = head3_[h3];
	if (cand3 != 0xFFFFFFFFu && pos_ > cand3 && (pos_ - cand3) < 32768u) {
		uint32_t len3 = computeBackwardMatchLen(cand3, pos_);
		if (len3 >= 3u) {
			uint8_t nextByte = ring_[cand3 & RING_MASK];
			addOrMergeHead(nextByte, len3 * len3 * 2u, len3);
		}
	}

	// 3. 6-byte exact phrase chain probe (capped at 12 hops to eliminate L3 cache misses)
	// 3. 6-byte exact phrase chain probe (capped at 16 hops for 100MB-1GB recall)
	const uint64_t sig6 = last8_ & 0x0000FFFFFFFFFFFFULL;
	const uint32_t h6   = static_cast<uint32_t>(mix64(sig6)) & HASH6_MASK;
	uint32_t cand       = head6_[h6];
	int      steps      = 0;

	while (cand != 0xFFFFFFFFu && steps < 16) {
		if (pos_ <= cand || (pos_ - cand) >= SAFE_MAX_DIST) break;

		uint32_t len = computeBackwardMatchLen(cand, pos_);
		if (len >= effectiveMinLen_) {
			uint8_t nextByte = ring_[cand & RING_MASK];
			addOrMergeHead(nextByte, len * len, len);
		}

		uint32_t nextCand = prev_[cand & RING_MASK];
		if (nextCand >= cand) break;
		cand = nextCand;
		++steps;
	}

	// ============================================================================
	// BLOCK 4 OF 6: PRIMARY HEAD SELECTION & TIER-1 BIT PROBABILITY PREDICTION
	// ============================================================================
/* 	if (headCount_ > 0) {
		uint32_t bestW = 0;
		for (size_t i = 0; i < headCount_; ++i) {
			if (heads_[i].matchLen > longestLen_) longestLen_ = heads_[i].matchLen;
			if (heads_[i].weight > bestW) {
				bestW            = heads_[i].weight;
				primaryNextByte_ = heads_[i].nextByte;
			}
		}
		hasActiveMatch_ = true;
	}
} */

	if (headCount_ == 0 && pos_ >= 2u) {
		const uint16_t sig2  = static_cast<uint16_t>(last8_ & 0xFFFFu);
		const uint32_t cand2 = head2_[sig2];
		if (cand2 != 0xFFFFFFFFu && pos_ > cand2 && (pos_ - cand2) < SAFE_MAX_DIST) {
			addOrMergeHead(ring_[cand2 & RING_MASK], 1u, 1u);
		}
	}

	if (headCount_ > 0) {
		uint32_t bestW = 0;
		for (size_t i = 0; i < headCount_; ++i) {
			if (heads_[i].matchLen > longestLen_) longestLen_ = heads_[i].matchLen;
			if (heads_[i].weight > bestW) {
				bestW            = heads_[i].weight;
				primaryNextByte_ = heads_[i].nextByte;
			}
		}
		hasActiveMatch_ = true;
	} else {
		// Always query mMatchHistory_ on cold misses so E24 never abstains
		primaryNextByte_ = static_cast<uint8_t>(last8_ & 0xFFu);
		longestLen_      = 0;
		hasActiveMatch_  = true;
	}
}


inline uint16_t MultiMatchModel::predictBit(const ContextSnapshot& snap) noexcept {
	if (!hasActiveMatch_) return PROB_HALF;

	const uint8_t shift   = static_cast<uint8_t>(7u - snap.bitIdx);
	const uint8_t bitMask = static_cast<uint8_t>(1u << shift);

	uint32_t w0 = 0;
	uint32_t w1 = 0;
	for (size_t i = 0; i < headCount_; ++i) {
		uint8_t b = heads_[i].nextByte;
		if ((b & snap.partialMask) == snap.partialByte) {
			if ((b & bitMask) != 0) w1 += heads_[i].weight;
			else                    w0 += heads_[i].weight;
		}
	}

	const uint32_t total = w0 + w1;
	uint16_t rawP = (total > 0)
	                ? clampProb(static_cast<int>(((uint64_t(w1) + 1ull) * 4096ull) / (uint64_t(total) + 2ull)))
	                : PROB_HALF;

	const uint32_t lenTier     = (longestLen_ >= 32u) ? 3u : ((longestLen_ >= 12u) ? 2u : ((longestLen_ >= 6u) ? 1u : 0u));
	const uint32_t structFlags = (snap.inXmlTag ? 1u : 0u) |
	                             (snap.inWikiMarkup ? 2u : 0u) |
	                             ((snap.utf8Remaining > 0) ? 4u : 0u);
	const uint64_t ctx = hashCombine(0x2424u,
	                                 (static_cast<uint64_t>(snap.activeBucket) << 27) |
	                                 (static_cast<uint64_t>(structFlags)       << 24) |
	                                 (static_cast<uint64_t>(lenTier)           << 20) |
	                                 (static_cast<uint64_t>(primaryNextByte_)  << 12) |
	                                 (static_cast<uint64_t>(snap.bitIdx)       << 8)  |
	                                 snap.partialByte);

	const uint16_t histP = mMatchHistory_.predict(ctx, rawP);
	if (total == 0) return histP;

	const uint32_t conf    = std::min<uint32_t>(longestLen_ * 6u, 64u);
	const uint32_t directP = ((64u - conf) * PROB_HALF + conf * rawP + 32u) >> 6;
	const uint32_t blended = (directP * 3u + histP + 2u) >> 2;
	return clampProb(static_cast<int>(blended));
}

// ============================================================================
// BLOCK 5 OF 6: POST-BIT MATCH HISTORY UPDATE
// ============================================================================
inline void MultiMatchModel::updateBit(int bit) noexcept {
	if (hasActiveMatch_) {
		mMatchHistory_.update(bit, 3);
	}
}
// ============================================================================
// BLOCK 6 OF 6: END-OF-BYTE RING INSERTION & HASH CHAIN UPDATE
// ============================================================================
/* inline void MultiMatchModel::advanceByte(uint8_t byte) noexcept {
	if (pos_ >= 3u) { */
	inline void MultiMatchModel::advanceByte(uint8_t byte) noexcept {
	if (pos_ >= 2u) {
		head2_[static_cast<uint16_t>(last8_ & 0xFFFFu)] = pos_;
	}
	if (pos_ >= 3u) {

		const uint32_t sig3 = static_cast<uint32_t>(last8_ & 0x00FFFFFFULL);
		const uint32_t h3   = mix32(sig3) & HASH3_MASK;
		head3_[h3] = pos_;
	}
	if (pos_ >= 6u) {
		const uint64_t sig6 = last8_ & 0x0000FFFFFFFFFFFFULL;
		const uint32_t h6   = static_cast<uint32_t>(mix64(sig6)) & HASH6_MASK;
		prev_[pos_ & RING_MASK] = head6_[h6];
		head6_[h6] = pos_;
	}
	if (pos_ >= 12u && (pos_ & 3u) == 0) {
		const uint64_t sig12 = last12Lo_ ^ (static_cast<uint64_t>(last12Hi_) << 32);
		const uint32_t h12   = static_cast<uint32_t>(mix64(sig12)) & ANCHOR12_MASK;
		anchor12_[h12][1] = anchor12_[h12][0];
		anchor12_[h12][0] = pos_;
	}
	ring_[pos_ & RING_MASK] = byte;
	last12Hi_ = (last12Hi_ << 8) | static_cast<uint32_t>(last12Lo_ >> 56);
	last12Lo_ = (last12Lo_ << 8) | byte;
	last8_    = (last8_ << 8) | byte;
	++pos_;
}
} // namespace v9plus