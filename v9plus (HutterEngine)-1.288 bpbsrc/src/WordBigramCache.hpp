// ============================================================================
// BLOCK 1 OF 6: HEADER & STREAMLINED CLASS DECLARATION 
// ============================================================================
#pragma once

#include "CoreTypes.hpp"
#include "BitHistoryTable.hpp"
#include "ByteBitHeap.hpp"
#include "ParserFSM.hpp"
#include "WikiPreTransform.hpp"
#include "ProperNounLexicon.hpp" // <-- ADD
#include <array>
#include <vector>
#include <string_view>
#include <cstdint>
#include <cstring>
#include <algorithm>

namespace v9plus {


class WordBigramCacheExpert {
public:
	static constexpr size_t   NUM_BUCKETS_CACHE = 262144; // 256K buckets x 4 ways
	static constexpr uint32_t BUCKET_MASK       = NUM_BUCKETS_CACHE - 1;
	static constexpr size_t   SKIP_BUCKETS      = 65536;  // 64K skip-1 bigram buckets x 4 ways
	static constexpr uint32_t SKIP_MASK         = SKIP_BUCKETS - 1;
	static constexpr size_t   STEM_BUCKETS      = 131072; // 128K lemma/stem buckets x 4 ways
	static constexpr uint32_t STEM_MASK         = STEM_BUCKETS - 1;
	static constexpr size_t   TOPIC_BUCKETS     = 65536;  // 64K page-topic buckets x 4 ways
	static constexpr uint32_t TOPIC_MASK        = TOPIC_BUCKETS - 1;
	static constexpr size_t   POS_BUCKETS       = 4096;   // 4K syntactic states x 12 ways
	static constexpr uint32_t POS_MASK          = POS_BUCKETS - 1;
	static constexpr size_t   BOUNDARY_BUCKETS  = 8192;   // 8K suffix+POS boundary states x 8 ways
	static constexpr uint32_t BOUNDARY_MASK     = BOUNDARY_BUCKETS - 1;

	static constexpr size_t   WAYS_PER_BUCKET   = 4;
	static constexpr size_t   POS_WAYS          = 12;
	static constexpr size_t   BOUNDARY_WAYS     = 8;
	static constexpr size_t   RECENCY_RING_SIZE = 512;
	static constexpr size_t   MAX_WORD_LEN      = 24;
	static constexpr size_t   MAX_CANDIDATES    = 32;

	WordBigramCacheExpert()
		: bigramBuckets_(NUM_BUCKETS_CACHE * WAYS_PER_BUCKET),
		  trigramBuckets_(NUM_BUCKETS_CACHE * WAYS_PER_BUCKET),
		  skipBigramBuckets_(SKIP_BUCKETS * WAYS_PER_BUCKET),
		  stemBuckets_(STEM_BUCKETS * WAYS_PER_BUCKET),
		  topicBuckets_(TOPIC_BUCKETS * WAYS_PER_BUCKET),
		  posBuckets_(POS_BUCKETS * POS_WAYS),
		  boundaryBuckets_(BOUNDARY_BUCKETS * BOUNDARY_WAYS),
		  mCacheHist_(19)
	{
		reset();
	}

	void reset() noexcept;
	void prepareByte(const ContextSnapshot& snap) noexcept;
	uint16_t predictBit(const ContextSnapshot& snap) noexcept;
	void advanceByte(uint8_t completedByte, const ContextSnapshot& snap) noexcept;

private:
	struct CacheEntry {
		uint32_t     keyHash  = 0;
		uint16_t     count    = 0;
		uint8_t      len      = 0;
		WordCategory category = WordCategory::NONE;
		std::array<uint8_t, MAX_WORD_LEN> bytes{};
	};

	struct RecencyEntry {
		uint8_t      len      = 0;
		WordCategory category = WordCategory::NONE;
		PosTag       pos      = PosTag::UNK;
		bool         titleCap = false;
		uint32_t     stemHash = 0;
		std::array<uint8_t, MAX_WORD_LEN> bytes{};
	};

	struct Candidate {
		std::array<uint8_t, MAX_WORD_LEN> bytes{};
		uint8_t      len      = 0;
		WordCategory category = WordCategory::NONE;
		uint32_t     weight   = 0;
		bool         active   = false;
	};

	std::vector<CacheEntry> bigramBuckets_;
	std::vector<CacheEntry> trigramBuckets_;
	std::vector<CacheEntry> skipBigramBuckets_;
	std::vector<CacheEntry> stemBuckets_;
	std::vector<CacheEntry> topicBuckets_;
	std::vector<CacheEntry> posBuckets_;
	std::vector<CacheEntry> boundaryBuckets_;
	BitHistoryTable         mCacheHist_;

	std::array<RecencyEntry, RECENCY_RING_SIZE> recencyRing_{};
	size_t   recencyHead_  = 0;
	size_t   recencyCount_ = 0;

	std::array<uint8_t, MAX_WORD_LEN> curWordBuf_{};
	size_t   curWordLen_              = 0;
	uint32_t lastWordLowerHash_       = 0;
	uint32_t lastWordStemHash_        = 0;
	uint32_t prevWordStemHash_        = 0;

	uint16_t lastWordSuffix2_         = 0;
	uint8_t  lastWordLenBin_          = 0;
	uint8_t  lastWordFlags_           = 0;
	bool     inEscTag_                = false;

	uint32_t onsetBigramBucket_       = 0;
	uint32_t onsetTrigramBucket_      = 0;
	uint32_t onsetSkipBigramBucket_   = 0;
	uint32_t onsetStemBucket_         = 0;
	uint32_t onsetTopicBucket_        = 0;
	uint32_t onsetPosBucket_          = 0;

	uint32_t onsetBigramKey_          = 0;
	uint32_t onsetTrigramKey_         = 0;
	uint32_t onsetSkipBigramKey_      = 0;
	uint32_t onsetStemKey_            = 0;
	uint32_t onsetTopicKey_           = 0;
	uint32_t onsetPosKey_             = 0;
	uint32_t lastBoundaryTemplateKey_ = 0;

	std::array<Candidate, MAX_CANDIDATES> cands_{};
	size_t   candCount_           = 0;
	bool     hasActiveCandidates_ = false;
	uint32_t totalCandWeight_     = 0;

	std::array<uint32_t, 256> byteWeights_{};
	ByteBitHeap               bitHeap_{};

	std::array<uint64_t, 8> bitCtxHistory_{};
	std::array<uint16_t, 8> bitRawHistory_{};
	uint8_t                 bitFiredMask_ = 0;

	static bool     isWordChar(uint8_t c, bool midWord) noexcept;
	static uint32_t bigramBucket(uint32_t keyHash) noexcept     {
		return keyHash & BUCKET_MASK;
	}
	static uint32_t trigramBucket(uint32_t keyHash) noexcept    {
		return keyHash & BUCKET_MASK;
	}
	static uint32_t skipBigramBucket(uint32_t keyHash) noexcept {
		return keyHash & SKIP_MASK;
	}
	static uint32_t stemBucket(uint32_t keyHash) noexcept       {
		return keyHash & STEM_MASK;
	}
	static uint32_t topicBucket(uint32_t keyHash) noexcept      {
		return keyHash & TOPIC_MASK;
	}
	static uint32_t posBucket(uint32_t keyHash) noexcept        {
		return keyHash & POS_MASK;
	}
	static uint32_t computeSimpleStemHash(const uint8_t* buf, size_t len) noexcept;
	static bool     isKnownAbbreviation(const uint8_t* buf, size_t len) noexcept;

