// ============================================================================
// BLOCK 1 OF 6: CORE CONSTANTS, PROBABILITY MATH & STRETCH / SQUASH LUTS (v9)
// ============================================================================
#pragma once

#include <cstdint>
#include <cstddef>
#include <array>
#include <cmath>
#include <algorithm>

namespace v9plus {

// ============================================================================
// FIXED-POINT 12-BIT PROBABILITY & LOGIT SCALING CONSTANTS
// ============================================================================
inline constexpr uint16_t PROB_MIN     = 1;
inline constexpr uint16_t PROB_MAX     = 4095;
inline constexpr uint16_t PROB_HALF    = 2048;
inline constexpr int32_t  LOGIT_SCALE  = 256; // 1.0 natural logit = 256 units
inline constexpr int32_t  LOGIT_MIN    = -2048;
inline constexpr int32_t  LOGIT_MAX    = 2047;

inline constexpr uint16_t clampProb(int32_t p) noexcept {
	if (p < static_cast<int32_t>(PROB_MIN)) return PROB_MIN;
	if (p > static_cast<int32_t>(PROB_MAX)) return PROB_MAX;
	return static_cast<uint16_t>(p);
}

inline constexpr int32_t clampLogit(int32_t l) noexcept {
	if (l < LOGIT_MIN) return LOGIT_MIN;
	if (l > LOGIT_MAX) return LOGIT_MAX;
	return l;
}

// ============================================================================
// COMPILE-TIME / INLINE STRETCH & SQUASH LOOKUP TABLES
// ============================================================================
struct LogitTables {
	std::array<int16_t, 4097>  stretchTab{};
	std::array<uint16_t, 4096> squashTab{};

