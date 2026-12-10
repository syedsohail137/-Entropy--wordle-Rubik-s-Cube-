// ============================================================================
// BLOCK 1 OF 6: HEADER & UTF8CODEPOINTEXPERT CLASS DECLARATION (v9 + IPA)
// ============================================================================
#pragma once

#include "CoreTypes.hpp"
#include "ParserFSM.hpp"
#include "WikiPreTransform.hpp"
#include <array>
#include <vector>
#include <cstdint>
#include <cstring>
#include <algorithm>

namespace v9plus {

// ============================================================================
// v9 TEAM D SPECIALIST (E30_Utf8Codepoint: Word-Anchored UTF-8, IPA & Tile Model)
// Tracks exact & equivalence-class Unicode tiles (with dedicated IPA Extensions
// U+0250..U+02FF and Combining Diacritics U+0300..U+036F), phonetic /.../ spans,
// and Top-32 IPA pronunciation priors for Wikipedia articles.
// ============================================================================
class Utf8CodepointExpert {
public:
	static constexpr size_t NUM_BUCKETS_TBL = 1u << 17; // 131,072 hash buckets
	static constexpr size_t WAYS            = 8;        // 8-way associative candidates
	static constexpr size_t MAX_CANDIDATES  = 24;

	Utf8CodepointExpert() {
		reset();
	}

	void reset() noexcept;

	// Tier 0: Builds active codepoint candidates once at start of a UTF-8 sequence
	void prepareByte(const ContextSnapshot& snap) noexcept;

	// Tier 1: Exact causal bit probability marginalized over active UTF-8 candidates
	uint16_t predictBit(const ContextSnapshot& snap) const noexcept;

	// Post-bit hook (aligned with HutterEngine::updateModels)
	void updateBit(int /*bit*/) noexcept {}

	// End-of-byte: Advances UTF-8 byte state & commits completed codepoints
	void advanceByte(uint8_t byte, const ContextSnapshot& snap) noexcept;

private:
	struct Entry {
		uint32_t cp    = 0;
		uint16_t count = 0;
	};

	using BucketRow = std::array<Entry, WAYS>;

	struct Candidate {
		uint32_t cp       = 0;
		uint32_t weight   = 0;
		uint8_t  len      = 0;
		uint8_t  bytes[4] = {0, 0, 0, 0};
	};

	struct IpaPrior {
		uint32_t cp;
		uint8_t  weight;
	};

	// High-frequency IPA codepoints in Wikipedia pronunciations (/.../ and [...])
	static constexpr std::array<IpaPrior, 32> CORE_IPA_PRIORS = {{
			{ 0x0259u, 14 }, // ə (schwa)
			{ 0x02C8u, 13 }, // ˈ (primary stress)
			{ 0x026Au, 11 }, // ɪ (near-close front unrounded)
			{ 0x02D0u, 10 }, // ː (triangular colon length mark)
			{ 0x02CCu,  8 }, // ˌ (secondary stress)
			{ 0x0283u,  8 }, // ʃ (voiceless postalveolar fricative)
			{ 0x025Bu,  7 }, // ɛ (open-mid front unrounded)
			{ 0x00E6u,  7 }, // æ (near-open front unrounded)
			{ 0x0251u,  7 }, // ɑ (open back unrounded)
			{ 0x0254u,  7 }, // ɔ (open-mid back rounded)
			{ 0x028Au,  6 }, // ʊ (near-close back rounded)
			{ 0x028Cu,  6 }, // ʌ (open-mid back unrounded)
			{ 0x025Cu,  6 }, // ɜ (open-mid central unrounded)
			{ 0x014Bu,  6 }, // ŋ (velar nasal)
			{ 0x03B8u,  5 }, // θ (voiceless dental fricative)
			{ 0x00F0u,  5 }, // ð (voiced dental fricative)
			{ 0x0292u,  5 }, // ʒ (voiced postalveolar fricative)
			{ 0x0279u,  5 }, // ɹ (alveolar approximant)
			{ 0x0261u,  4 }, // ɡ (IPA voiced velar plosive)
			{ 0x0252u,  4 }, // ɒ (open back rounded)
			{ 0x0268u,  4 }, // ɨ (close central unrounded)
			{ 0x027Eu,  4 }, // ɾ (alveolar tap)
			{ 0x0281u,  4 }, // ʁ (voiced uvular fricative)
			{ 0x0294u,  3 }, // ʔ (glottal stop)
			{ 0x02B0u,  3 }, // ʰ (aspiration modifier)
			{ 0x02B2u,  3 }, // ʲ (palatalization modifier)
			{ 0x02B7u,  3 }, // ʷ (labialization modifier)
			{ 0x0303u,  3 }, // ̃ (combining tilde / nasalization)
			{ 0x0329u,  3 }, // ̩ (combining vertical line below / syllabic)
			{ 0x0361u,  3 }, // ͡ (combining double inverted breve / affricate tie)
			{ 0x0272u,  3 }, // ɲ (palatal nasal)
			{ 0x028Eu,  3 }  // ʎ (palatal lateral approximant)
		}
	};

