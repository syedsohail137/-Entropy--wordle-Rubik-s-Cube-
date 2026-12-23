// ============================================================================
// BLOCK 1 OF 8: HEADER, INCLUDES & TEAM E / STRUCTFEED CLASS DECLARATION (E25..E28)
// ============================================================================
#pragma once

#include "CoreTypes.hpp"
#include "BitHistoryTable.hpp"
#include "ByteBitHeap.hpp"
#include "ParserFSM.hpp"
#include "DiscourseGrammarPlugin.hpp"
#include <array>
#include <vector>
#include <cstdint>
#include <cstring>
#include <algorithm>

namespace v9plus {

class NewSigningsSquad {
public:
	static constexpr size_t   BURST_WIN_SIZE   = 65536;
	static constexpr uint32_t BURST_WIN_MASK   = BURST_WIN_SIZE - 1;
	static constexpr size_t   BURST_HEADS      = 65536;
	static constexpr size_t   PPMD_BUCKETS     = 262144;
	static constexpr uint32_t PPMD_BUCKET_MASK = PPMD_BUCKETS - 1;
	static constexpr size_t   PPMD_WAYS        = 8;

	NewSigningsSquad()
		: mCol2D_(19),
		  mNumChrono_(20),
		  mBurstHist_(18),
		  mPpmdHist_(19),
		  burstHeads_(BURST_HEADS, -1),
		  burstPrev_(BURST_WIN_SIZE, -1),
		  burstRing_(BURST_WIN_SIZE, 0),
		  ppmdBuckets_(PPMD_BUCKETS * PPMD_WAYS)
	{
		reset();
	}

	void reset() noexcept;
	void prepareByte(const ContextSnapshot& snap) noexcept;
	void predictAll(ExpertProbArray& probs, const ContextSnapshot& snap) noexcept;
	void updateAll(int bit, const ContextSnapshot& snap) noexcept;
	void advanceByte(uint8_t completedByte, const ContextSnapshot& snap) noexcept;
// ============================================================================
// BLOCK 2 OF 8: PRIVATE MEMBERS & E25..E28 + DISCOURSE SUB-CLASS STATE
// ============================================================================
private:
	enum NumPattern : uint8_t {
		NP_NONE       = 0,
		NP_YEAR_19_20 = 1, // 19xx or 20xx
		NP_INT_SHORT  = 2, // 1..3 digits
		NP_INT_LONG   = 3, // 5+ digits
		NP_DECIMAL    = 4, // Digits after '.'
		NP_THOUSANDS  = 5, // Digits after ','
		NP_TIME_RATIO = 6, // Digits after ':' or '/'
		NP_RANGE_DASH = 7, // Digits after '-'
		NP_CURRENCY   = 8  // Preceded by '$', etc.
	};

	BitHistoryTable        mCol2D_;
	BitHistoryTable        mNumChrono_;
	BitHistoryTable        mBurstHist_;
	BitHistoryTable        mPpmdHist_;
	DiscourseGrammarPlugin discourse_{};

	// E25 2D previous-line buffer & relative anchor offset
	std::array<uint8_t, 512> prevLineBytes_{};
	std::array<uint8_t, 512> curLineBytes_{};
	uint16_t                 prevLineLen_     = 0;
	uint16_t                 curLineLen_      = 0;
	uint16_t                 relAnchorOff_    = 0;
	uint8_t                  lineLeadHash_    = 0;
	bool                     lastCol2DActive_ = false;
	bool                     lastDiscActive_  = false;

	// E26 canonical numeric/chronological pattern state
	uint8_t    numRunLen_    = 0;
	uint8_t    firstDigit_   = 0;
	uint8_t    secondDigit_  = 0;
	NumPattern numPattern_   = NP_NONE;

	// E27 64KB hash-chained local burst cache + ByteBitHeap
	std::vector<int32_t>      burstHeads_;
	std::vector<int32_t>      burstPrev_;
	std::vector<uint8_t>      burstRing_;
	int32_t                   burstPos_       = 0;
	uint32_t                  burstTotalW_    = 0;
	std::array<uint32_t, 256> burstByteW_{};
	ByteBitHeap               burstHeap_{};

