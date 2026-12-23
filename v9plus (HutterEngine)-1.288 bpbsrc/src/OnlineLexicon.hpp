// ============================================================================
// BLOCK 1 OF 6: HEADER & ONLINEWORDTRIE CLASS DECLARATION (Team D: E29 v9)
// ============================================================================
#pragma once

#include "CoreTypes.hpp"
#include "ByteBitHeap.hpp"
#include "ParserFSM.hpp"
#include "ProperNounLexicon.hpp" // <-- ADD
#include <array>
#include <vector>
#include <cstdint>
#include <cstring>
#include <algorithm>

namespace v9plus {

class OnlineWordTrie {
public:
//change after 1.291gb
	//static constexpr uint32_t MAX_TRIE_NODES    = 4500000u;
	//static constexpr uint32_t MAX_TRIE_NODES    = 12000000u;
		static constexpr uint32_t MAX_TRIE_NODES    = 3000000u;

	static constexpr uint32_t INVALID_NODE      = 0xFFFFFFFFu;
	static constexpr uint8_t  MAX_TRACKED_LEN   = 48u;
	static constexpr size_t   ONSET_CTX_BUCKETS = 4096u;
	static constexpr uint32_t ONSET_CTX_MASK    = ONSET_CTX_BUCKETS - 1u;
	static constexpr size_t   STEM_END_BUCKETS  = 65536u;
	static constexpr uint32_t STEM_END_MASK     = STEM_END_BUCKETS - 1u;

	OnlineWordTrie()
		: nodes_(MAX_TRIE_NODES),
		  onsetCtxHist_(ONSET_CTX_BUCKETS),
		  stemSuffixHist_(STEM_END_BUCKETS)
	{
		reset();
	}

	void reset() noexcept;
	void prepareByte(const ContextSnapshot& snap) noexcept;
	uint16_t predictCachedBit(uint8_t bitIdx, uint8_t partialByte, uint8_t partialMask) const noexcept;
	void advanceByte(uint8_t completedByte, const ContextSnapshot& snap) noexcept;

	uint32_t nodeCount() const noexcept {
		return allocatedNodes_;
	}
	uint64_t totalWordsInserted() const noexcept {
		return totalWords_;
	}

private:
	struct TrieNode {
		uint32_t firstChild  = INVALID_NODE;
		uint32_t nextSibling = INVALID_NODE;
		uint32_t passCount   = 0;
		uint16_t endCount    = 0;
		uint8_t  ch          = 0;
		uint8_t  flags       = 0;
	};

	// Compact morphological suffix transition slot keyed by stemHash
	struct StemSuffixEntry {
		uint32_t stemHash = 0;
		uint16_t count    = 0;
		uint8_t  len      = 0;
		std::array<uint8_t, 8> suffix{};
	};

	std::vector<TrieNode> nodes_;
	uint32_t allocatedNodes_ = 1;
	uint32_t activeNode_     = 0;
	uint64_t totalWords_     = 0;

	std::vector<std::array<uint16_t, 256>> onsetCtxHist_;
	uint32_t lastOnsetBucket_ = 0;

	// Shared lemma/stem morphological suffix table (4 ways x 64K stems = 256K slots)
	std::vector<std::array<StemSuffixEntry, 4>> stemSuffixHist_;

	std::array<uint8_t, MAX_TRACKED_LEN> curWordBuf_{};
	uint8_t curWordLen_ = 0;
	bool    trieActive_ = false;

	std::array<uint32_t, 256> cachedByteWeights_{};
	ByteBitHeap               byteHeap_{};
	uint32_t                  cachedTotalWeight_ = 0;