	void addOrMergeCandidate(const uint8_t* data, uint8_t len, WordCategory cat, uint32_t w) noexcept;
	void addOrMergeCandidate(const CacheEntry& e, uint32_t mult) noexcept;
	void injectChronoAndAbbrevPriors(const ContextSnapshot& snap) noexcept;
	void buildOnsetCandidates(const ContextSnapshot& snap) noexcept;

	void recoverPrefixFromCachesAndRecency(const ContextSnapshot& snap) noexcept;
	void applyContextualRolePriors(const ContextSnapshot& snap) noexcept;
	uint32_t computeBoundaryTemplateKey(const ContextSnapshot& snap) const noexcept;
	void applyBoundaryTemplateWeights(const ContextSnapshot& snap) noexcept;
	void recordBoundaryTemplateByte(uint8_t byte) noexcept;
	void rebuildByteHeap(const ContextSnapshot& snap) noexcept;
	void insertEntry(std::vector<CacheEntry>& table, size_t ways, uint32_t bucketIdx,
	                 uint32_t keyHash, uint16_t initBoost, WordCategory cat) noexcept;
	void commitCompletedWord(const ContextSnapshot& snap) noexcept;
};

// ============================================================================
// BLOCK 2 OF 6: RESET, BYTEBITHEAP REBUILD & PREPAREBYTE
// ============================================================================
inline void WordBigramCacheExpert::reset() noexcept {
	std::fill(bigramBuckets_.begin(),     bigramBuckets_.end(),     CacheEntry{});
	std::fill(trigramBuckets_.begin(),    trigramBuckets_.end(),    CacheEntry{});
	std::fill(skipBigramBuckets_.begin(), skipBigramBuckets_.end(), CacheEntry{});
	std::fill(stemBuckets_.begin(),       stemBuckets_.end(),       CacheEntry{});
	std::fill(topicBuckets_.begin(),      topicBuckets_.end(),      CacheEntry{});
	std::fill(posBuckets_.begin(),        posBuckets_.end(),        CacheEntry{});
	std::fill(boundaryBuckets_.begin(),   boundaryBuckets_.end(),   CacheEntry{});
	mCacheHist_.reset();

	recencyRing_.fill(RecencyEntry{});
	recencyHead_             = 0;
	recencyCount_            = 0;
	curWordBuf_.fill(0);
	curWordLen_              = 0;
	lastWordLowerHash_       = 0;
	lastWordStemHash_        = 0;
	prevWordStemHash_        = 0;

	lastWordSuffix2_         = 0;
	lastWordLenBin_          = 0;
	lastWordFlags_           = 0;
	inEscTag_                = false;

	onsetBigramBucket_       = 0;
	onsetTrigramBucket_      = 0;
	onsetSkipBigramBucket_   = 0;
	onsetStemBucket_         = 0;
	onsetTopicBucket_        = 0;
	onsetPosBucket_          = 0;
	onsetBigramKey_          = 0;
	onsetTrigramKey_         = 0;
	onsetSkipBigramKey_      = 0;
	onsetStemKey_            = 0;
	onsetTopicKey_           = 0;
	onsetPosKey_             = 0;
	lastBoundaryTemplateKey_ = 0;

	cands_.fill(Candidate{});
	candCount_               = 0;
	hasActiveCandidates_     = false;
	totalCandWeight_         = 0;
	byteWeights_.fill(0);
	bitHeap_.clear();
	bitCtxHistory_.fill(0);
	bitRawHistory_.fill(PROB_HALF);
	bitFiredMask_            = 0;
}

inline void WordBigramCacheExpert::rebuildByteHeap(const ContextSnapshot& snap) noexcept {
	byteWeights_.fill(0);
	hasActiveCandidates_ = false;
	totalCandWeight_     = 0;
	const size_t pos = curWordLen_;

	uint32_t endOfWordWeight = 0;
	for (size_t i = 0; i < candCount_; ++i) {
		const Candidate& c = cands_[i];
		if (!c.active || c.weight == 0 || pos > c.len) continue;

		if (c.len > pos) {
			byteWeights_[c.bytes[pos]] += c.weight;
			totalCandWeight_           += c.weight;
			hasActiveCandidates_        = true;
		} else {
			endOfWordWeight += c.weight;
		}
	}

	if (endOfWordWeight > 0) {
		if (pos > 0 && isKnownAbbreviation(curWordBuf_.data(), pos)) {
			const uint32_t wDot   = (endOfWordWeight * 12u) >> 4;
			const uint32_t wSpace = (endOfWordWeight * 3u)  >> 4;
			byteWeights_['.'] += wDot;
			byteWeights_[' '] += wSpace;
			byteWeights_[','] += (endOfWordWeight - (wDot + wSpace));
		} else if (snap.inWikiMarkup) {
			const uint32_t wSpace = (endOfWordWeight * 8u) >> 4;
			const uint32_t wPipe  = (endOfWordWeight * 4u) >> 4;
			const uint32_t wBrk   = (endOfWordWeight * 2u) >> 4;
			byteWeights_[' '] += wSpace;
			byteWeights_['|'] += wPipe;
			byteWeights_[']'] += wBrk;
			byteWeights_[','] += (endOfWordWeight - (wSpace + wPipe + wBrk));
		} else {
			const uint32_t wSpace = (endOfWordWeight * 11u) >> 4;
			const uint32_t wComma = (endOfWordWeight * 2u)  >> 4;
			const uint32_t wDot   = (endOfWordWeight * 2u)  >> 4;
			byteWeights_[' ']  += wSpace;
			byteWeights_[',']  += wComma;
			byteWeights_['.']  += wDot;
			byteWeights_['\n'] += (endOfWordWeight - (wSpace + wComma + wDot));
		}
		totalCandWeight_    += endOfWordWeight;
		hasActiveCandidates_ = true;
	}


	if (!hasActiveCandidates_) {
		byteWeights_[' ']  = 4u;
		byteWeights_['e']  = 2u;
		byteWeights_['t']  = 2u;
		byteWeights_['a']  = 2u;
		byteWeights_['o']  = 2u;
		byteWeights_['\n'] = 1u;
		totalCandWeight_     = 1;
		hasActiveCandidates_ = true;
	}
	bitHeap_.buildFromWeights(byteWeights_);
}


inline void WordBigramCacheExpert::prepareByte(const ContextSnapshot& snap) noexcept {
	bitFiredMask_ = 0;

	if (inEscTag_ || snap.inEscapeSeq) {
		hasActiveCandidates_ = false;
		totalCandWeight_     = 0;
		bitHeap_.clear();
		return;
	}

	if (snap.atWordStart && !snap.atDelimiter) {
		curWordLen_ = 0;
		onsetBigramKey_ = (snap.prevWordHash != 0)
		                  ? mix32(snap.prevWordHash ^ (static_cast<uint32_t>(snap.prevPos) * 0x9e3779b9u))
		                  : 0;
		onsetBigramBucket_ = bigramBucket(onsetBigramKey_);
		onsetTrigramKey_ = (snap.prev2WordHash != 0 && snap.prevWordHash != 0)
		                   ? mix32(snap.prev2WordHash ^ mix32(snap.prevWordHash))
		                   : 0;
		onsetTrigramBucket_ = trigramBucket(onsetTrigramKey_);
		onsetSkipBigramKey_ = (snap.prev2WordHash != 0)
		                      ? mix32(snap.prev2WordHash ^ (static_cast<uint32_t>(snap.prevPos) * 0x27d4eb2fu))
		                      : 0;
		onsetSkipBigramBucket_ = skipBigramBucket(onsetSkipBigramKey_);
		onsetStemKey_ = (lastWordStemHash_ != 0)
		                ? mix32(lastWordStemHash_ ^
		                        (static_cast<uint32_t>(snap.prevPos) << 8) ^
		                        (snap.subjectIsPlural ? 0x55AA55AAu : 0u))
		                : 0;
		onsetStemBucket_ = stemBucket(onsetStemKey_);
		onsetTopicKey_ = (snap.pageTopicHash != 0)
		                 ? mix32(snap.pageTopicHash ^ (static_cast<uint32_t>(snap.prevPos) * 0x85ebca6bu))
		                 : 0;
		onsetTopicBucket_ = topicBucket(onsetTopicKey_);
		onsetPosKey_ = mix32(
		                   (static_cast<uint32_t>(snap.prevPos)            << 12) |
		                   (static_cast<uint32_t>(snap.prev2Pos)           << 6)  |
		                   (static_cast<uint32_t>(snap.sentenceStart)      << 5)  |
		                   (static_cast<uint32_t>(snap.inWikiMarkup)       << 4)  |
		                   (static_cast<uint32_t>(snap.clauseHasVerb)      << 3)  |
		                   (static_cast<uint32_t>(snap.subjectIsPlural)    << 2)  |
		                   (static_cast<uint32_t>(snap.inProperNounPhrase) << 1)  |
		                   static_cast<uint32_t>(snap.inInfobox));
		onsetPosBucket_ = posBucket(onsetPosKey_);
		buildOnsetCandidates(snap);
		applyContextualRolePriors(snap);
	} else if (snap.atDelimiter || (!snap.atWordStart && curWordLen_ == 0)) {
		candCount_           = 0;
		hasActiveCandidates_ = false;
		totalCandWeight_     = 0;
		byteWeights_.fill(0);
/* 		applyBoundaryTemplateWeights(snap);
		if (hasActiveCandidates_) {
			bitHeap_.buildFromWeights(byteWeights_);
		} else {
			bitHeap_.clear();
		}
		return; */
				applyBoundaryTemplateWeights(snap);
		if (!hasActiveCandidates_) {
			byteWeights_[' ']  = 6u;
			byteWeights_[',']  = 1u;
			byteWeights_['.']  = 1u;
			totalCandWeight_     = 4u;
			hasActiveCandidates_ = true;
		}
		bitHeap_.buildFromWeights(byteWeights_);
		return;

	} else if (curWordLen_ >= 1) {
		bool anyActive = false;
		for (size_t i = 0; i < candCount_; ++i) {
			if (cands_[i].active && cands_[i].weight > 0 && curWordLen_ <= cands_[i].len) {
				anyActive = true;
				break;
			}
		}
		if (!anyActive && curWordLen_ < MAX_WORD_LEN) {
			recoverPrefixFromCachesAndRecency(snap);
			applyContextualRolePriors(snap);
		}
	}
	rebuildByteHeap(snap);
}
// ============================================================================
// BLOCK 3 OF 6: PREDICTBIT, ADVANCEBYTE & FAST STEM HASHER
// ============================================================================
inline uint16_t WordBigramCacheExpert::predictBit(const ContextSnapshot& snap) noexcept {
	if (!hasActiveCandidates_ || totalCandWeight_ == 0) return PROB_HALF;
	const uint16_t rawP = bitHeap_.predictBit(snap.bitIdx, snap.partialByte);
	uint32_t conf = std::min<uint32_t>(totalCandWeight_ * 8u, 64u);
	if (curWordLen_ == 0 && totalCandWeight_ < 4u) {
		conf >>= 1;
	}
	const uint16_t directP = clampProb(static_cast<int32_t>(
	                                       ((64u - conf) * PROB_HALF + conf * rawP + 32u) >> 6));
	const uint64_t ctx = hashCombine(0xE320u,
	                                 (static_cast<uint64_t>(snap.activeBucket)       << 20) |
	                                 (static_cast<uint64_t>(snap.prevCategory)       << 16) |
	                                 (static_cast<uint64_t>(curWordLen_ == 0)        << 15) |
	                                 (static_cast<uint64_t>(snap.clauseHasVerb)      << 14) |
	                                 (static_cast<uint64_t>(snap.inProperNounPhrase) << 13) |
	                                 (static_cast<uint64_t>(snap.bitIdx)             << 8)  |
	                                 snap.partialByte);
	const uint16_t histP = mCacheHist_.predict(ctx, directP);
	if (snap.bitIdx < 8u) {
		bitCtxHistory_[snap.bitIdx] = ctx;
		bitRawHistory_[snap.bitIdx] = directP;
		bitFiredMask_ |= static_cast<uint8_t>(1u << snap.bitIdx);
	}
	const uint32_t blended = (static_cast<uint32_t>(directP) * 3u + static_cast<uint32_t>(histP) + 2u) >> 2;
	return clampProb(static_cast<int32_t>(blended));
}
inline void WordBigramCacheExpert::advanceByte(uint8_t completedByte, const ContextSnapshot& snap) noexcept {
	if (bitFiredMask_ != 0 && totalCandWeight_ > 1u) {
		for (uint8_t b = 0; b < 8u; ++b) {
			if ((bitFiredMask_ & (1u << b)) != 0) {
				const int bit = (completedByte >> (7u - b)) & 1;
				mCacheHist_.predict(bitCtxHistory_[b], bitRawHistory_[b]);
				mCacheHist_.update(bit, 4);
			}
		}
	}
	bitFiredMask_ = 0;


	if (inEscTag_) {
		inEscTag_            = false;
		curWordLen_          = 0;
		candCount_           = 0;
		hasActiveCandidates_ = false;
		bitHeap_.clear();
		// If 0xFE 0xFF (Title-case word prefix), stay in escape state for the 3rd byte!
		//if (completedByte == WikiPreTransform::OP_WORD_TITLE) {
		//	inEscTag_ = true;
		//}
		return;
	}



	if (completedByte == WikiPreTransform::ESC_BYTE) {
		if (curWordLen_ > 0) {
			commitCompletedWord(snap);
		}
		inEscTag_            = true;
		curWordLen_          = 0;
		candCount_           = 0;
		hasActiveCandidates_ = false;
		bitHeap_.clear();
		return;
	}
	if (isWordChar(completedByte, curWordLen_ > 0)) {
		for (size_t i = 0; i < candCount_; ++i) {
			Candidate& c = cands_[i];
			if (!c.active) continue;
			if (curWordLen_ >= c.len || c.bytes[curWordLen_] != completedByte) {
				c.active = false;
			}
		}
		if (curWordLen_ < MAX_WORD_LEN) {
			curWordBuf_[curWordLen_] = completedByte;
		}
		++curWordLen_;
///
		
	} else {
		if (!snap.inEscapeSeq) {
			recordBoundaryTemplateByte(completedByte);
		}
		if (curWordLen_ > 0 && !snap.inXmlTag && !snap.inXmlEntity) {
			commitCompletedWord(snap);
		}
		curWordLen_          = 0;

		
///		
		
		candCount_           = 0;
		hasActiveCandidates_ = false;
		bitHeap_.clear();
	}
}
inline bool WordBigramCacheExpert::isWordChar(uint8_t c, bool midWord) noexcept {
	return (c >= 'A' && c <= 'Z') ||
	       (c >= 'a' && c <= 'z') ||
	       (c >= '0' && c <= '9') ||
	       (c >= 0x80u && c != WikiPreTransform::ESC_BYTE) ||
	       (c == 0x27u && midWord);
}

inline bool WordBigramCacheExpert::isKnownAbbreviation(const uint8_t* buf, size_t len) noexcept {
	if (len < 2 || len > 8) return false;
		static constexpr std::array<std::string_view, 52> ABBREVS_LC = {{

		"al", "approx", "ca", "capt", "cf", "cit", "co", "col", "comp", "corp",
		"dept", "dr", "ed", "eds", "eg", "est", "etc", "ff", "fig", "fl",
		"gen", "gov", "hon", "ibid", "ie", "inc", "jr", "loc", "lt", "ltd",
		"maj", "mr", "mrs", "ms", "no", "op", "pp", "pres", "prof", "rep",
		"rev", "sc", "sen", "seq", "sgt", "sr", "st", "suppl", "trans", "univ",
		"viz", "vol"
	}};
	std::array<char, 8> lc{};
	for (size_t i = 0; i < len; ++i) {
		lc[i] = static_cast<char>(toAsciiLower(buf[i]));
	}
	std::string_view sv(lc.data(), len);
	if (sv == "vs") return true;
	auto it = std::lower_bound(ABBREVS_LC.begin(), ABBREVS_LC.end(), sv);
	return (it != ABBREVS_LC.end() && *it == sv);
}


inline uint32_t WordBigramCacheExpert::computeSimpleStemHash(const uint8_t* buf, size_t len) noexcept {
	if (len < 4) return 0;
	std::array<uint8_t, MAX_WORD_LEN> lc{};
	const size_t n = std::min<size_t>(len, MAX_WORD_LEN);
	for (size_t i = 0; i < n; ++i) {
		lc[i] = toAsciiLower(buf[i]);
	}
	size_t stemEnd = n;
	if (n >= 6 && (std::memcmp(lc.data() + n - 4, "tion", 4) == 0 ||
	               std::memcmp(lc.data() + n - 4, "sion", 4) == 0 ||
	               std::memcmp(lc.data() + n - 4, "ment", 4) == 0 ||
	               std::memcmp(lc.data() + n - 4, "ness", 4) == 0)) {
		stemEnd -= 4;
	} else if (n >= 5 && (std::memcmp(lc.data() + n - 3, "ing", 3) == 0 ||
	                      std::memcmp(lc.data() + n - 3, "ous", 3) == 0 ||
	                      std::memcmp(lc.data() + n - 3, "ive", 3) == 0)) {
		stemEnd -= 3;
	} else if (n >= 4 && ((lc[n - 2] == 'e' && (lc[n - 1] == 'd' || lc[n - 1] == 'r' || lc[n - 1] == 's')) ||
	                      (lc[n - 2] == 'l' && lc[n - 1] == 'y'))) {
		stemEnd -= 2;
	} else if (lc[n - 1] == 's' && lc[n - 2] != 's') {
		stemEnd -= 1;
	}
	if (stemEnd < 3) return 0;
	uint32_t h = 0x811C9DC5u;
	for (size_t i = 0; i < stemEnd; ++i) {
		h = mix32((h ^ lc[i]) + static_cast<uint32_t>(i * 0x9E3779B9u));
	}
	return h;
}
// ============================================================================
// BLOCK 4 OF 6: CANDIDATE MERGER & STREAMLINED ONSET BUILDER
// ============================================================================
inline void WordBigramCacheExpert::addOrMergeCandidate(
    const uint8_t* data, uint8_t len, WordCategory cat, uint32_t w) noexcept
{
	if (w == 0 || len == 0) return;
	const uint8_t b0 = data[0];
	for (size_t i = 0; i < candCount_; ++i) {
		if (cands_[i].len == len &&
		        cands_[i].bytes[0] == b0 &&
		        std::memcmp(cands_[i].bytes.data(), data, len) == 0) {
			cands_[i].weight += w;
			if (cands_[i].category == WordCategory::NONE && cat != WordCategory::NONE) {
				cands_[i].category = cat;
			}
			return;
		}
	}
	if (candCount_ < MAX_CANDIDATES) {
		Candidate& c = cands_[candCount_++];
		c.bytes.fill(0);
		std::memcpy(c.bytes.data(), data, len);
		c.len      = len;
		c.category = cat;
		c.weight   = w;
		c.active   = true;
	} else {
		size_t minIdx = 0;
		for (size_t i = 1; i < MAX_CANDIDATES; ++i) {
			if (cands_[i].weight < cands_[minIdx].weight) minIdx = i;
		}
		if (w > cands_[minIdx].weight) {
			Candidate& c = cands_[minIdx];
			c.bytes.fill(0);
			std::memcpy(c.bytes.data(), data, len);
			c.len      = len;
			c.category = cat;
			c.weight   = w;
			c.active   = true;
		}
	}
}

inline void WordBigramCacheExpert::addOrMergeCandidate(const CacheEntry& e, uint32_t mult) noexcept {
	if (e.count == 0 || e.len == 0) return;
	addOrMergeCandidate(e.bytes.data(), e.len, e.category, static_cast<uint32_t>(e.count) * mult);
}

inline void WordBigramCacheExpert::injectChronoAndAbbrevPriors(const ContextSnapshot& snap) noexcept {
	static constexpr std::array<std::string_view, 31> CHRONO_TOKENS = {{
		"January", "February", "March", "April", "May", "June",
		"July", "August", "September", "October", "November", "December",
		"Jan", "Feb", "Mar", "Apr", "Jun", "Jul", "Aug", "Sep", "Sept", "Oct", "Nov", "Dec",
		"Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"
	}};
	static constexpr std::array<std::string_view, 18> TITLE_ABBREVS = {{
		"Mr", "Mrs", "Ms", "Dr", "Prof", "St", "Rev", "Gen", "Col",
		"Maj", "Capt", "Lt", "Sgt", "Gov", "Sen", "Rep", "Pres", "Hon"
	}};
	static constexpr std::array<std::string_view, 15> TEXT_ABBREVS = {{
		"vs", "etc", "al", "cf", "eg", "ie", "approx", "ca",
		"dept", "est", "fig", "inc", "ltd", "no", "vol"
	}};

	const bool isDateCtx = (snap.infoboxValType == InfoboxValType::DATE) ||
	                       (snap.prevPos == PosTag::PREP_IN) ||
	                       (snap.prevPos == PosTag::PREP) ||
	                       (snap.prevPos == PosTag::PREP_OF);
	const bool isCapCtx  = snap.sentenceStart || snap.inProperNounPhrase ||
	                       (snap.wordShape == WordShape::TITLE);

	if (isDateCtx || isCapCtx) {
		const uint32_t monthW = (snap.infoboxValType == InfoboxValType::DATE) ? 6u : (isDateCtx ? 4u : 2u);
		for (size_t i = 0; i < 12u; ++i) {
			std::string_view m = CHRONO_TOKENS[i];
			addOrMergeCandidate(reinterpret_cast<const uint8_t*>(m.data()),
			                    static_cast<uint8_t>(m.size()), WordCategory::NOUN, monthW);
		}
		if (snap.infoboxValType == InfoboxValType::DATE || snap.inInfobox) {
			for (size_t i = 12u; i < 24u; ++i) {
				std::string_view m = CHRONO_TOKENS[i];
				addOrMergeCandidate(reinterpret_cast<const uint8_t*>(m.data()),
				                    static_cast<uint8_t>(m.size()), WordCategory::NOUN, 3u);
			}
		}
		if (isDateCtx) {
			for (size_t i = 24u; i < CHRONO_TOKENS.size(); ++i) {
				std::string_view d = CHRONO_TOKENS[i];
				addOrMergeCandidate(reinterpret_cast<const uint8_t*>(d.data()),
				                    static_cast<uint8_t>(d.size()), WordCategory::NOUN, 2u);
			}
		}
	}

	// 1. Exact bigram-triggered Latin & bibliographic second words ("et al", "de facto", "in vitro", etc.)
	auto hashLit = [](std::string_view s) constexpr noexcept -> uint32_t {
		uint32_t h = 0x811C9DC5u;
		for (char c : s) {
			h = mix32(h ^ static_cast<uint8_t>(c));
		}
		return h;
	};
	if (lastWordLowerHash_ != 0) {
		auto addLatin = [&](std::string_view w, uint32_t weight) noexcept {
			addOrMergeCandidate(reinterpret_cast<const uint8_t*>(w.data()),
			                    static_cast<uint8_t>(w.size()), WordCategory::NONE, weight);
		};
		if (lastWordLowerHash_ == hashLit("et")) {
			addLatin("al", 8u);
		} else if (lastWordLowerHash_ == hashLit("de")) {
			addLatin("facto", 6u);
			addLatin("jure", 5u);
		} else if (lastWordLowerHash_ == hashLit("in")) {
			addLatin("vivo", 5u);
			addLatin("vitro", 5u);
			addLatin("situ", 4u);
		} else if (lastWordLowerHash_ == hashLit("ad")) {
			addLatin("hoc", 6u);
		} else if (lastWordLowerHash_ == hashLit("per")) {
			addLatin("se", 6u);
			addLatin("capita", 5u);
		} else if (lastWordLowerHash_ == hashLit("vice")) {
			addLatin("versa", 7u);
		} else if (lastWordLowerHash_ == hashLit("bona")) {
			addLatin("fide", 6u);
		} else if (lastWordLowerHash_ == hashLit("op") || lastWordLowerHash_ == hashLit("loc")) {
			addLatin("cit", 7u);
		}
	}

	// 2. Metric / scientific units right after a numeric token ("10 km", "50 mg", "2.4 GHz")
	if ((isAsciiDigit(snap.b2) || snap.infoboxValType == InfoboxValType::NUM) && candCount_ < 28u) {
		static constexpr std::array<std::string_view, 14> UNITS = {{
			"km", "cm", "mm", "kg", "mg", "ml", "kHz", "MHz", "GHz", "kW", "MW", "GW", "pH", "Hz"
		}};
		for (std::string_view u : UNITS) {
			addOrMergeCandidate(reinterpret_cast<const uint8_t*>(u.data()),
			                    static_cast<uint8_t>(u.size()), WordCategory::NOUN, 3u);
		}
	}

	// 3. All-Caps Acronyms, ISO Countries, Degrees, Computing & Science (only in UPPER / Infobox / XML)
	if ((snap.wordShape == WordShape::UPPER || snap.inInfobox) && candCount_ < 28u) {
		static constexpr std::string_view UPPER_DOMAIN_TOKENS[] = {
			// Global Orgs, Chronology & Media
			"USA", "USSR", "NATO", "UEFA", "FIFA", "UNESCO", "NASA", "FBI", "CIA",
			"BBC", "CNN", "NBC", "CBS", "ABC", "ISBN", "ISSN", "UTC", "GMT",
			"BCE", "CE", "BC", "AD", "WWII", "WWI", "GDP", "UN", "EU", "UK", "US",
			// Major ISO 3166 Countries & Currencies
			"IN", "CN", "JP", "DE", "FR", "IT", "ES", "CA", "AU", "BR", "RU", "KR", "NZ",
			"USD", "EUR", "GBP", "JPY", "CAD", "AUD",
			// Academic Degrees
			"BA", "BS", "BSc", "MA", "MS", "MSc", "MBA", "MD", "PhD",
			// Computing & Web Protocols
			"AI", "OS", "PC", "CPU", "GPU", "RAM", "ROM", "USB",
			"HTML", "XML", "CSS", "SQL", "API", "URL", "HTTP", "TCP", "IP", "LAN",
			// Science & Chemistry
			"DNA", "RNA", "ATP", "ADP", "CO2", "H2O", "NO2", "O2", "N2"
		};

		for (std::string_view tok : UPPER_DOMAIN_TOKENS) {
			if (candCount_ >= MAX_CANDIDATES) break;
			addOrMergeCandidate(reinterpret_cast<const uint8_t*>(tok.data()),
			                    static_cast<uint8_t>(tok.size()), WordCategory::NOUN, 2u);
		}
	}

	// 4. Title-case Honorifics vs. Lowercase Bibliographic Abbreviations
	if (isCapCtx && candCount_ < 26u) {
		for (std::string_view ab : TITLE_ABBREVS) {
			if (candCount_ >= MAX_CANDIDATES) break;
			addOrMergeCandidate(reinterpret_cast<const uint8_t*>(ab.data()),
			                    static_cast<uint8_t>(ab.size()), WordCategory::NOUN, 2u);
		}
	} else if (!isCapCtx && candCount_ < 26u) {
		for (std::string_view ab : TEXT_ABBREVS) {
			if (candCount_ >= MAX_CANDIDATES) break;
			addOrMergeCandidate(reinterpret_cast<const uint8_t*>(ab.data()),
			                    static_cast<uint8_t>(ab.size()), WordCategory::NONE, 2u);
		}
		addOrMergeCandidate(reinterpret_cast<const uint8_t*>("ibid"), 4u, WordCategory::NONE, 2u);
	}
}


inline void WordBigramCacheExpert::buildOnsetCandidates(const ContextSnapshot& snap) noexcept {

	cands_.fill(Candidate{});
	candCount_ = 0;

	// 1. Word-trigram cache (prev2WordHash, prevWordHash) -> 8x weight
	if (onsetTrigramKey_ != 0) {
		const size_t tgOff = static_cast<size_t>(onsetTrigramBucket_) * WAYS_PER_BUCKET;
		for (size_t w = 0; w < WAYS_PER_BUCKET; ++w) {
			const CacheEntry& e = trigramBuckets_[tgOff + w];
			if (e.count > 0 && e.keyHash == onsetTrigramKey_) {
				addOrMergeCandidate(e, 8u);
			}
		}
	}

	// 2. Word-bigram cache (prevWordHash + prevPos) -> 4x weight
	if (onsetBigramKey_ != 0) {
		const size_t bgOff = static_cast<size_t>(onsetBigramBucket_) * WAYS_PER_BUCKET;
		for (size_t w = 0; w < WAYS_PER_BUCKET; ++w) {
			const CacheEntry& e = bigramBuckets_[bgOff + w];
			if (e.count > 0 && e.keyHash == onsetBigramKey_) {
				addOrMergeCandidate(e, 4u);
			}
		}
	}

	// 3. Skip-1 bigram cache (prev2WordHash + prevPos) -> 3x weight
	if (onsetSkipBigramKey_ != 0) {
		const size_t skOff = static_cast<size_t>(onsetSkipBigramBucket_) * WAYS_PER_BUCKET;
		for (size_t w = 0; w < WAYS_PER_BUCKET; ++w) {
			const CacheEntry& e = skipBigramBuckets_[skOff + w];
			if (e.count > 0 && e.keyHash == onsetSkipBigramKey_) {
				addOrMergeCandidate(e, 3u);
			}
		}
	}

	// 4. Stem-transition cache -> 3x weight
	if (onsetStemKey_ != 0) {
		const size_t stOff = static_cast<size_t>(onsetStemBucket_) * WAYS_PER_BUCKET;
		for (size_t w = 0; w < WAYS_PER_BUCKET; ++w) {
			const CacheEntry& e = stemBuckets_[stOff + w];
			if (e.count > 0 && e.keyHash == onsetStemKey_) {
				addOrMergeCandidate(e, 3u);
			}
		}
	}

	// 5. <page>-topic entity burst cache -> 3x weight
	if (onsetTopicKey_ != 0) {
		const size_t topOff = static_cast<size_t>(onsetTopicBucket_) * WAYS_PER_BUCKET;
		for (size_t w = 0; w < WAYS_PER_BUCKET; ++w) {
			const CacheEntry& e = topicBuckets_[topOff + w];
			if (e.count > 0 && e.keyHash == onsetTopicKey_) {
				addOrMergeCandidate(e, 3u);
			}
		}
	}

	// 6. Syntactic POS-transition cache (only if contextual caches are sparse) -> 2x weight
	if (onsetPosKey_ != 0 && candCount_ < 16u) {
		const size_t posOff = static_cast<size_t>(onsetPosBucket_) * POS_WAYS;
		for (size_t w = 0; w < POS_WAYS; ++w) {
			const CacheEntry& e = posBuckets_[posOff + w];
			if (e.count > 0 && e.keyHash == onsetPosKey_) {
				addOrMergeCandidate(e, 2u);
			}
		}
	}

	// 6b. Promote Title-Case variants at sentence start / proper noun onset (cuts B0_SENTENCE_GRAM bpb)
	if ((snap.sentenceStart || snap.inProperNounPhrase) && candCount_ > 0) {
		const size_t baseCount = candCount_;
		std::array<uint8_t, MAX_WORD_LEN> capBuf{};
		for (size_t i = 0; i < baseCount; ++i) {
			if (isAsciiLower(cands_[i].bytes[0])) {
				std::memcpy(capBuf.data(), cands_[i].bytes.data(), cands_[i].len);
				capBuf[0] = static_cast<uint8_t>(capBuf[0] - 32u);
				addOrMergeCandidate(capBuf.data(), cands_[i].len, cands_[i].category, (cands_[i].weight * 3u) >> 1);
			}
		}
	}

	// 6c. Inject Months, Days of Week & Abbreviations (with automatic '.' boundary prediction)
	injectChronoAndAbbrevPriors(snap);
	// 5. Semantic Proper-Noun Onset Priors (Places, People, Orgs)
	const bool expectPlace = (snap.prevPos == PosTag::PREP_IN) ||
	                         (snap.prevPos == PosTag::PREP) ||
	                         (snap.prevPos == PosTag::PREP_TO) ||
	                         (snap.prevProperType == ProperType::PLACE) ||
	                         (snap.infoboxValType == InfoboxValType::PLACE);
	const bool expectPerson = (snap.prevPos == PosTag::PREP_BY) ||
	                          (snap.prevProperType == ProperType::PERSON) ||
	                          (snap.infoboxValType == InfoboxValType::NAME);
	const bool isCapCtx = snap.sentenceStart || snap.inProperNounPhrase ||
	                      (snap.wordShape == WordShape::TITLE);

	if ((isCapCtx || expectPlace || expectPerson) && candCount_ < MAX_CANDIDATES) {
		std::array<uint8_t, MAX_WORD_LEN> titleBuf{};
		for (const auto& pe : PROPER_LEXICON) {
			if (pe.weight < 6u && !expectPlace && !expectPerson) continue; // Only top-tier names on generic cap onset
			uint32_t w = (pe.weight >= 8u) ? 3u : 2u;
			if (expectPlace && pe.type == ProperType::PLACE)   w += 3u;
			if (expectPerson && pe.type == ProperType::PERSON) w += 3u;
			if (pe.type == ProperType::ORG && snap.inWikiMarkup) w += 2u;

			const uint8_t len = static_cast<uint8_t>(std::min<size_t>(pe.word.size(), MAX_WORD_LEN));
			std::memcpy(titleBuf.data(), pe.word.data(), len);
			titleBuf[0] = static_cast<uint8_t>(titleBuf[0] - 32u); // Title-case
			addOrMergeCandidate(titleBuf.data(), len, WordCategory::NOUN, w);
			if (candCount_ >= MAX_CANDIDATES) break;
		}
	}

	// 7. Local recency window (always active as fallback when caches miss)

	if (recencyCount_ > 0 && candCount_ < 28u) {

		const bool expectNoun = (snap.prevPos == PosTag::DET_A || snap.prevPos == PosTag::DET_AN ||
		                         snap.prevPos == PosTag::DET_THE || snap.prevPos == PosTag::DET_DEM_QUANT ||
		                         snap.prevPos == PosTag::DET_POSS || snap.prevPos == PosTag::ADJ ||
		                         snap.prevPos == PosTag::PREP_OF || snap.prevPos == PosTag::PREP_IN ||
		                         snap.prevPos == PosTag::PREP_BY || snap.prevPos == PosTag::PREP_FOR);
		const bool expectVerb = (snap.prevPos == PosTag::AUX_BE || snap.prevPos == PosTag::AUX_BE_NONFIN ||
		                         snap.prevPos == PosTag::AUX_HAVE || snap.prevPos == PosTag::AUX_MODAL ||
		                         snap.prevPos == PosTag::PREP_TO || snap.prevPos == PosTag::PRON ||
		                         (!snap.clauseHasVerb &&
		                          (snap.prevPos == PosTag::NOUN || snap.prevPos == PosTag::NOUN_PL)));

		auto isVowelOrH = [](uint8_t ch) noexcept -> bool {
			uint8_t lc = toAsciiLower(ch);
			return lc == 'a' || lc == 'e' || lc == 'i' || lc == 'o' || lc == 'u' || lc == 'h';
		};

		const size_t scanLim = std::min<size_t>(recencyCount_, 32u);
		for (size_t step = 0; step < scanLim; ++step) {
			const size_t idx = (recencyHead_ + RECENCY_RING_SIZE - 1u - step) & (RECENCY_RING_SIZE - 1u);
			const RecencyEntry& re = recencyRing_[idx];
			if (re.len == 0) continue;

			if (snap.prevPos == PosTag::DET_AN && !isVowelOrH(re.bytes[0])) continue;

			if (!snap.clauseHasVerb) {
				if (snap.subjectIsPlural && re.pos == PosTag::VERB_3SG) continue;
				if (!snap.subjectIsPlural && re.pos == PosTag::VERB_INF &&
				        snap.prevPos != PosTag::PREP_TO && snap.prevPos != PosTag::AUX_MODAL) {
					continue;
				}
			}

			uint32_t recW = (step < 12u) ? 2u : 1u;
			if (expectNoun && re.category == WordCategory::NOUN) recW += 3u;
			if (expectVerb && re.category == WordCategory::VERB) recW += 3u;
			if ((snap.sentenceStart || snap.inProperNounPhrase) && re.titleCap) recW += 3u;
			if (re.stemHash != 0 && re.stemHash == prevWordStemHash_) recW += 2u;

			addOrMergeCandidate(re.bytes.data(), re.len, re.category, recW);
			if (candCount_ >= MAX_CANDIDATES) break;
		}
	}
}

// ============================================================================
// BLOCK 5 OF 6: MULTI-TIER PREFIX RECOVERY & CONTEXTUAL ROLE PRIORS
// ============================================================================
inline void WordBigramCacheExpert::recoverPrefixFromCachesAndRecency(const ContextSnapshot& snap) noexcept {
	cands_.fill(Candidate{});
	candCount_ = 0;
	if (curWordLen_ < 1 || curWordLen_ > MAX_WORD_LEN) return;

	auto matchesPrefix = [&](const CacheEntry& e) noexcept -> bool {
		return e.count > 0 && e.len >= curWordLen_ &&
		       std::memcmp(e.bytes.data(), curWordBuf_.data(), curWordLen_) == 0;
	};

	if (onsetTrigramKey_ != 0) {
		const size_t tgOff = static_cast<size_t>(onsetTrigramBucket_) * WAYS_PER_BUCKET;
		for (size_t w = 0; w < WAYS_PER_BUCKET; ++w) {
			const CacheEntry& e = trigramBuckets_[tgOff + w];
			if (e.keyHash == onsetTrigramKey_ && matchesPrefix(e)) addOrMergeCandidate(e, 8u);
		}
	}
	if (onsetBigramKey_ != 0) {
		const size_t bgOff = static_cast<size_t>(onsetBigramBucket_) * WAYS_PER_BUCKET;
		for (size_t w = 0; w < WAYS_PER_BUCKET; ++w) {
			const CacheEntry& e = bigramBuckets_[bgOff + w];
			if (e.keyHash == onsetBigramKey_ && matchesPrefix(e)) addOrMergeCandidate(e, 6u);
		}
	}
	if (onsetStemKey_ != 0) {
		const size_t stOff = static_cast<size_t>(onsetStemBucket_) * WAYS_PER_BUCKET;
		for (size_t w = 0; w < WAYS_PER_BUCKET; ++w) {
			const CacheEntry& e = stemBuckets_[stOff + w];
			if (e.keyHash == onsetStemKey_ && matchesPrefix(e)) addOrMergeCandidate(e, 4u);
		}
	}
	if (onsetTopicKey_ != 0) {
		const size_t topOff = static_cast<size_t>(onsetTopicBucket_) * WAYS_PER_BUCKET;
		for (size_t w = 0; w < WAYS_PER_BUCKET; ++w) {
			const CacheEntry& e = topicBuckets_[topOff + w];
			if (e.keyHash == onsetTopicKey_ && matchesPrefix(e)) addOrMergeCandidate(e, 4u);
		}
	}

	// 5. Static Proper-Noun Lexicon Mid-Word Completion (for capitalized prefixes >= 2 chars)
	if (curWordLen_ >= 2 && curWordLen_ <= 16 && isAsciiUpper(curWordBuf_[0]) && candCount_ < MAX_CANDIDATES) {
		std::array<char, 16> lcPref{};
		for (size_t i = 0; i < curWordLen_; ++i) {
			lcPref[i] = static_cast<char>(toAsciiLower(curWordBuf_[i]));
		}
		std::array<uint8_t, MAX_WORD_LEN> titleBuf{};
		forEachProperPrefix(std::string_view(lcPref.data(), curWordLen_), [&](const ProperEntry& pe) noexcept {
			if (candCount_ >= MAX_CANDIDATES || pe.word.size() < curWordLen_) return;
			const uint8_t len = static_cast<uint8_t>(std::min<size_t>(pe.word.size(), MAX_WORD_LEN));
			std::memcpy(titleBuf.data(), pe.word.data(), len);
			titleBuf[0] = curWordBuf_[0]; // Preserve typed leading uppercase
			uint32_t w = static_cast<uint32_t>(pe.weight) * 2u;
			if (pe.type == ProperType::PLACE &&
			    (snap.prevPos == PosTag::PREP_IN || snap.prevProperType == ProperType::PLACE)) {
				w += 6u;
			} else if (pe.type == ProperType::PERSON &&
			           (snap.prevPos == PosTag::PREP_BY || snap.prevProperType == ProperType::PERSON)) {
				w += 6u;
			}
			addOrMergeCandidate(titleBuf.data(), len, WordCategory::NOUN, w);
		});
	}

////

	if (recencyCount_ == 0 || candCount_ >= MAX_CANDIDATES) return;

	const size_t maxExactScan = std::min<size_t>(recencyCount_, 192u);
	for (size_t step = 0; step < maxExactScan; ++step) {
		const size_t idx = (recencyHead_ + RECENCY_RING_SIZE - 1u - step) & (RECENCY_RING_SIZE - 1u);
		const RecencyEntry& re = recencyRing_[idx];
		if (re.len < curWordLen_) continue;
		if (std::memcmp(re.bytes.data(), curWordBuf_.data(), curWordLen_) != 0) continue;

		uint32_t w = (step < 32u) ? 7u : (step < 128u ? 4u : 2u);
		if (re.stemHash != 0 && re.stemHash == prevWordStemHash_) w += 3u;
		if ((snap.sentenceStart || snap.inProperNounPhrase) && re.titleCap) w += 3u;
		addOrMergeCandidate(re.bytes.data(), re.len, re.category, w);
		if (candCount_ >= MAX_CANDIDATES) return;
	}

	if (candCount_ < 4u) {
		std::array<uint8_t, MAX_WORD_LEN> adapted{};
		const uint8_t curLeadLc = toAsciiLower(curWordBuf_[0]);
		const size_t maxCaseScan = std::min<size_t>(recencyCount_, 128u);
		for (size_t step = 0; step < maxCaseScan; ++step) {

			const size_t idx = (recencyHead_ + RECENCY_RING_SIZE - 1u - step) & (RECENCY_RING_SIZE - 1u);
			const RecencyEntry& re = recencyRing_[idx];
			if (re.len < curWordLen_) continue;
			if (toAsciiLower(re.bytes[0]) != curLeadLc) continue;
			if (curWordLen_ > 1u &&
			        std::memcmp(re.bytes.data() + 1, curWordBuf_.data() + 1, curWordLen_ - 1u) != 0) continue;

			std::memcpy(adapted.data(), re.bytes.data(), re.len);
			adapted[0] = curWordBuf_[0];
			uint32_t w = (step < 48u) ? 3u : 2u;
			addOrMergeCandidate(adapted.data(), re.len, re.category, w);
			if (candCount_ >= MAX_CANDIDATES) break;
		}
	}
}

inline void WordBigramCacheExpert::applyContextualRolePriors(const ContextSnapshot& snap) noexcept {
	if (candCount_ == 0) return;
	if (!snap.inInfobox && !snap.inWikiLinkPipe) return;

	for (size_t i = 0; i < candCount_; ++i) {
		Candidate& c = cands_[i];
		if (!c.active || c.len == 0) continue;
		if (snap.inInfobox) {
			if ((snap.infoboxValType == InfoboxValType::DATE || snap.infoboxValType == InfoboxValType::NUM) &&
			        isAsciiDigit(c.bytes[0])) {
				c.weight += 5u;
			} else if ((snap.infoboxValType == InfoboxValType::PLACE || snap.infoboxValType == InfoboxValType::NAME) &&
			           isAsciiUpper(c.bytes[0])) {
				c.weight += 4u;
			}
		}
		if (snap.inWikiLinkPipe && lastWordStemHash_ != 0) {
			const uint32_t cStem = computeSimpleStemHash(c.bytes.data(), c.len);
			if (cStem != 0 && cStem == lastWordStemHash_) {
				c.weight += 6u;
			} else if (isAsciiUpper(c.bytes[0])) {
				c.weight += 2u;
			}
		}
	}
}
// ============================================================================
// BLOCK 6 OF 6: CACHE INSERTION, WORD COMMIT & SUFFIX-AWARE B0 BOUNDARY MODEL
// ============================================================================
inline void WordBigramCacheExpert::insertEntry(
    std::vector<CacheEntry>& table, size_t ways, uint32_t bucketIdx,
    uint32_t keyHash, uint16_t initBoost, WordCategory cat) noexcept
{
	const uint8_t wLen = static_cast<uint8_t>(std::min<size_t>(curWordLen_, MAX_WORD_LEN));
	const size_t  off  = static_cast<size_t>(bucketIdx) * ways;
	size_t   victimWay = 0;
	uint16_t minCount  = 0xFFFFu;
	for (size_t w = 0; w < ways; ++w) {
		CacheEntry& e = table[off + w];
		if (e.count > 0 && e.keyHash == keyHash && e.len == wLen &&
		        std::memcmp(e.bytes.data(), curWordBuf_.data(), wLen) == 0) {
			if (e.count < 250u) {
				e.count = static_cast<uint16_t>(std::min<uint32_t>(250u, e.count + initBoost));
			} else {
				for (size_t k = 0; k < ways; ++k) {
					table[off + k].count >>= 1;
				}
			}
			if (cat != WordCategory::NONE) e.category = cat;
			return;
		}
		if (e.count == 0) {
			victimWay = w;
			minCount  = 0;
			break;
		}
		if (e.count < minCount) {
			minCount  = e.count;
			victimWay = w;
		}
	}
	CacheEntry& dst = table[off + victimWay];
	dst.keyHash  = keyHash;
	dst.count    = initBoost;
	dst.len      = wLen;
	dst.category = cat;
	dst.bytes.fill(0);
	std::memcpy(dst.bytes.data(), curWordBuf_.data(), wLen);
}
inline void WordBigramCacheExpert::commitCompletedWord(const ContextSnapshot& snap) noexcept {
	if (curWordLen_ == 0 || curWordLen_ > MAX_WORD_LEN) return;
	const uint16_t     boost = snap.prevWordInPage ? 3u : 1u;
	const WordCategory cat   = snap.prevCategory;
	if (onsetBigramKey_ != 0) {
		insertEntry(bigramBuckets_, WAYS_PER_BUCKET, onsetBigramBucket_, onsetBigramKey_, boost, cat);
	}
	if (onsetTrigramKey_ != 0) {
		insertEntry(trigramBuckets_, WAYS_PER_BUCKET, onsetTrigramBucket_, onsetTrigramKey_, boost, cat);
	}
	if (onsetSkipBigramKey_ != 0) {
		insertEntry(skipBigramBuckets_, WAYS_PER_BUCKET, onsetSkipBigramBucket_, onsetSkipBigramKey_, boost, cat);
	}
	if (onsetStemKey_ != 0) {
		insertEntry(stemBuckets_, WAYS_PER_BUCKET, onsetStemBucket_, onsetStemKey_, boost, cat);
	}
	if (onsetTopicKey_ != 0) {
		insertEntry(topicBuckets_, WAYS_PER_BUCKET, onsetTopicBucket_, onsetTopicKey_, boost, cat);
	}
	if (onsetPosKey_ != 0) {
		insertEntry(posBuckets_, POS_WAYS, onsetPosBucket_, onsetPosKey_, 1u, cat);
	}
	const uint8_t cLast = toAsciiLower(curWordBuf_[curWordLen_ - 1u]);
	const uint8_t cPrev = (curWordLen_ >= 2u) ? toAsciiLower(curWordBuf_[curWordLen_ - 2u]) : 0u;
	lastWordSuffix2_    = (static_cast<uint16_t>(cPrev) << 8) | cLast;
	lastWordLenBin_     = static_cast<uint8_t>(std::min<size_t>(curWordLen_, 7u));
	bool allUpper = true;
	bool hasDigit = false;
	for (size_t i = 0; i < curWordLen_; ++i) {
		if (!isAsciiUpper(curWordBuf_[i])) allUpper = false;
		if (isAsciiDigit(curWordBuf_[i]))  hasDigit = true;
	}
	lastWordFlags_ = (isAsciiUpper(curWordBuf_[0]) ? 1u : 0u) |
	                 (allUpper ? 2u : 0u) |
	                 (hasDigit ? 4u : 0u);
	uint32_t lcHash = 0x811C9DC5u;
	for (size_t i = 0; i < curWordLen_; ++i) {
		lcHash = mix32(lcHash ^ toAsciiLower(curWordBuf_[i]));
	}
	lastWordLowerHash_ = lcHash;

	const uint32_t curStem = computeSimpleStemHash(curWordBuf_.data(), curWordLen_);
	prevWordStemHash_ = lastWordStemHash_;
	lastWordStemHash_ = curStem;

	RecencyEntry& dst = recencyRing_[recencyHead_];
	dst.len      = static_cast<uint8_t>(curWordLen_);
	dst.category = cat;
	dst.pos      = snap.prevPos;
	dst.titleCap = isAsciiUpper(curWordBuf_[0]);
	dst.stemHash = curStem;
	dst.bytes.fill(0);
	std::memcpy(dst.bytes.data(), curWordBuf_.data(), curWordLen_);
	recencyHead_ = (recencyHead_ + 1u) & (RECENCY_RING_SIZE - 1u);
	if (recencyCount_ < RECENCY_RING_SIZE) ++recencyCount_;
}
inline uint32_t WordBigramCacheExpert::computeBoundaryTemplateKey(const ContextSnapshot& snap) const noexcept {
	const uint32_t flags =
	    (static_cast<uint32_t>(snap.clauseHasVerb)      << 0) |
	    (static_cast<uint32_t>(snap.inProperNounPhrase) << 1) |
	    (static_cast<uint32_t>(snap.inInfobox)          << 2) |
	    (static_cast<uint32_t>(snap.inWikiMarkup)       << 3) |
	    (static_cast<uint32_t>(snap.inWikiLinkPipe)     << 4) |
	    (static_cast<uint32_t>(snap.quoteOpen)          << 5) |
	    (static_cast<uint32_t>(snap.bracketDepth > 0)   << 6) |
	    (static_cast<uint32_t>(snap.sentenceStart)      << 7);
	const uint32_t wordSig =
	    (static_cast<uint32_t>(lastWordSuffix2_) << 8) |
	    (static_cast<uint32_t>(lastWordLenBin_)  << 4) |
	    static_cast<uint32_t>(lastWordFlags_);
	const uint32_t rawState =
	    mix32(wordSig) ^
	    (static_cast<uint32_t>(snap.prevPos)  << 13) ^
	    (static_cast<uint32_t>(snap.prev2Pos) << 8)  ^
	    flags;
	return mix32(rawState);
}
inline void WordBigramCacheExpert::applyBoundaryTemplateWeights(const ContextSnapshot& snap) noexcept {
	const uint32_t key = computeBoundaryTemplateKey(snap);
	lastBoundaryTemplateKey_ = key;
	const size_t bucketIdx = key & BOUNDARY_MASK;
	const size_t off       = bucketIdx * BOUNDARY_WAYS;
	for (size_t w = 0; w < BOUNDARY_WAYS; ++w) {
		const CacheEntry& e = boundaryBuckets_[off + w];
		if (e.count >= 2u && e.keyHash == key && e.len == 1u) {
			const uint32_t bonus = static_cast<uint32_t>(e.count) * 4u;
			byteWeights_[e.bytes[0]] += bonus;
			totalCandWeight_         += bonus;
			hasActiveCandidates_      = true;
		}
	}
}
inline void WordBigramCacheExpert::recordBoundaryTemplateByte(uint8_t byte) noexcept {
	if (lastBoundaryTemplateKey_ == 0) return;
	const size_t   bucketIdx = lastBoundaryTemplateKey_ & BOUNDARY_MASK;
	const size_t   off       = bucketIdx * BOUNDARY_WAYS;
	size_t         victimWay = 0;
	uint16_t       minCount  = 0xFFFFu;
	for (size_t w = 0; w < BOUNDARY_WAYS; ++w) {
		CacheEntry& e = boundaryBuckets_[off + w];
		if (e.count > 0 && e.keyHash == lastBoundaryTemplateKey_ && e.len == 1u && e.bytes[0] == byte) {
			if (e.count < 250u) {
				e.count = static_cast<uint16_t>(std::min<uint32_t>(250u, e.count + 2u));
			} else {
				for (size_t k = 0; k < BOUNDARY_WAYS; ++k) {
					boundaryBuckets_[off + k].count >>= 1;
				}
			}
			return;
		}
		if (e.count == 0) {
			victimWay = w;
			minCount  = 0;
			break;
		}
		if (e.count < minCount) {
			minCount  = e.count;
			victimWay = w;
		}
	}
	CacheEntry& dst = boundaryBuckets_[off + victimWay];
	dst.keyHash  = lastBoundaryTemplateKey_;
	dst.count    = 2u;
	dst.len      = 1u;
	dst.category = WordCategory::NONE;
	dst.bytes[0] = byte;
}
} // namespace v9plus