	LogitTables() noexcept {
		for (int p = 0; p <= 4096; ++p) {
			double clamped = std::clamp(static_cast<double>(p) / 4096.0, 1e-6, 1.0 - 1e-6);
			double lg = std::log(clamped / (1.0 - clamped)) * static_cast<double>(LOGIT_SCALE);
			stretchTab[p] = static_cast<int16_t>(clampLogit(static_cast<int32_t>(std::lround(lg))));
		}
		for (int i = 0; i < 4096; ++i) {
			double lg = static_cast<double>(i - 2048) / static_cast<double>(LOGIT_SCALE);
			double pr = 1.0 / (1.0 + std::exp(-lg));
			int32_t q = static_cast<int32_t>(std::lround(pr * 4096.0));
			squashTab[i] = clampProb(q);
		}
	}
};

inline const LogitTables& getLogitTables() noexcept {
	static const LogitTables tabs;
	return tabs;
}

inline int16_t stretch(uint16_t p) noexcept {
	return getLogitTables().stretchTab[clampProb(p)];
}

inline uint16_t squash(int32_t logit) noexcept {
	int32_t idx = clampLogit(logit) + 2048;
	return getLogitTables().squashTab[idx];
}

// ============================================================================
// BLOCK 2 OF 6: FAST DETERMINISTIC HASH MIXERS & v9-REGIME BUCKETS
// ============================================================================
inline constexpr uint32_t mix32(uint32_t h) noexcept {
	h ^= h >> 16;
	h *= 0x85ebca6bu;
	h ^= h >> 13;
	h *= 0xc2b2ae35u;
	h ^= h >> 16;
	return h;
}

inline constexpr uint64_t mix64(uint64_t h) noexcept {
	h ^= h >> 30;
	h *= 0xbf58476d1ce4e5b9ULL;
	h ^= h >> 27;
	h *= 0x94d049bb133111ebULL;
	h ^= h >> 31;
	return h;
}
//change after 1.291gb
inline constexpr uint64_t hashCombine(uint64_t seed, uint64_t val) noexcept {
	return mix64(seed ^ (val + 0x9e3779b97f4a7c15ULL + (seed << 6) + (seed >> 2)));
}

// ============================================================================
// v10 16-BIT GRAMMATICAL EXPECTATION STATE PACKER ("What To Do" Rules)
// Encodes Subject-Verb Number, Auxiliary-to-Participle Chain, Determiner
// Agreement, Time/Place Preposition Frames & Sentence Capitalization State.
// ============================================================================
template <typename SnapT>
inline constexpr uint16_t packGrammaticalExpectation16(const SnapT& snap) noexcept {
	// Bits 0..2 (3 bits): Determiner / Quantifier expectation class
	//   1 = DET_A/DET_AN (expects singular noun/adj)
	//   2 = DET_THE/DET_POSS (expects noun/adj/superlative)
	//   3 = DET_DEM_QUANT (expects plural/quantified noun)
	//   4 = PREP_TIME_SPACE (in/on/at -> expects month/year/day/time/place)
	//   5 = PREP_REL_AGENT (of/by/for/to -> expects NP or infinitive)
	uint32_t detClass = 0u;
	const uint8_t pPos = static_cast<uint8_t>(snap.prevPos);
	if (pPos == 1u || pPos == 2u) {
		detClass = 1u; // DET_A, DET_AN
	} else if (pPos == 3u || pPos == 26u) {
		detClass = 2u; // DET_THE, DET_POSS
	} else if (pPos == 25u) {
		detClass = 3u; // DET_DEM_QUANT
	} else if (pPos == 12u || pPos == 4u) {
		detClass = 4u; // PREP_IN, PREP (on/at)
	} else if (pPos == 11u || pPos == 13u || pPos == 14u || pPos == 15u) {
		detClass = 5u; // PREP_OF, PREP_TO, PREP_BY, PREP_FOR
	}

	// Bits 3..5 (3 bits): Auxiliary / Verb-Valency chain expectation
	//   1 = AUX_BE / AUX_BE_NONFIN (expects V-ing, V-ed passive, or predicate Adj/NP)
	//   2 = AUX_HAVE / AUX_HAVE_INF (expects V-ed past participle)
	//   3 = AUX_MODAL (expects base V-inf)
	//   4 = FINITE_VERB (VERB_ED / VERB_3SG / VERB_INF -> expects object NP / adverb / PP)
	//   5 = VERB_ING (progressive/gerund)
	uint32_t auxClass = 0u;
	if (pPos == 6u || pPos == 27u) {
		auxClass = 1u;
	} else if (pPos == 7u || pPos == 28u) {
		auxClass = 2u;
	} else if (pPos == 20u) {
		auxClass = 3u;
	} else if (pPos == 16u || pPos == 18u || pPos == 24u) {
		auxClass = 4u;
	} else if (pPos == 17u) {
		auxClass = 5u;
	}

	// Bits 6..11 (6 bits): Clause & Agreement state flags
	const uint32_t flags =
	    (snap.sentenceStart      ? 1u  : 0u) |
	    (snap.subjectIsPlural    ? 2u  : 0u) |
	    (snap.clauseHasVerb      ? 4u  : 0u) |
	    (snap.inProperNounPhrase ? 8u  : 0u) |
	    (snap.inWikiLinkPipe     ? 16u : 0u) |
	    (snap.prevWordInPage     ? 32u : 0u);

	// Bits 12..15 (4 bits): Clause word distance bin (0..15)
	const uint32_t distBin = (snap.wordsSinceClauseStart > 15u) ? 15u : static_cast<uint32_t>(snap.wordsSinceClauseStart);

	return static_cast<uint16_t>(
	    (distBin  << 12) |
	    (flags    << 6)  |
	    (auxClass << 3)  |
	    detClass);
}


enum class Bucket : uint8_t {
	SENTENCE_GRAM   = 0, // B0: Sentence/clause grammar & word-category onsets
	NOUN_ENTITY     = 1, // B1: Proper names, <title> entities & noun stems
	VERB_MORPH      = 2, // B2: Verbs, inflections (-ing, -ed, -ize) & derivational tails
	PARTICLE_GLUE   = 3, // B3: Closed-class articles, prepositions, conjunctions & glue
	NUM_STRUCT_UTF8 = 4, // B4: Numbers, chrono, UTF-8 codepoints, XML/HTML & Wiki markup
	COUNT           = 5,