	static uint32_t computeOnsetBucket(const ContextSnapshot& snap) noexcept;
	static uint32_t extractStemAndSuffix(const uint8_t* buf, uint8_t len, uint8_t& stemLenOut) noexcept;
	void     buildContextOnsetHeap(const ContextSnapshot& snap) noexcept;
	void     blendStemSuffixCandidates(const ContextSnapshot& snap) noexcept;
	void     blendProperNounCandidates(const ContextSnapshot& snap) noexcept; // <-- ADD
	uint32_t findChild(uint32_t parentIdx, uint8_t normCh) const noexcept;
	uint32_t getOrCreateChild(uint32_t parentIdx, uint8_t normCh, bool isUpper, bool isSuffix) noexcept;
	void     insertCompletedWord() noexcept;
};

// ============================================================================
// BLOCK 2 OF 6: TRIE RESET, CHILD LOOKUP & BOUNDED NODE ALLOCATION
// ============================================================================
inline void OnlineWordTrie::reset() noexcept {
	uint32_t clearLimit = std::min<uint32_t>(allocatedNodes_, MAX_TRIE_NODES);
	for (uint32_t i = 0; i < clearLimit; ++i) {
		nodes_[i] = TrieNode{};
	}
	for (auto& row : onsetCtxHist_) {
		row.fill(0);
	}
	for (auto& bkt : stemSuffixHist_) {
		bkt.fill(StemSuffixEntry{});
	}
	allocatedNodes_  = 1;
	activeNode_      = 0;
	totalWords_      = 0;
	lastOnsetBucket_ = 0;

	curWordBuf_.fill(0);
	curWordLen_ = 0;
	trieActive_ = false;

	cachedByteWeights_.fill(0);
	byteHeap_.clear();
	cachedTotalWeight_ = 0;
}

inline uint32_t OnlineWordTrie::findChild(uint32_t parentIdx, uint8_t normCh) const noexcept {
	if (parentIdx == INVALID_NODE || parentIdx >= allocatedNodes_) return INVALID_NODE;

	uint32_t child = nodes_[parentIdx].firstChild;
	while (child != INVALID_NODE) {
		const TrieNode& n = nodes_[child];
		if (n.ch == normCh) return child;
		child = n.nextSibling;
	}
	return INVALID_NODE;
}

inline uint32_t OnlineWordTrie::getOrCreateChild(
    uint32_t parentIdx, uint8_t normCh, bool isUpper, bool isSuffix) noexcept
{
	if (parentIdx == INVALID_NODE || parentIdx >= allocatedNodes_) return INVALID_NODE;

	uint32_t prev  = INVALID_NODE;
	uint32_t child = nodes_[parentIdx].firstChild;
	while (child != INVALID_NODE) {
		TrieNode& n = nodes_[child];
		if (n.ch == normCh) {
			if (n.passCount < 0xFFFFFFFEu) ++n.passCount;
			if (isUpper)  n.flags |= 0x01u;
			if (isSuffix) n.flags |= 0x02u;

			uint8_t uRatio = (n.flags >> 4) & 0x0Fu;
			if (isUpper) {
				if (uRatio < 15u) ++uRatio;
			} else if (uRatio > 0u) {
				--uRatio;
			}
			n.flags = static_cast<uint8_t>((n.flags & 0x0Fu) | (uRatio << 4));

			if (prev != INVALID_NODE) {
				nodes_[prev].nextSibling     = n.nextSibling;
				n.nextSibling                = nodes_[parentIdx].firstChild;
				nodes_[parentIdx].firstChild = child;
			}
			return child;
		}
		prev  = child;
		child = n.nextSibling;
	}

	if (allocatedNodes_ >= MAX_TRIE_NODES) {
		return INVALID_NODE;
	}

	uint32_t  newIdx    = allocatedNodes_++;
	TrieNode& created   = nodes_[newIdx];
	created.firstChild  = INVALID_NODE;
	created.nextSibling = nodes_[parentIdx].firstChild;
	created.passCount   = 1;
	created.endCount    = 0;
	created.ch          = normCh;
	const uint8_t initRatio = isUpper ? 12u : 0u;
	created.flags       = (isUpper ? 0x01u : 0x00u) | (isSuffix ? 0x02u : 0x00u) | (initRatio << 4);

	nodes_[parentIdx].firstChild = newIdx;
	return newIdx;
}

// ============================================================================
// BLOCK 3 OF 6: TIER-0 CONTEXT-CONDITIONED ONSET, STEM-SUFFIX & TRIE WALK
// ============================================================================
inline uint32_t OnlineWordTrie::computeOnsetBucket(const ContextSnapshot& snap) noexcept {
	const uint32_t flags =
	    (snap.sentenceStart      ? 1u  : 0u) |
	    (snap.prevWordInPage     ? 2u  : 0u) |
	    (snap.inProperNounPhrase ? 4u  : 0u) |
	    (snap.subjectIsPlural    ? 8u  : 0u) |
	    (snap.inWikiLinkPipe     ? 16u : 0u);

	const uint32_t sig =
	    (static_cast<uint32_t>(snap.prevDelimiter)  << 24) |
	    (flags                                      << 19) |
	    (static_cast<uint32_t>(snap.markupLeadMask) << 14) |
	    (static_cast<uint32_t>(snap.prevPos) & 31u) << 9 |
	    (snap.pageTopicHash & 0x1FFu);
	return mix32(sig) & ONSET_CTX_MASK;
}

inline uint32_t OnlineWordTrie::extractStemAndSuffix(
    const uint8_t* buf, uint8_t len, uint8_t& stemLenOut) noexcept
{
	stemLenOut = len;
	if (len < 4u) return 0;

	std::array<uint8_t, MAX_TRACKED_LEN> lc{};
	for (uint8_t i = 0; i < len; ++i) {
		lc[i] = toAsciiLower(buf[i]);
	}

	uint8_t stemEnd = len;
	if (len >= 6u && (std::memcmp(lc.data() + len - 4u, "tion", 4) == 0 ||
	                  std::memcmp(lc.data() + len - 4u, "sion", 4) == 0 ||
	                  std::memcmp(lc.data() + len - 4u, "ment", 4) == 0 ||
	                  std::memcmp(lc.data() + len - 4u, "ness", 4) == 0 ||
	                  std::memcmp(lc.data() + len - 4u, "able", 4) == 0 ||
	                  std::memcmp(lc.data() + len - 4u, "ible", 4) == 0)) {
		stemEnd = static_cast<uint8_t>(len - 4u);
	} else if (len >= 5u && (std::memcmp(lc.data() + len - 3u, "ing", 3) == 0 ||
	                         std::memcmp(lc.data() + len - 3u, "ous", 3) == 0 ||
	                         std::memcmp(lc.data() + len - 3u, "ive", 3) == 0 ||
	                         std::memcmp(lc.data() + len - 3u, "est", 3) == 0)) {
		stemEnd = static_cast<uint8_t>(len - 3u);
	} else if (len >= 4u && ((lc[len - 2u] == 'e' && (lc[len - 1u] == 'd' || lc[len - 1u] == 'r' || lc[len - 1u] == 's')) ||
	                         (lc[len - 2u] == 'l' && lc[len - 1u] == 'y') ||
	                         (lc[len - 2u] == 'a' && lc[len - 1u] == 'l'))) {
		stemEnd = static_cast<uint8_t>(len - 2u);
	} else if (lc[len - 1u] == 's' && lc[len - 2u] != 's') {
		stemEnd = static_cast<uint8_t>(len - 1u);
	}

	if (stemEnd < 3u) return 0;
	stemLenOut = stemEnd;
	uint32_t h = 0x811C9DC5u;
	for (uint8_t i = 0; i < stemEnd; ++i) {
		h = mix32(h ^ lc[i] ^ (static_cast<uint32_t>(i) << 8));
	}
	return h;
}

inline void OnlineWordTrie::blendStemSuffixCandidates(const ContextSnapshot& snap) noexcept {
	if (curWordLen_ < 3u) return;

	// Compute stem hash of current typed prefix (allows unseen inflections of known stems to fire)
	uint32_t h = 0x811C9DC5u;
	for (uint8_t i = 0; i < curWordLen_; ++i) {
		uint8_t lc = toAsciiLower(curWordBuf_[i]);
		h = mix32(h ^ lc ^ (static_cast<uint32_t>(i) << 8));
	}

	const auto& bkt = stemSuffixHist_[h & STEM_END_MASK];
	for (size_t w = 0; w < 4u; ++w) {
		const StemSuffixEntry& se = bkt[w];
		if (se.count == 0 || se.stemHash != h) continue;

		const uint32_t weight = static_cast<uint32_t>(se.count) * 3u;
		if (se.len == 0) {
			// Bare stem ending -> boost word-ending delimiters
			cachedByteWeights_[' ']  += (weight * 10u) >> 4;
			cachedByteWeights_[',']  += (weight * 2u)  >> 4;
			cachedByteWeights_['.']  += (weight * 2u)  >> 4;
			cachedByteWeights_['\n'] += (weight * 2u)  >> 4;
			cachedTotalWeight_       += weight;
		} else {
			uint8_t ch = se.suffix[0];
			if (snap.wordShape == WordShape::UPPER && isAsciiLower(ch)) {
				ch = static_cast<uint8_t>(ch - 32u);
			}
			cachedByteWeights_[ch] += weight;
			cachedTotalWeight_     += weight;
		}
	}
}

inline void OnlineWordTrie::buildContextOnsetHeap(const ContextSnapshot& snap) noexcept {
	lastOnsetBucket_ = computeOnsetBucket(snap);
	const auto& hist = onsetCtxHist_[lastOnsetBucket_];

	for (size_t b = 0; b < 256u; ++b) {
		if (hist[b] > 0) {
			cachedByteWeights_[b] += static_cast<uint32_t>(hist[b]) * 6u;
		}
	}

	// Only blend alphabetic word-onset children when atWordStart (not atDelimiter)
	if (snap.atWordStart && !snap.atDelimiter) {
		uint32_t child = nodes_[0].firstChild;
		while (child != INVALID_NODE) {
			const TrieNode& cn = nodes_[child];
			uint32_t w = std::min<uint32_t>(cn.passCount, 256u);
			if (w > 0) {
				uint8_t lc = cn.ch;
				if (isAsciiLower(lc)) {
					uint8_t uc = static_cast<uint8_t>(lc - 32u);
					uint32_t uRatio = (cn.flags >> 4) & 0x0Fu;
					if ((snap.sentenceStart || snap.inProperNounPhrase) && uRatio < 12u) {
						uRatio = 12u;
					}
					uint32_t wUpper = (w * uRatio) >> 4;
					uint32_t wLower = w - wUpper;
					cachedByteWeights_[uc] += wUpper;
					cachedByteWeights_[lc] += wLower;
				} else {
					cachedByteWeights_[lc] += w;
				}
			}
			child = cn.nextSibling;
		}
	}

	for (size_t b = 0; b < 256u; ++b) {
		cachedTotalWeight_ += cachedByteWeights_[b];
	}
	trieActive_ = (cachedTotalWeight_ > 0);
}
inline void OnlineWordTrie::blendProperNounCandidates(const ContextSnapshot& snap) noexcept {
	if (curWordLen_ < 2u || curWordLen_ > 16u || !isAsciiUpper(curWordBuf_[0])) return;

	std::array<char, 16> lcPref{};
	for (uint8_t i = 0; i < curWordLen_; ++i) {
		lcPref[i] = static_cast<char>(toAsciiLower(curWordBuf_[i]));
	}

	forEachProperPrefix(std::string_view(lcPref.data(), curWordLen_), [&](const ProperEntry& pe) noexcept {
		uint32_t w = static_cast<uint32_t>(pe.weight) * 3u;
		if (pe.type == ProperType::PLACE &&
		    (snap.prevPos == PosTag::PREP_IN || snap.prevProperType == ProperType::PLACE)) {
			w *= 2u;
		} else if (pe.type == ProperType::PERSON &&
		           (snap.prevPos == PosTag::PREP_BY || snap.prevProperType == ProperType::PERSON)) {
			w *= 2u;
		}

		if (pe.word.size() == curWordLen_) {
			// Exact proper-noun completion -> boost word-ending delimiters
			cachedByteWeights_[' ']  += (w * 10u) >> 4;
			cachedByteWeights_[',']  += (w * 3u)  >> 4;
			cachedByteWeights_['.']  += (w * 2u)  >> 4;
			cachedByteWeights_[']']  += (w * 1u)  >> 4;
			cachedTotalWeight_       += w;
		} else {
			uint8_t nextCh = static_cast<uint8_t>(pe.word[curWordLen_]);
			if (snap.wordShape == WordShape::UPPER && isAsciiLower(nextCh)) {
				nextCh = static_cast<uint8_t>(nextCh - 32u);
			}
			cachedByteWeights_[nextCh] += w;
			cachedTotalWeight_         += w;
		}
	});
}

inline void OnlineWordTrie::prepareByte(const ContextSnapshot& snap) noexcept {
	cachedByteWeights_.fill(0);
	cachedTotalWeight_ = 0;

	if (snap.inEscapeSeq) {
		trieActive_ = false;
		byteHeap_.clear();
		return;
	}

	if (activeNode_ == 0 && (snap.atWordStart || snap.atDelimiter)) {
		buildContextOnsetHeap(snap);
		if (trieActive_) {
			byteHeap_.buildFromWeights(cachedByteWeights_);
		} else {
			byteHeap_.clear();
		}
		return;
	}

	// 1. Cold-miss branch (when activeNode_ == INVALID_NODE):
	if (activeNode_ == INVALID_NODE || activeNode_ >= allocatedNodes_) {
		blendStemSuffixCandidates(snap);
		blendProperNounCandidates(snap); // <-- ADD
		if (cachedTotalWeight_ == 0) {
			cachedByteWeights_[' '] = 2u;
			cachedByteWeights_['e'] = 1u;
			cachedByteWeights_['s'] = 1u;
			cachedTotalWeight_      = 1u;
		}
		trieActive_ = true;
		byteHeap_.buildFromWeights(cachedByteWeights_);
		return;
	}



	const TrieNode& curr = nodes_[activeNode_];
	trieActive_ = true;

	uint32_t child = curr.firstChild;
	while (child != INVALID_NODE) {
		const TrieNode& cn = nodes_[child];
		uint32_t w = cn.passCount;
		if (w > 0) {
			if (snap.morphZone == MorphZone::SUFFIX && (cn.flags & 0x02u) != 0) {
				w = (w * 3u) >> 1;
			}
			uint8_t lc = cn.ch;
			if (isAsciiLower(lc)) {
				uint8_t uc = static_cast<uint8_t>(lc - 32u);
				uint32_t uRatio = (cn.flags >> 4) & 0x0Fu;
				if (snap.wordShape == WordShape::UPPER) {
					cachedByteWeights_[uc] += w;
				} else if (uRatio > 0) {
					uint32_t wUpper = (w * uRatio) >> 4;
					cachedByteWeights_[uc] += wUpper;
					cachedByteWeights_[lc] += (w - wUpper);
				} else {
					cachedByteWeights_[lc] += w;
				}
			} else {
				cachedByteWeights_[lc] += w;
			}
			cachedTotalWeight_ += w;
		}
		child = cn.nextSibling;
	}

	if (curr.endCount > 0 && curWordLen_ > 0) {
		uint32_t endWeight = static_cast<uint32_t>(curr.endCount) * 2u;

		if (snap.activeBucket == Bucket::PARTICLE_GLUE) {
			endWeight = (endWeight * 3u) >> 1;
		}

		uint32_t wSpace = (endWeight * 10u) >> 4;
		uint32_t wComma = (endWeight * 2u)  >> 4;
		uint32_t wDot   = (endWeight * 2u)  >> 4;
		uint32_t wNl    = (endWeight * 1u)  >> 4;
		uint32_t wOther = endWeight - (wSpace + wComma + wDot + wNl);
		cachedByteWeights_[' ']  += wSpace;
		cachedByteWeights_[',']  += wComma;
		cachedByteWeights_['.']  += wDot;
		cachedByteWeights_['\n'] += wNl;
		cachedByteWeights_['<']  += (wOther >> 1);
		cachedByteWeights_['\''] += (wOther - (wOther >> 1));
		cachedTotalWeight_ += endWeight;
	}

	// Blend shared stem suffix transitions if trie node has sparse coverage
	if (cachedTotalWeight_ < 8u) {
		blendStemSuffixCandidates(snap);
		blendProperNounCandidates(snap); // <-- ADD
	}

	if (cachedTotalWeight_ == 0) {
		trieActive_ = false;
		byteHeap_.clear();
	} else {
		byteHeap_.buildFromWeights(cachedByteWeights_);
	}
}
// ============================================================================
// BLOCK 4 OF 6: O(1) CONSENSUS-DAMPED SEGMENT-TREE BIT PROBABILITY LOOKUP
// ============================================================================
inline uint16_t OnlineWordTrie::predictCachedBit(
    uint8_t bitIdx, uint8_t partialByte, uint8_t /*partialMask*/) const noexcept
{
	if (!trieActive_ || cachedTotalWeight_ == 0) {
		return PROB_HALF;
	}
	const uint16_t rawP = byteHeap_.predictBit(bitIdx, partialByte);
	const uint32_t consensus = (rawP >= PROB_HALF) ? (rawP - PROB_HALF) : (PROB_HALF - rawP);
	uint32_t conf = std::min<uint32_t>(cachedTotalWeight_ * 5u, 64u);
	if (consensus > 1800u && cachedTotalWeight_ >= 2u) {
		conf = std::max<uint32_t>(conf, 56u);
	}
	const uint32_t blended = ((64u - conf) * PROB_HALF + conf * rawP + 32u) >> 6;
	return clampProb(static_cast<int32_t>(blended));
}

// ============================================================================
// BLOCK 5 OF 6: END-OF-BYTE CURSOR ADVANCE & WORD ACCUMULATION (bitIdx == 7)
// ============================================================================
inline void OnlineWordTrie::advanceByte(uint8_t completedByte, const ContextSnapshot& snap) noexcept {
	if ((snap.atWordStart || snap.atDelimiter) && !snap.inEscapeSeq) {
		auto& row = onsetCtxHist_[lastOnsetBucket_];
		if (row[completedByte] < 65000u) {
			++row[completedByte];
		} else {
			for (size_t i = 0; i < 256u; ++i) {
				row[i] >>= 1;
			}
		}
	}
	if (completedByte == WikiPreTransform::ESC_BYTE || snap.inEscapeSeq) {
		if (curWordLen_ > 0) {
			insertCompletedWord();
		}
		activeNode_ = 0;
		return;
	}
	
///
	
	const bool isUtf8Byte = (completedByte >= 0x80u && completedByte != WikiPreTransform::ESC_BYTE);
	const bool isLexChar  = isAsciiAlpha(completedByte) ||
	                        isAsciiDigit(completedByte) ||
	                        (completedByte == '\'' && curWordLen_ > 0) ||
	                        isUtf8Byte;

							 
///
							 
	if (isLexChar) {
		if (curWordLen_ < MAX_TRACKED_LEN) {
			curWordBuf_[curWordLen_++] = completedByte;
		}
		if (activeNode_ != INVALID_NODE) {
			uint8_t normCh = toAsciiLower(completedByte);
			activeNode_ = findChild(activeNode_, normCh);
		}
	} else {
		if (curWordLen_ > 0) {
			insertCompletedWord();
		}
		activeNode_ = 0;
	}
}

// ============================================================================
// BLOCK 6 OF 6: COMPLETED WORD INSERTION, STEM-SUFFIX RECORDING & MORPH TAGGING
// ============================================================================
inline void OnlineWordTrie::insertCompletedWord() noexcept {
	if (curWordLen_ == 0) return;

	// 1. Insert surface word into 2M-node prefix trie
	uint32_t curr = 0;
	for (uint8_t i = 0; i < curWordLen_; ++i) {
		uint8_t rawCh    = curWordBuf_[i];
		uint8_t normCh   = toAsciiLower(rawCh);
		bool    isUpper  = isAsciiUpper(rawCh);
		bool    isSuffix = (curWordLen_ >= 5 && i >= static_cast<uint8_t>(curWordLen_ - 3));
		curr = getOrCreateChild(curr, normCh, isUpper, isSuffix);
		if (curr == INVALID_NODE) {
			break;
		}
	}
	if (curr != INVALID_NODE && curr < allocatedNodes_) {
		if (nodes_[curr].endCount < 0xFFFEu) {
			++nodes_[curr].endCount;
		}
	}

	// 2. Record stem -> suffix mapping into 4-way stemSuffixHist_ for morphological sharing
	uint8_t stemLen = curWordLen_;
	const uint32_t sHash = extractStemAndSuffix(curWordBuf_.data(), curWordLen_, stemLen);
	if (sHash != 0 && curWordLen_ >= stemLen) {
		const uint8_t suffLen = static_cast<uint8_t>(std::min<uint8_t>(curWordLen_ - stemLen, 8u));
		std::array<uint8_t, 8> suffBytes{};
		for (uint8_t k = 0; k < suffLen; ++k) {
			suffBytes[k] = toAsciiLower(curWordBuf_[stemLen + k]);
		}

		auto& bkt = stemSuffixHist_[sHash & STEM_END_MASK];
		size_t   victimWay = 0;
		uint16_t minCount  = 0xFFFFu;
		bool     merged    = false;

		for (size_t w = 0; w < 4u; ++w) {
			StemSuffixEntry& e = bkt[w];
			if (e.count > 0 && e.stemHash == sHash && e.len == suffLen &&
			    (suffLen == 0 || std::memcmp(e.suffix.data(), suffBytes.data(), suffLen) == 0)) {
				if (e.count < 250u) {
					++e.count;
				} else {
					for (size_t k = 0; k < 4u; ++k) bkt[k].count >>= 1;
				}
				merged = true;
				break;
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

		if (!merged) {
			StemSuffixEntry& dst = bkt[victimWay];
			dst.stemHash = sHash;
			dst.count    = 1u;
			dst.len      = suffLen;
			dst.suffix   = suffBytes;
		}
	}

	++totalWords_;
	curWordLen_ = 0;
}

} // namespace v9plus