	std::vector<BucketRow> exactTbl_{};
	std::vector<BucketRow> classTbl_{};

	std::array<uint32_t, 4> cpHist_{};
	std::array<uint8_t,  4> tileHist_{};

	uint32_t curCp_          = 0;
	uint8_t  utf8BytesRead_  = 0;
	uint8_t  utf8Expected_   = 1;
	bool     inIpaSpan_      = false;
	uint8_t  ipaOpenDelim_   = 0;

	Candidate cands_[MAX_CANDIDATES] {};
	uint8_t   candCount_       = 0;
	uint64_t  seqExact3Hash_   = 0;
	uint64_t  seqClass3Hash_   = 0;
	bool      seqHashesValid_  = false;

	static constexpr bool isIpaCodepoint(uint32_t cp) noexcept {
		return (cp >= 0x0250u && cp <= 0x036Fu) ||
		       cp == 0x00E6u || cp == 0x00F0u || cp == 0x014Bu || cp == 0x03B8u;
	}

	static uint8_t  classifyTile(uint32_t cp) noexcept;
	static uint8_t  encodeUtf8(uint32_t cp, uint8_t out[4]) noexcept;
	static uint64_t buildMetatileSeed(const ContextSnapshot& snap, bool inIpa) noexcept;

	void addOrBoostCandidate(uint32_t cp, uint32_t addWeight) noexcept;
	void buildCandidates(const ContextSnapshot& snap) noexcept;
	static void insertTable(std::vector<BucketRow>& tbl, size_t bucket, uint32_t cp) noexcept;
	void commitCodepoint(uint32_t cp, const ContextSnapshot& snap) noexcept;
};

// ============================================================================
// BLOCK 2 OF 6: RESET, TIER-0 CANDIDATE BUILD & TIER-1 BIT MARGINALIZATION
// ============================================================================
inline void Utf8CodepointExpert::reset() noexcept {
	exactTbl_.assign(NUM_BUCKETS_TBL, BucketRow{});
	classTbl_.assign(NUM_BUCKETS_TBL, BucketRow{});
	cpHist_.fill(0x20u);
	tileHist_.fill(0);
	curCp_          = 0;
	utf8BytesRead_  = 0;
	utf8Expected_   = 1;
	inIpaSpan_      = false;
	ipaOpenDelim_   = 0;
	candCount_      = 0;
	seqExact3Hash_  = 0;
	seqClass3Hash_  = 0;
	seqHashesValid_ = false;
}

inline void Utf8CodepointExpert::prepareByte(const ContextSnapshot& snap) noexcept {
	if (snap.inEscapeSeq || !isExpertActive(snap.activeExpertMask, E30_Utf8Codepoint)) {
		candCount_ = 0;
		return;
	}

	if (utf8BytesRead_ == 0) {
		buildCandidates(snap);
	}
}

inline uint16_t Utf8CodepointExpert::predictBit(const ContextSnapshot& snap) const noexcept {
	if (snap.inEscapeSeq || !isExpertActive(snap.activeExpertMask, E30_Utf8Codepoint) || candCount_ == 0) {
		return PROB_HALF;
	}

	const uint8_t bIdx    = utf8BytesRead_;
	const uint8_t bitPos  = static_cast<uint8_t>(7 - snap.bitIdx);
	const uint8_t prefMsk = snap.partialMask;
	const uint8_t prefVal = snap.partialByte;

	uint32_t w0 = 0;
	uint32_t w1 = 0;

	for (uint8_t i = 0; i < candCount_; ++i) {
		const Candidate& c = cands_[i];
		if (bIdx >= c.len) continue;
		uint8_t cb = c.bytes[bIdx];
		if ((cb & prefMsk) != prefVal) continue;

		if ((cb >> bitPos) & 1u) {
			w1 += c.weight;
		} else {
			w0 += c.weight;
		}
	}

	uint32_t tot = w0 + w1;
	if (tot == 0) return PROB_HALF;

	// Blend with neutral midpoint proportional to total candidate confidence
	uint32_t rawP    = (w1 * 4096u + (tot >> 1)) / tot;
	uint32_t conf    = std::min<uint32_t>(tot, 64u);
	uint32_t blended = (rawP * conf + PROB_HALF * (64u - conf)) >> 6;
	return clampProb(static_cast<int>(blended));
}
// ============================================================================
// BLOCK 3 OF 6: END-OF-BYTE UTF-8 SEQUENCE STATE MACHINE & ESCAPE ISOLATION
// ============================================================================
inline void Utf8CodepointExpert::advanceByte(uint8_t byte, const ContextSnapshot& snap) noexcept {
	// Ignore WikiPreTransform escape sentinels (0xFE) and escape opcode bytes
	if (byte == WikiPreTransform::ESC_BYTE || snap.inEscapeSeq) {
		curCp_          = 0;
		utf8BytesRead_  = 0;
		utf8Expected_   = 1;
		candCount_      = 0;
		seqHashesValid_ = false;
		inIpaSpan_      = false;
		ipaOpenDelim_   = 0;
		return;
	}

	if (utf8BytesRead_ == 0) {
		if (byte < 0x80u) {
			commitCodepoint(byte, snap);
			return;
		} else if ((byte & 0xE0u) == 0xC0u && byte >= 0xC2u) {
			curCp_         = byte & 0x1Fu;
			utf8Expected_  = 2;
			utf8BytesRead_ = 1;
			return;
		} else if ((byte & 0xF0u) == 0xE0u) {
			curCp_         = byte & 0x0Fu;
			utf8Expected_  = 3;
			utf8BytesRead_ = 1;
			return;
		} else if ((byte & 0xF8u) == 0xF0u && byte <= 0xF4u) {
			curCp_         = byte & 0x07u;
			utf8Expected_  = 4;
			utf8BytesRead_ = 1;
			return;
		} else {
			commitCodepoint(byte, snap);
			return;
		}
	}

	// Continuation byte 10xxxxxx
	if ((byte & 0xC0u) == 0x80u) {
		curCp_ = (curCp_ << 6) | (byte & 0x3Fu);
		++utf8BytesRead_;
		if (utf8BytesRead_ >= utf8Expected_) {
			uint32_t finished = curCp_;
			curCp_         = 0;
			utf8BytesRead_ = 0;
			utf8Expected_  = 1;
			commitCodepoint(finished, snap);
		}
	} else {
		// Malformed sequence recovery: drop stale multi-byte hashes and commit byte
		curCp_          = 0;
		utf8BytesRead_  = 0;
		utf8Expected_   = 1;
		seqHashesValid_ = false;
		commitCodepoint(byte, snap);
	}
}

// ============================================================================
// BLOCK 4 OF 6: EQUIVALENCE-CLASS TILE MAPPER (WITH IPA), UTF-8 ENCODER & SEED
// ============================================================================
inline uint8_t Utf8CodepointExpert::classifyTile(uint32_t cp) noexcept {
	if (cp == ' ' || cp == '\n' || cp == '\t') return 1;  // Whitespace boundary
	if (cp >= 'A' && cp <= 'Z')                return 2;  // ASCII Upper
	if (cp >= 'a' && cp <= 'z')                return 3;  // ASCII Lower
	if (cp >= '0' && cp <= '9')                return 4;  // Digit
	if (cp < 0x80u)                            return 5;  // ASCII Punct / Markup
	if (cp >= 0x0250u && cp <= 0x02FFu)        return 14; // IPA Extensions & Spacing Modifiers (ə, ˈ, ˌ, ː, ɪ, ʃ, ɔ)
	if (cp >= 0x0300u && cp <= 0x036Fu)        return 15; // Combining Diacritical Marks (nasalization, tie bars)
	if (cp >= 0x00C0u && cp <= 0x024Fu)        return 6;  // Latin Extended
	if (cp >= 0x0370u && cp <= 0x052Fu)        return 7;  // Greek / Cyrillic
	if (cp >= 0x0590u && cp <= 0x06FFu)        return 8;  // Hebrew / Arabic
	if (cp >= 0x0900u && cp <= 0x097Fu)        return 9;  // Devanagari
	if (cp >= 0x0980u && cp <= 0x0DFFu)        return 10; // Other Indic
	if (cp >= 0x3040u && cp <= 0x30FFu)        return 11; // Hiragana / Katakana
	if (cp >= 0x4E00u && cp <= 0x9FFFu)        return 12; // CJK Unified Ideographs
	return 13;                                            // Other Unicode
}
inline uint8_t Utf8CodepointExpert::encodeUtf8(uint32_t cp, uint8_t out[4]) noexcept {
	if (cp < 0x80u) {
		out[0] = static_cast<uint8_t>(cp);
		return 1;
	} else if (cp < 0x800u) {
		out[0] = static_cast<uint8_t>(0xC0u | (cp >> 6));
		out[1] = static_cast<uint8_t>(0x80u | (cp & 0x3Fu));
		return 2;
	} else if (cp < 0x10000u) {
		out[0] = static_cast<uint8_t>(0xE0u | (cp >> 12));
		out[1] = static_cast<uint8_t>(0x80u | ((cp >> 6) & 0x3Fu));
		out[2] = static_cast<uint8_t>(0x80u | (cp & 0x3Fu));
		return 3;
	} else {
		out[0] = static_cast<uint8_t>(0xF0u | (cp >> 18));
		out[1] = static_cast<uint8_t>(0x80u | ((cp >> 12) & 0x3Fu));
		out[2] = static_cast<uint8_t>(0x80u | ((cp >> 6) & 0x3Fu));
		out[3] = static_cast<uint8_t>(0x80u | (cp & 0x3Fu));
		return 4;
	}
}
inline uint64_t Utf8CodepointExpert::buildMetatileSeed(const ContextSnapshot& snap, bool inIpa) noexcept {
	uint64_t slot =
	    (static_cast<uint64_t>(inIpa ? 1u : 0u)     << 31) |
	    (static_cast<uint64_t>(snap.activeBucket)   << 24) |
	    (static_cast<uint64_t>(snap.markupLeadMask) << 16) |
	    (static_cast<uint64_t>(snap.sentenceStart)  << 8)  |
	    static_cast<uint8_t>(snap.prevPos);
	uint64_t wordAnchor = snap.atWordStart ? static_cast<uint64_t>(snap.prevWordHash)
	                      : static_cast<uint64_t>(snap.curWordHash);
	return hashCombine(0xE300u, slot ^ (wordAnchor << 32));
}
// ============================================================================
// BLOCK 5 OF 6: CANDIDATE MERGING, SYNCHRONIZED 8-WAY LOOKUP & IPA PRIORS
// ============================================================================
inline void Utf8CodepointExpert::addOrBoostCandidate(uint32_t cp, uint32_t addWeight) noexcept {
	for (uint8_t i = 0; i < candCount_; ++i) {
		if (cands_[i].cp == cp) {
			cands_[i].weight += addWeight;
			return;
		}
	}
	if (candCount_ < MAX_CANDIDATES) {
		Candidate& c = cands_[candCount_++];
		c.cp     = cp;
		c.weight = addWeight;
		c.len    = encodeUtf8(cp, c.bytes);
	}
}
inline void Utf8CodepointExpert::buildCandidates(const ContextSnapshot& snap) noexcept {
	candCount_ = 0;
	const bool likelyIpaStart = (snap.b1 == '/' || snap.b1 == '[' || snap.b1 == '|') &&
	                            (snap.inWikiMarkup || snap.bracketDepth > 0 ||
	                             snap.prevPos == PosTag::PREP_IN || snap.prevPos == PosTag::PREP);
	const bool effectiveIpa = inIpaSpan_ || likelyIpaStart;
	const uint64_t meta = buildMetatileSeed(snap, effectiveIpa);
	// 1. Exact Codepoint Order-3 + Word-Anchored Metatile Context
	seqExact3Hash_ = hashCombine(meta,
	                             (static_cast<uint64_t>(cpHist_[1]) << 32) ^
	                             (static_cast<uint64_t>(cpHist_[2]) << 16) ^ cpHist_[3]);
	const size_t bExact3 = seqExact3Hash_ & (NUM_BUCKETS_TBL - 1);
	for (size_t w = 0; w < WAYS; ++w) {
		if (exactTbl_[bExact3][w].count > 0) {
			addOrBoostCandidate(exactTbl_[bExact3][w].cp, exactTbl_[bExact3][w].count * 4u);
		}
	}
	// 2. Tile Equivalence-Class Order-3 + Word-Anchored Syntactic Slot
	const uint32_t tileSeq = (static_cast<uint32_t>(tileHist_[0]) << 24) |
	                         (static_cast<uint32_t>(tileHist_[1]) << 16) |
	                         (static_cast<uint32_t>(tileHist_[2]) << 8)  |
	                         tileHist_[3];
	seqClass3Hash_ = hashCombine(meta ^ 0x9E37u, tileSeq);
	const size_t bClass3 = seqClass3Hash_ & (NUM_BUCKETS_TBL - 1);
	for (size_t w = 0; w < WAYS; ++w) {
		if (classTbl_[bClass3][w].count > 0) {
			addOrBoostCandidate(classTbl_[bClass3][w].cp, classTbl_[bClass3][w].count * 2u);
		}
	}
	// 3. Wikipedia IPA Pronunciation Prior when inside /.../ or [...] phonetic spans
	if (effectiveIpa && candCount_ < MAX_CANDIDATES) {
		for (const auto& ipa : CORE_IPA_PRIORS) {
			if (candCount_ >= MAX_CANDIDATES) break;
			uint32_t w = ipa.weight;
			// After primary/secondary stress mark (ˈ or ˌ), IPA vowels/consonants follow; suppress duplicate stress
			if ((cpHist_[3] == 0x02C8u || cpHist_[3] == 0x02CCu) &&
			        (ipa.cp == 0x02C8u || ipa.cp == 0x02CCu || ipa.cp == 0x02D0u)) {
				continue;
			}
			addOrBoostCandidate(ipa.cp, w);
		}
	}
	seqHashesValid_ = true;
}
// ============================================================================
// BLOCK 6 OF 6: 8-WAY LFU TABLE INSERTION & SYNCHRONIZED CODEPOINT COMMIT
// ============================================================================
inline void Utf8CodepointExpert::insertTable(
    std::vector<BucketRow>& tbl, size_t bucket, uint32_t cp) noexcept
{
	size_t   minIdx = 0;
	uint16_t minCnt = 0xFFFFu;
	for (size_t w = 0; w < WAYS; ++w) {
		if (tbl[bucket][w].cp == cp && tbl[bucket][w].count > 0) {
			if (tbl[bucket][w].count < 250u) {
				++tbl[bucket][w].count;
			} else {
				for (size_t k = 0; k < WAYS; ++k) tbl[bucket][k].count >>= 1;
			}
			return;
		}
		if (tbl[bucket][w].count < minCnt) {
			minCnt = tbl[bucket][w].count;
			minIdx = w;
		}
	}
	tbl[bucket][minIdx] = { cp, 1 };
}
inline void Utf8CodepointExpert::commitCodepoint(uint32_t cp, const ContextSnapshot& snap) noexcept {
	// Track /.../ and [...] IPA phonetic transcription spans
	if (cp == '/' || cp == '[') {
		ipaOpenDelim_ = static_cast<uint8_t>(cp);
	} else if (isIpaCodepoint(cp)) {
		inIpaSpan_ = true;
	} else if (inIpaSpan_) {
		if ((ipaOpenDelim_ == '/' && cp == '/') ||
		        (ipaOpenDelim_ == '[' && cp == ']') ||
		        cp == '\n' || cp == '<' || cp == '}') {
			inIpaSpan_    = false;
			ipaOpenDelim_ = 0;
		}
	} else if (cp == ' ' || cp == '\n' || cp == '<' || cp == '>') {
		ipaOpenDelim_ = 0;
	}
	uint64_t hExact3 = seqExact3Hash_;
	uint64_t hClass3 = seqClass3Hash_;
	if (!seqHashesValid_) {
		const uint64_t meta = buildMetatileSeed(snap, inIpaSpan_);
		hExact3 = hashCombine(meta,
		                      (static_cast<uint64_t>(cpHist_[1]) << 32) ^
		                      (static_cast<uint64_t>(cpHist_[2]) << 16) ^ cpHist_[3]);
		const uint32_t tileSeq = (static_cast<uint32_t>(tileHist_[0]) << 24) |
		                         (static_cast<uint32_t>(tileHist_[1]) << 16) |
		                         (static_cast<uint32_t>(tileHist_[2]) << 8)  |
		                         tileHist_[3];
		hClass3 = hashCombine(meta ^ 0x9E37u, tileSeq);
	}
	insertTable(exactTbl_, hExact3 & (NUM_BUCKETS_TBL - 1), cp);
	insertTable(classTbl_, hClass3 & (NUM_BUCKETS_TBL - 1), cp);
	seqHashesValid_ = false;
	// Shift codepoint & equivalence-class tile histories
	cpHist_[0] = cpHist_[1];
	cpHist_[1] = cpHist_[2];
	cpHist_[2] = cpHist_[3];
	cpHist_[3] = cp;
	tileHist_[0] = tileHist_[1];
	tileHist_[1] = tileHist_[2];
	tileHist_[2] = tileHist_[3];
	tileHist_[3] = classifyTile(cp);
}
} // namespace v9plus