	// E28 Order 0..5 PPM-D+ with Order Exclusion
	struct PpmdSlot {
		uint32_t ctxHash = 0;
		uint8_t  sym     = 0;
		uint8_t  count   = 0;
		uint8_t  order   = 0;
		uint8_t  pad     = 0;
	};
	std::vector<PpmdSlot>     ppmdBuckets_;
	std::array<uint32_t, 256> order0Counts_{};
	uint32_t                  order0Total_    = 256;
	uint32_t                  ppmdTotalW_     = 0;
	std::array<uint32_t, 256> ppmdByteW_{};
	ByteBitHeap               ppmdHeap_{};

	static bool     isTabularOrMarkupContext(const ContextSnapshot& snap) noexcept;
	static uint32_t ppmdContextHash(uint8_t order, const ContextSnapshot& snap) noexcept;
	void buildBurstHeap(const ContextSnapshot& snap) noexcept;
	void buildPpmdHeap(const ContextSnapshot& snap) noexcept;
	void insertPpmdSymbol(uint8_t order, uint32_t ctxHash, uint8_t sym) noexcept;
};
// ============================================================================
// BLOCK 3 OF 8: RESET & TIER-0 AMORTIZED BYTE PREPARATION (E25 + E27 + E28)
// ============================================================================
inline void NewSigningsSquad::reset() noexcept {
	mCol2D_.reset();
	mNumChrono_.reset();
	mBurstHist_.reset();
	mPpmdHist_.reset();
	discourse_.reset();

	prevLineBytes_.fill(0);
	curLineBytes_.fill(0);
	prevLineLen_     = 0;
	curLineLen_      = 0;
	relAnchorOff_    = 0;
	lineLeadHash_    = 0;
	lastCol2DActive_ = false;
	lastDiscActive_  = false;

	numRunLen_    = 0;
	firstDigit_   = 0;
	secondDigit_  = 0;
	numPattern_   = NP_NONE;

	std::fill(burstHeads_.begin(), burstHeads_.end(), -1);
	std::fill(burstPrev_.begin(), burstPrev_.end(), -1);
	std::fill(burstRing_.begin(), burstRing_.end(), 0);
	burstPos_    = 0;
	burstTotalW_ = 0;
	burstByteW_.fill(0);
	burstHeap_.clear();

	std::fill(ppmdBuckets_.begin(), ppmdBuckets_.end(), PpmdSlot{});
	order0Counts_.fill(1);
	order0Total_ = 256;
	ppmdTotalW_  = 0;
	ppmdByteW_.fill(0);
	ppmdHeap_.clear();
}

inline bool NewSigningsSquad::isTabularOrMarkupContext(const ContextSnapshot& snap) noexcept {
	return snap.inInfobox ||
	       snap.inXmlTag ||
	       snap.inWikiMarkup ||
	       snap.inEscapeSeq ||
	       (snap.pipeColIdx > 0) ||
	       (snap.activeBucket == Bucket::NUM_STRUCT_UTF8);
}

inline void NewSigningsSquad::prepareByte(const ContextSnapshot& snap) noexcept {
	const uint64_t mask = snap.activeExpertMask;

	if (isExpertActive(mask, E25_ColStruct)) {
		discourse_.prepareByte(snap);
	}

	if (isExpertActive(mask, E27_LocalBurst)) {
		buildBurstHeap(snap);
	} else {
		burstTotalW_ = 0;
		burstHeap_.clear();
	}

	if (isExpertActive(mask, E28_PPMD)) {
		buildPpmdHeap(snap);
	} else {
		ppmdTotalW_ = 0;
		ppmdHeap_.clear();
	}
}
// ============================================================================
// BLOCK 4 OF 8: TIER-1 BIT PREDICTIONS FOR E25 (2D + DISCOURSE) & E26
// ============================================================================
inline void NewSigningsSquad::predictAll(ExpertProbArray& probs, const ContextSnapshot& snap) noexcept {
	const uint64_t mask = snap.activeExpertMask;
	const uint64_t bitP = (static_cast<uint64_t>(snap.bitIdx) << 8) | snap.partialByte;
	lastCol2DActive_ = false;
	lastDiscActive_  = false;

	// 1. E25_ColStruct: 2D Line-Offset + Infobox Key-Type + High-Precision Discourse Prose
	if (isExpertActive(mask, E25_ColStruct)) {

		uint8_t aboveByte = 0;
		uint8_t aboveNext = 0;
		if (prevLineLen_ > snap.lineOffset) {
			aboveByte = prevLineBytes_[snap.lineOffset];
			if (prevLineLen_ > static_cast<uint16_t>(snap.lineOffset + 1u)) {
				aboveNext = prevLineBytes_[snap.lineOffset + 1u];
			}
		}
		const uint64_t ctx25 = hashCombine(0xE250u,
		                                   (static_cast<uint64_t>(snap.inInfobox ? 1u : 0u) << 47) |
		                                   (static_cast<uint64_t>(snap.infoboxValType)      << 44) |
		                                   (static_cast<uint64_t>(lineLeadHash_)            << 36) |
		                                   (static_cast<uint64_t>(snap.pipeColIdx & 15u)    << 32) |
		                                   (static_cast<uint64_t>(relAnchorOff_ & 63u)      << 26) |
		                                   (static_cast<uint64_t>(snap.lineOffset & 63u)    << 20) |
		                                   (static_cast<uint64_t>(aboveByte)                << 12) |
		                                   (static_cast<uint64_t>(aboveNext)                << 4)  |
		                                   (snap.b1 & 0x0Fu));
		const uint16_t pCol2D = mCol2D_.predict(ctx25 ^ bitP, PROB_HALF);
		lastCol2DActive_      = true;
///


		if (discourse_.hasActiveSignal()) {
			const uint16_t pDisc = discourse_.predictBit(snap);
			lastDiscActive_      = true;
			const int32_t l2D    = stretch(pCol2D);
			const int32_t lDisc  = stretch(pDisc);
			probs[E25_ColStruct] = squash((l2D + lDisc * 2) >> 1);
		} else {
			lastDiscActive_      = false;
			probs[E25_ColStruct] = pCol2D;
		}


//



//		if (!isTabularOrMarkupContext(snap) && discourse_.hasActiveSignal()) {
//			const uint16_t pDisc = discourse_.predictBit(snap);
//			lastDiscActive_      = true;
//			probs[E25_ColStruct] = clampProb(static_cast<int32_t>(
//			                                     (static_cast<uint32_t>(pCol2D) + static_cast<uint32_t>(pDisc) + 1u) >> 1));
//		} else {

//			lastDiscActive_      = false;
//			probs[E25_ColStruct] = pCol2D;
//		}
	}


/* 	// 2. E26_NumChrono: Canonical Numeric Pattern + Infobox Typed Value + Structural/UTF-8 Mode
	if (isExpertActive(mask, E26_NumChrono)) {
		const bool isInfoboxTyped = (snap.infoboxValType == InfoboxValType::DATE ||
		                             snap.infoboxValType == InfoboxValType::NUM);
		const bool isNumCtx = (numRunLen_ > 0) ||
		                      (snap.isoState > 0) ||
		                      isInfoboxTyped ||
		                      isNumericOrMathSym(snap.b1) ||
		                      (snap.activeBucket == Bucket::NUM_STRUCT_UTF8);
		if (isNumCtx) {
			uint32_t structMode = 0u;
			if (snap.inEscapeSeq)            structMode = 1u;
			else if (snap.inXmlTag)          structMode = 2u;
			else if (snap.inXmlEntity)       structMode = 3u;
			else if (snap.inWikiLinkPipe)    structMode = 4u;
			else if (snap.inWikiMarkup)      structMode = 5u;
			else if (snap.utf8Remaining > 0) structMode = 6u + (snap.utf8Remaining & 3u);
			else if (snap.isoState > 0)      structMode = 10u;

			const uint64_t ctx26 = hashCombine(0xE260u,
			                                   (static_cast<uint64_t>(snap.infoboxValType)     << 36) |
			                                   (static_cast<uint64_t>(numPattern_)             << 32) |
			                                   (static_cast<uint64_t>(snap.isoState)           << 28) |
			                                   (static_cast<uint64_t>(structMode)              << 24) |
			                                   (static_cast<uint64_t>(snap.bracketDepth & 7u)  << 21) |
			                                   (static_cast<uint64_t>(snap.pipeColIdx & 7u)    << 18) |
			                                   (static_cast<uint64_t>(numRunLen_ & 15u)        << 14) |
			                                   (static_cast<uint64_t>(snap.b1)                 << 6)  |
			                                   (snap.b2 & 0x3Fu));
			probs[E26_NumChrono] = mNumChrono_.predict(ctx26 ^ bitP, PROB_HALF);
		} else {
			probs[E26_NumChrono] = PROB_HALF;
		}
	} */
		// 2. E26_NumChrono: Canonical Numeric Pattern + Infobox Typed Value + Structural/UTF-8 + Prose Fallback
	if (isExpertActive(mask, E26_NumChrono)) {
		uint32_t structMode = 0u;
		if (snap.inEscapeSeq)            structMode = 1u;
		else if (snap.inXmlTag)          structMode = 2u;
		else if (snap.inXmlEntity)       structMode = 3u;
		else if (snap.inWikiLinkPipe)    structMode = 4u;
		else if (snap.inWikiMarkup)      structMode = 5u;
		else if (snap.utf8Remaining > 0) structMode = 6u + (snap.utf8Remaining & 3u);
		else if (snap.isoState > 0)      structMode = 10u;
		else                             structMode = 11u + (static_cast<uint32_t>(snap.activeBucket) & 3u);

		const uint64_t ctx26 = hashCombine(0xE260u,
		                                   (static_cast<uint64_t>(snap.infoboxValType)     << 36) |
		                                   (static_cast<uint64_t>(numPattern_)             << 32) |
		                                   (static_cast<uint64_t>(snap.isoState)           << 28) |
		                                   (static_cast<uint64_t>(structMode)              << 24) |
		                                   (static_cast<uint64_t>(snap.bracketDepth & 7u)  << 21) |
		                                   (static_cast<uint64_t>(snap.pipeColIdx & 7u)    << 18) |
		                                   (static_cast<uint64_t>(numRunLen_ & 15u)        << 14) |
		                                   (static_cast<uint64_t>(snap.b1)                 << 6)  |
		                                   (snap.b2 & 0x3Fu));
		probs[E26_NumChrono] = mNumChrono_.predict(ctx26 ^ bitP, PROB_HALF);
	}

// ============================================================================
// BLOCK 5 OF 8: TIER-1 BIT PREDICTIONS FOR E27 (BURST) & E28 (PPM-D+)
// ============================================================================
	// 3. E27_LocalBurst
	if (isExpertActive(mask, E27_LocalBurst) && burstTotalW_ > 0) {
		const uint16_t rawP = burstHeap_.predictBit(snap.bitIdx, snap.partialByte);
		const uint32_t conf = std::min<uint32_t>(burstTotalW_ * 6u, 64u);
		const uint16_t dirP = clampProb(static_cast<int32_t>(
		                                    ((64u - conf) * PROB_HALF + conf * rawP + 32u) >> 6));

		const uint64_t ctx27 = hashCombine(0xE270u,
		                                   (static_cast<uint64_t>(snap.activeBucket) << 16) |
		                                   (static_cast<uint64_t>(snap.b1)           << 8)  |
		                                   snap.partialByte);
				const uint16_t histP = mBurstHist_.predict(ctx27 ^ (static_cast<uint64_t>(snap.bitIdx) << 24), dirP);
		probs[E27_LocalBurst] = clampProb(static_cast<int32_t>(
		                                      (static_cast<uint32_t>(dirP) * 3u + static_cast<uint32_t>(histP) + 2u) >> 2));
	} else {
		probs[E27_LocalBurst] = PROB_HALF;
	}

	// 4. E28_PPMD (Order 0..5 Exclusion-Weighted)
	if (isExpertActive(mask, E28_PPMD) && ppmdTotalW_ > 0) {
		const uint16_t rawP = ppmdHeap_.predictBit(snap.bitIdx, snap.partialByte);
		const uint32_t conf = std::min<uint32_t>(ppmdTotalW_ * 4u, 64u);
		const uint16_t dirP = clampProb(static_cast<int32_t>(
		                                    ((64u - conf) * PROB_HALF + conf * rawP + 32u) >> 6));

		const uint64_t ctx28 = hashCombine(0xE280u,
		                                   (static_cast<uint64_t>(snap.activeBucket)  << 20) |
		                                   (static_cast<uint64_t>(snap.utf8Remaining) << 16) |
		                                   (static_cast<uint64_t>(snap.b1)            << 8)  |
		                                   snap.partialByte);
		const uint16_t histP = mPpmdHist_.predict(ctx28 ^ (static_cast<uint64_t>(snap.bitIdx) << 24), dirP);
		probs[E28_PPMD] = clampProb(static_cast<int32_t>(
		                                (static_cast<uint32_t>(dirP) * 3u + static_cast<uint32_t>(histP) + 2u) >> 2));
	} else {
		probs[E28_PPMD] = PROB_HALF;
	}
}

// ============================================================================
// BLOCK 6 OF 8: TIER-1 BIT-LEVEL UPDATES FOR E25 (2D + DISCOURSE) .. E28
// ============================================================================

inline void NewSigningsSquad::updateAll(int bit, const ContextSnapshot& snap) noexcept {
	const uint64_t mask = snap.activeExpertMask;
	if (isExpertActive(mask, E25_ColStruct)) {
		if (lastCol2DActive_) {
			mCol2D_.update(bit, 4);
		}
		if (lastDiscActive_) {
			discourse_.updateBit(bit, snap);
		}
	}
/* 	if (isExpertActive(mask, E26_NumChrono)) {
		const bool isInfoboxTyped = (snap.infoboxValType == InfoboxValType::DATE ||
		                             snap.infoboxValType == InfoboxValType::NUM);
		const bool isNumCtx = (numRunLen_ > 0) ||
		                      (snap.isoState > 0) ||
		                      isInfoboxTyped ||
		                      isNumericOrMathSym(snap.b1) ||
		                      (snap.activeBucket == Bucket::NUM_STRUCT_UTF8);
		if (isNumCtx) {
			mNumChrono_.update(bit, 4);
		}
	} */
		if (isExpertActive(mask, E26_NumChrono)) {
		mNumChrono_.update(bit, 4);
	}

	if (isExpertActive(mask, E27_LocalBurst) && burstTotalW_ > 0) {
		mBurstHist_.update(bit, 4);
	}
	if (isExpertActive(mask, E28_PPMD) && ppmdTotalW_ > 0) {
		mPpmdHist_.update(bit, 4);
	}
}
// ============================================================================
// BLOCK 7 OF 8: TIER-0 BYTEBITHEAP BUILDERS FOR E27 (BURST) & E28 (PPM-D+)
// ============================================================================
inline uint32_t NewSigningsSquad::ppmdContextHash(uint8_t order, const ContextSnapshot& snap) noexcept {
	switch (order) {
	case 1:
		return mix32(0x11110000u ^ snap.b1);
	case 2:
		return mix32(0x22220000u ^ (static_cast<uint32_t>(snap.b2) << 8) ^ snap.b1);
	case 3:
		return mix32(0x33330000u ^ (snap.last4Bytes & 0x00FFFFFFu));
	case 4:
		return mix32(0x44440000u ^ snap.last4Bytes);
	case 5:
	default:
		return static_cast<uint32_t>(mix64(0x5555000000000000ULL ^ (snap.last8Bytes & 0x000000FFFFFFFFFFULL)));
	}
}

inline void NewSigningsSquad::buildBurstHeap(const ContextSnapshot& snap) noexcept {
	burstByteW_.fill(0);
	burstTotalW_ = 0;
	if (2 > snap.bytePos) {
		burstHeap_.clear();
		return;
	}
	const uint32_t pairKey = (static_cast<uint32_t>(snap.b2) << 8) | snap.b1;
	int32_t idx = burstHeads_[pairKey];
	int hops = 0;
	while (idx >= 0 && 24 > hops) {
		const int32_t dist = burstPos_ - idx;
		if (0 >= dist || dist >= static_cast<int32_t>(BURST_WIN_SIZE)) break;
		const uint8_t nextByte = burstRing_[static_cast<size_t>(idx) & BURST_WIN_MASK];
		const uint32_t w = (512 > dist) ? 10u : ((4096 > dist) ? 6u : 3u);
		burstByteW_[nextByte] += w;
		burstTotalW_          += w;
		idx = burstPrev_[static_cast<size_t>(idx) & BURST_WIN_MASK];
		++hops;
	}
	if (burstTotalW_ > 0) {
		burstHeap_.buildFromWeights(burstByteW_);
	} else {
		burstHeap_.clear();
	}
}

inline void NewSigningsSquad::buildPpmdHeap(const ContextSnapshot& snap) noexcept {
	ppmdByteW_.fill(0);
	ppmdTotalW_ = 0;

	// Smooth PPM-D+ Interpolated Multi-Order Mixture (Order 0..5)
	constexpr std::array<uint32_t, 6> orderScale = {{ 1u, 3u, 9u, 27u, 72u, 160u }};
	const uint8_t maxOrd = (snap.bytePos >= 5) ? 5u : static_cast<uint8_t>(snap.bytePos);

	for (uint8_t ord = 1u; maxOrd >= ord; ++ord) {
		const uint32_t ctxH = ppmdContextHash(ord, snap);
		const size_t   off  = static_cast<size_t>(ctxH & PPMD_BUCKET_MASK) * PPMD_WAYS;

		for (size_t w = 0; PPMD_WAYS > w; ++w) {
			const PpmdSlot& s = ppmdBuckets_[off + w];
			if (s.count > 0 && s.order == ord && s.ctxHash == ctxH) {
				const uint32_t weight = static_cast<uint32_t>(s.count) * orderScale[ord];
				ppmdByteW_[s.sym] += weight;
				ppmdTotalW_       += weight;
			}
		}
	}

	// Order-0 background floor
	for (size_t sym = 0; 256u > sym; ++sym) {
		const uint32_t w = order0Counts_[sym];
		ppmdByteW_[sym] += w;
		ppmdTotalW_     += w;
	}

	ppmdHeap_.buildFromWeights(ppmdByteW_);
}
// ============================================================================
// BLOCK 8 OF 8: END-OF-BYTE DISCOURSE SYNC, PPM-D+, 64KB BURST & 2D LINE COMMIT
// ============================================================================
inline void NewSigningsSquad::insertPpmdSymbol(uint8_t order, uint32_t ctxHash, uint8_t sym) noexcept {
	const size_t off = static_cast<size_t>(ctxHash & PPMD_BUCKET_MASK) * PPMD_WAYS;
	size_t  victimWay = 0;
	uint8_t minCount  = 255u;
	for (size_t w = 0; PPMD_WAYS > w; ++w) {
		PpmdSlot& s = ppmdBuckets_[off + w];
		if (s.count > 0 && s.order == order && s.ctxHash == ctxHash && s.sym == sym) {
			if (250u > s.count) {
				++s.count;
			} else {
				for (size_t k = 0; PPMD_WAYS > k; ++k) {
					if (ppmdBuckets_[off + k].count > 1u) {
						ppmdBuckets_[off + k].count >>= 1;
					}
				}
			}
			return;
		}
		if (s.count == 0) {
			victimWay = w;
			minCount  = 0;
			break;
		}
		if (minCount > s.count) {
			minCount  = s.count;
			victimWay = w;
		}
	}
	PpmdSlot& dst = ppmdBuckets_[off + victimWay];
	dst.ctxHash = ctxHash;
	dst.sym     = sym;
	dst.count   = 1u;
	dst.order   = order;
}

inline void NewSigningsSquad::advanceByte(uint8_t completedByte, const ContextSnapshot& snap) noexcept {
	// 0. Advance DiscourseGrammarPlugin (X-Bar PhraseTreeStack + Article Entities)
	discourse_.advanceByte(completedByte, snap);

	// 1. Update E25 2D line buffer & relative structural offset
	if (completedByte == '\n') {
		prevLineLen_ = curLineLen_;
		if (prevLineLen_ > 0) {
			std::memcpy(prevLineBytes_.data(), curLineBytes_.data(), prevLineLen_);
		}
		curLineBytes_.fill(0);
		curLineLen_   = 0;
		relAnchorOff_ = 0;
		lineLeadHash_ = 0;
	} else {
		if (512u > curLineLen_) {
			curLineBytes_[curLineLen_++] = completedByte;
		}
		if (4u > snap.lineOffset) {
			lineLeadHash_ = static_cast<uint8_t>((lineLeadHash_ << 2) ^ (completedByte & 0x03u));
		}
		if (completedByte == '|' || completedByte == '<' || completedByte == '=') {
			relAnchorOff_ = 0;
		} else if (65535u > relAnchorOff_) {
			++relAnchorOff_;
		}
	}

	// 2. Update E26 canonical numeric pattern FSM
	if (isAsciiDigit(completedByte)) {
		if (numRunLen_ == 0) {
			firstDigit_  = completedByte;
			secondDigit_ = 0;
			if (snap.b1 == '$' || snap.b1 == 0xA3u || snap.b1 == 0xACu || snap.b1 == 0xA5u) {
				numPattern_ = NP_CURRENCY;
			} else {
				numPattern_ = NP_INT_SHORT;
			}
		} else if (numRunLen_ == 1) {
			secondDigit_ = completedByte;
			if (numPattern_ == NP_INT_SHORT &&
			        ((firstDigit_ == '1' && secondDigit_ == '9') ||
			         (firstDigit_ == '2' && secondDigit_ == '0'))) {
				numPattern_ = NP_YEAR_19_20;
			}
		} else if (numRunLen_ >= 4 && numPattern_ == NP_INT_SHORT) {
			numPattern_ = NP_INT_LONG;
		}
		if (250u > numRunLen_) ++numRunLen_;
	} else if (numRunLen_ > 0 &&
	           (completedByte == '.' || completedByte == ',' || completedByte == '-' ||
	            completedByte == ':' || completedByte == '/' || completedByte == 'T' ||
	            completedByte == 'Z')) {
		if (completedByte == '.')      numPattern_ = NP_DECIMAL;
		else if (completedByte == ',') numPattern_ = NP_THOUSANDS;
		else if (completedByte == '-') numPattern_ = NP_RANGE_DASH;
		else                           numPattern_ = NP_TIME_RATIO;
		if (250u > numRunLen_) ++numRunLen_;
	} else {
		numRunLen_   = 0;
		firstDigit_  = 0;
		secondDigit_ = 0;
		numPattern_  = NP_NONE;
	}

	// 3. Insert completedByte into E27 64KB sliding burst ring
	if (snap.bytePos >= 2) {
		const uint32_t pairKey = (static_cast<uint32_t>(snap.b2) << 8) | snap.b1;
		const size_t   slot    = static_cast<size_t>(burstPos_) & BURST_WIN_MASK;
		burstRing_[slot]       = completedByte;
		burstPrev_[slot]       = burstHeads_[pairKey];
		burstHeads_[pairKey]   = burstPos_;
		++burstPos_;
	}

	// 4. Insert completedByte into E28 Order 0..5 PPM-D+ tables
	++order0Counts_[completedByte];
	++order0Total_;
	if (order0Total_ >= 65536u) {
		order0Total_ = 0;
		for (size_t sym = 0; 256u > sym; ++sym) {
			order0Counts_[sym] = (order0Counts_[sym] >> 1) + 1u;
			order0Total_ += order0Counts_[sym];
		}
	}
	const uint8_t maxOrd = (snap.bytePos >= 5) ? 5u : static_cast<uint8_t>(snap.bytePos);
	for (uint8_t ord = 1; maxOrd >= ord; ++ord) {
		const uint32_t ctxH = ppmdContextHash(ord, snap);
		insertPpmdSymbol(ord, ctxH, completedByte);
	}
}

} // namespace v9plus