	// Backward-compatible aliases so untouched specialist headers compile cleanly
	ESC_STRUCT      = NUM_STRUCT_UTF8,
	WIKI_MK         = NUM_STRUCT_UTF8,
	WRD_STR_CAP     = SENTENCE_GRAM,
	WRD_STR_LOW     = SENTENCE_GRAM,
	MID_WRD         = NOUN_ENTITY,
	MORPH_TAIL      = VERB_MORPH,
	NUM_GRAM        = PARTICLE_GLUE,
	XML_TAG         = NUM_STRUCT_UTF8,
	WRD_STR         = SENTENCE_GRAM,
	GRAM_PART       = PARTICLE_GLUE,
	NUMB_SYM        = NUM_STRUCT_UTF8
};

inline constexpr size_t NUM_BUCKETS = static_cast<size_t>(Bucket::COUNT);

inline constexpr const char* bucketName(Bucket b) noexcept {
	switch (b) {
	case Bucket::SENTENCE_GRAM:
		return "B0_SENTENCE_GRAM";
	case Bucket::NOUN_ENTITY:
		return "B1_NOUN_ENTITY";
	case Bucket::VERB_MORPH:
		return "B2_VERB_MORPH";
	case Bucket::PARTICLE_GLUE:
		return "B3_PARTICLE_GLUE";
	case Bucket::NUM_STRUCT_UTF8:
		return "B4_NUM_STRUCT_UTF8";
	default:
		return "B_UNKNOWN";
	}
}

// ============================================================================
// BLOCK 3 OF 6: 33-SPECIALIST REGISTRY & v9-SEMI-FINAL MACRO-SQUAD MASKS
// ============================================================================
inline constexpr size_t NUM_TEAMS = 5;

enum ExpertId : uint8_t {
	// Sub-Squad W1: Subword & Local Byte N-Grams (7 experts -> SQUAD_WORDS)
	E00_Order0          = 0,
	E01_Order1          = 1,
	E02_Order2          = 2,
	E03_Order3          = 3,
	E04_Order4          = 4,
	E05_Order5          = 5,
	E06_Order6          = 6,

	// Sub-Squad S1: Long-Range & Skip-Gram Clause Contexts (6 experts -> SQUAD_SENTENCES)
	E07_Order7          = 7,
	E08_Order8          = 8,
	E09_Order9          = 9,
	E10_Gap13           = 10,
	E11_Gap14           = 11,
	E12_Gap25           = 12,

	// Sub-Squad S2: Indirect & Deep 128MB Ring Memory (3 experts -> SQUAD_SENTENCES)
	E13_Indir1          = 13,
	E14_Indir2          = 14,
	E24_MultiMatch      = 24,

	// Sub-Squad S3: Sentence Grammar, Word Bigrams & Syntax FSM (6 experts -> SQUAD_SENTENCES)
	E15_Word1_Prefix    = 15,
	E16_Word2_Bigram    = 16,
	E17_POS_Tag         = 17,
	E18_WordShape       = 18,
	E19_SyntaxFSM       = 19,
	E32_WordBigramCache = 32,

	// Sub-Squad W2: Lexical, UTF-8 Codepoint & Greco-Latin Morphology (7 experts -> SQUAD_WORDS)
	E20_BuckwStem1      = 20,
	E21_BuckwStem2      = 21,
	E22_MorphAffixRole  = 22,
	E23_Phonotactic     = 23,
	E29_OnlineLexicon   = 29,
	E30_Utf8Codepoint   = 30,
	E31_WpmeMorph       = 31,

	// Sub-Squad S4 + W3: 2D Document Layout vs. Numeric/Burst/PPM-D+ (4 experts)
	E25_ColStruct       = 25, // -> SQUAD_SENTENCES (2D line/pipe document geometry)
	E26_NumChrono       = 26, // -> SQUAD_WORDS (numbers, dates, currency & symbols)
	E27_LocalBurst      = 27, // -> SQUAD_WORDS (64KB local token burst)
	E28_PPMD            = 28, // -> SQUAD_WORDS (variable-order PPM-D+ stream)

	EXPERT_COUNT        = 33
};

inline constexpr size_t NUM_EXPERTS = static_cast<size_t>(ExpertId::EXPERT_COUNT);

inline constexpr uint64_t expertBit(int e) noexcept {
	return (e >= 0 && e < static_cast<int>(NUM_EXPERTS)) ? (1ULL << e) : 0ULL;
}

inline constexpr bool isExpertActive(uint64_t mask, int e) noexcept {
	return ((mask >> e) & 1ULL) != 0ULL;
}

// ============================================================================
// v9 SEMI-FINAL MACRO-SQUADS: SQUAD_WORDS (17) vs. SQUAD_SENTENCES (16)
// ============================================================================
inline constexpr uint64_t SQUAD_WORDS_MASK =
    expertBit(E00_Order0)        | expertBit(E01_Order1)       | expertBit(E02_Order2) |
    expertBit(E03_Order3)        | expertBit(E04_Order4)       | expertBit(E05_Order5) |
    expertBit(E06_Order6)        |
    expertBit(E20_BuckwStem1)    | expertBit(E21_BuckwStem2)   |
    expertBit(E22_MorphAffixRole)| expertBit(E23_Phonotactic)  |
    expertBit(E29_OnlineLexicon) | expertBit(E30_Utf8Codepoint)|
    expertBit(E31_WpmeMorph)     |
    expertBit(E26_NumChrono)     | expertBit(E27_LocalBurst)   | expertBit(E28_PPMD);

inline constexpr uint64_t SQUAD_SENTENCES_MASK =
    expertBit(E07_Order7)        | expertBit(E08_Order8)       | expertBit(E09_Order9) |
    expertBit(E10_Gap13)         | expertBit(E11_Gap14)        | expertBit(E12_Gap25)  |
    expertBit(E13_Indir1)        | expertBit(E14_Indir2)       | expertBit(E24_MultiMatch) |
    expertBit(E15_Word1_Prefix)  | expertBit(E16_Word2_Bigram) |
    expertBit(E17_POS_Tag)       | expertBit(E18_WordShape)    |
    expertBit(E19_SyntaxFSM)     | expertBit(E32_WordBigramCache) |
    expertBit(E25_ColStruct);

// Legacy 5-Team Masks (kept for Telemetry.hpp reporting compatibility)
inline constexpr uint64_t TEAM_A_MASK =
    expertBit(E00_Order0) | expertBit(E01_Order1) | expertBit(E02_Order2) |
    expertBit(E03_Order3) | expertBit(E04_Order4) | expertBit(E05_Order5) |
    expertBit(E06_Order6) | expertBit(E07_Order7) | expertBit(E08_Order8) |
    expertBit(E09_Order9) | expertBit(E10_Gap13)  | expertBit(E11_Gap14)  |
    expertBit(E12_Gap25);

inline constexpr uint64_t TEAM_B_MASK =
    expertBit(E13_Indir1) | expertBit(E14_Indir2) | expertBit(E24_MultiMatch);

inline constexpr uint64_t TEAM_C_MASK =
    expertBit(E15_Word1_Prefix) | expertBit(E16_Word2_Bigram) |
    expertBit(E17_POS_Tag)        | expertBit(E18_WordShape)      |
    expertBit(E19_SyntaxFSM)      | expertBit(E32_WordBigramCache);

inline constexpr uint64_t TEAM_D_MASK =
    expertBit(E20_BuckwStem1)    | expertBit(E21_BuckwStem2)     |
    expertBit(E22_MorphAffixRole)| expertBit(E23_Phonotactic)    |
    expertBit(E29_OnlineLexicon) | expertBit(E30_Utf8Codepoint)  |
    expertBit(E31_WpmeMorph);

inline constexpr uint64_t TEAM_E_MASK =
    expertBit(E25_ColStruct) | expertBit(E26_NumChrono) |
    expertBit(E27_LocalBurst)| expertBit(E28_PPMD);

inline constexpr uint64_t ALL_EXPERTS_MASK =
    SQUAD_WORDS_MASK | SQUAD_SENTENCES_MASK;

// ============================================================================
// BLOCK 4 OF 6: MULTI-SCALE 5-REGIME BUCKET GATING MASKS & PREDICATES
// ============================================================================

// ============================================================================
// All 33 experts open (0x1ffffffffULL = 8589934591ULL) across every bucket
inline constexpr std::array<uint64_t, NUM_BUCKETS> BUCKET_ACTIVE_MASK = {{
 

    ALL_EXPERTS_MASK, // B0: B0_SENTENCE_GRAM (33/33 open)
    ALL_EXPERTS_MASK, // B1: B1_NOUN_ENTITY (33/33 open)
    ALL_EXPERTS_MASK, // B2: B2_VERB_MORPH (33/33 open)
    ALL_EXPERTS_MASK, // B3: B3_PARTICLE_GLUE (33/33 open)
    ALL_EXPERTS_MASK  // B4: B4_NUM_STRUCT_UTF8 (33/33 open)



	
}};
// ============================================================================

inline constexpr uint64_t getBucketActiveMask(Bucket b) noexcept {
	size_t idx = static_cast<size_t>(b);
	return (idx < NUM_BUCKETS) ? BUCKET_ACTIVE_MASK[idx] : ALL_EXPERTS_MASK;
}

inline constexpr bool isAsciiAlpha(uint8_t c) noexcept {
	return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

inline constexpr bool isAsciiLower(uint8_t c) noexcept {
	return (c >= 'a' && c <= 'z');
}

inline constexpr bool isAsciiUpper(uint8_t c) noexcept {
	return (c >= 'A' && c <= 'Z');
}

inline constexpr bool isAsciiDigit(uint8_t c) noexcept {
	return (c >= '0' && c <= '9');
}

inline constexpr uint8_t toAsciiLower(uint8_t c) noexcept {
	return isAsciiUpper(c) ? static_cast<uint8_t>(c + 32u) : c;
}

inline constexpr bool isWikiMarkupChar(uint8_t c) noexcept {
	return c == '[' || c == ']' || c == '{' || c == '}' ||
	       c == '|' || c == '=' || c == '*' || c == '#';
}

inline constexpr bool isNumericOrMathSym(uint8_t c) noexcept {
	return isAsciiDigit(c) || c == '%' || c == '$' || c == '+' || c == '/' || c == ':';
}

inline constexpr bool isSentenceEndChar(uint8_t c) noexcept {
	return c == '.' || c == '!' || c == '?';
}

inline constexpr bool isStrongBoundaryChar(uint8_t c) noexcept {
	return c == '\n' || c == '\r' || c == '>' || c == ';';
}

// ============================================================================
// BLOCK 5 OF 6: MULTI-SCALE 5-REGIME BUCKET KNOBS & CALIBRATED 33-EXPERT GAINS
// ============================================================================
struct BucketTuningKnob {
	uint8_t stage1LR        = 12;    // Stage-1 linear logit mixer learning rate
	uint8_t stage2LR        = 10;    // Stage-2 2-Squad Semi-Final Arbiter LR
	uint8_t apmBlendAlpha   = 48;    // Stage-3 APM blend weight (0..128)
	bool    useQuatBoundary = false; // Enable 3-bit OctalOnsetSimplexAPM at word onset
};



// ============================================================================

// Equal, unthrottled learning rates and QuatSimplexAPM enabled across all 5 buckets
inline constexpr std::array<BucketTuningKnob, NUM_BUCKETS> DEFAULT_BUCKET_KNOBS = {{
	{ 12, 12, 32, true }, // B0: B0_SENTENCE_GRAM
	{ 12, 12, 32, true }, // B1: B1_NOUN_ENTITY
	{ 12, 12, 32, true }, // B2: B2_VERB_MORPH
	{ 12, 12, 32, true }, // B3: B3_PARTICLE_GLUE
	{ 12, 12, 32, true }  // B4: B4_NUM_STRUCT_UTF8


}};

// Equal 1.00f unity gain across all 33 specialists (no artificial clamping to 0.25f)
inline constexpr std::array<float, NUM_EXPERTS> DEFAULT_EXPERT_GAINS = {{

    1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
    1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
    1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
    1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
    1.0f



	
}};

// ============================================================================

// Global expert stabilization knobs
struct SquadTuningKnobs {
	uint8_t order1FastShift = 5;    // Fast adaptation shift for E01_Order1
	uint8_t minBurstHits    = 2;    // Minimum 64KB bigram hits before E27 fires
	uint8_t minMultiMatch   = 4;    // Minimum MID_WRD match length for E24
	bool    enableLangMask  = true; // Bit-level UTF-8 / ISO-8601 / a-an / 0xFE guard
};

// ============================================================================
// BLOCK 6 OF 6: SHARED PROBABILITY / LOGIT VECTORS & TELEMETRY STRUCTS
// ============================================================================
using ExpertProbArray  = std::array<uint16_t, NUM_EXPERTS>;
using ExpertLogitArray = std::array<int16_t, NUM_EXPERTS>;

inline void resetExpertProbs(ExpertProbArray& probs) noexcept {
	probs.fill(PROB_HALF);
}

struct BucketTelemetry {
	uint64_t bitsProcessed = 0;
	double   totalBitsCost = 0.0;
	double avgBpb() const noexcept {
		return (bitsProcessed > 0) ? (totalBitsCost / (static_cast<double>(bitsProcessed) / 8.0)) : 0.0;
	}
};

struct ExpertTelemetry {
	uint64_t activeBits     = 0;
	uint64_t nonNeutralBits = 0;
	double   netLogitGain   = 0.0;
};

struct SquadTelemetrySnapshot {
	std::array<BucketTelemetry, NUM_BUCKETS> buckets{};
	std::array<ExpertTelemetry, NUM_EXPERTS> experts{};
};

} // namespace v9plus
