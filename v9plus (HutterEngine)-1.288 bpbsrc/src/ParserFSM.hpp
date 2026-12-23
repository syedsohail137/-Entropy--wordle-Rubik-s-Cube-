// ============================================================================
// BLOCK 1 OF 6: HEADER, v9 ENGLISH CLAUSE, AGREEMENT & WIKI ENUMS
// ============================================================================
#pragma once

#include "CoreTypes.hpp"
#include "WikiPreTransform.hpp"
#include "ProperNounLexicon.hpp" // <-- ADD
#include <array>
#include <string_view>
#include <cstdint>
#include <cstring>
#include <algorithm>

namespace v9plus {

enum class WordShape : uint8_t {
	EMPTY      = 0,
	LOWER      = 1,
	TITLE      = 2,
	UPPER      = 3,
	MIXED_CASE = 4,
	DIGITS     = 5,
	ALNUM      = 6
};

enum class MorphZone : uint8_t {
	NONE   = 0,
	PREFIX = 1,
	STEM   = 2,
	SUFFIX = 3
};

enum class WordCategory : uint8_t {
	NONE       = 0,
	NOUN       = 1,
	VERB       = 2,
	PARTICLE   = 3,
	NUM_STRUCT = 4
};

enum class InfoboxValType : uint8_t {
	NONE  = 0,
	DATE  = 1,
	PLACE = 2,
	NUM   = 3,
	NAME  = 4
};

enum class PosTag : uint8_t {
	UNK           = 0,
	DET_A         = 1,  // "a"
	DET_AN        = 2,  // "an"
	DET_THE       = 3,  // "the"
	PREP          = 4,  // on, at, as, from, with, into, between, during, through...
	CONJ          = 5,  // and, or, but, nor, yet, so
	AUX_BE        = 6,  // finite be: is, was, are, were, am
	AUX_HAVE      = 7,  // finite have: have, has, had
	PRON          = 8,  // he, she, it, they, we, you, him, her, them, which, who, whom
	NUM           = 9,  // numeric / date token
	NOUN          = 10, // open-class singular noun / proper entity
	PREP_OF       = 11, // "of"
	PREP_IN       = 12, // "in"
	PREP_TO       = 13, // "to"
	PREP_BY       = 14, // "by"
	PREP_FOR      = 15, // "for"
	VERB_INF      = 16, // infinitive / base verb
	VERB_ING      = 17, // present participle / gerund (-ing)
	VERB_ED       = 18, // past tense / irregular past / past participle (-ed, was, born, made)
	ADV_LY        = 19, // adverb (-ly, not, never, also, often, still, however)
	AUX_MODAL     = 20, // can, could, would, should, may, might, must, will, shall
	SUB_CONJ      = 21, // where, when, while, before, after, since, until, although, because
	ADJ           = 22, // descriptive adjective (-al, -ic, -ive, -ous, -ful, -less, -ary, -ent, -ant)
	NOUN_PL       = 23, // plural noun (-s, -es, -ies, people, children, men, women)
	VERB_3SG      = 24, // 3rd-person singular present verb (-s, -es)
	DET_DEM_QUANT = 25, // these, those, this, that, some, any, many, most, all, each, every, no
	DET_POSS      = 26, // his, her, its, their, our, my, your, whose
	AUX_BE_NONFIN = 27, // non-finite be: be, been, being
	AUX_HAVE_INF  = 28  // non-finite having
};

struct ContextSnapshot {
	// Rolling byte history & bit-level progress
	uint8_t  b1           = 0;
	uint8_t  b2           = 0;
	uint8_t  b3           = 0;
	uint8_t  b4           = 0;
	uint32_t last4Bytes   = 0;
	uint64_t last8Bytes   = 0;
	uint64_t bytePos      = 0;

	uint8_t  bitIdx       = 0;
	uint8_t  partialByte  = 0;
	uint8_t  partialMask  = 0;

	// v9-Regime active routing & 64-bit expert mask
	Bucket   activeBucket     = Bucket::SENTENCE_GRAM;
	uint64_t activeExpertMask = ALL_EXPERTS_MASK;

	// Structural XML, MediaWiki, escape-sequence & 2D table coordinates
	bool           inXmlTag         = false;
	bool           inXmlEntity      = false;
	bool           inWikiMarkup     = false;
	bool           inWikiLinkPipe   = false; // True inside [[target|display text]] after '|'
	bool           inInfobox        = false; // True inside {{Infobox ...}}
	InfoboxValType infoboxValType   = InfoboxValType::NONE;
	bool           inEscapeSeq      = false;
	bool           quoteOpen        = false;
	uint8_t        bracketDepth     = 0;
	uint16_t       lineOffset       = 0;
	uint8_t        pipeColIdx       = 0;
	uint8_t        markupLeadMask   = 0;

	// Phase-synchronized lexical, morphological & clause-level syntactic state
	bool         atDelimiter           = false;
	bool         atWordStart           = true;
	bool         sentenceStart         = true;
	bool         clauseHasVerb         = false;
	bool         subjectIsPlural       = false; // True when clause subject is plural (e.g. "members", "these")
	bool         inProperNounPhrase    = false; // True across consecutive capitalized proper-noun tokens
	uint8_t      wordsSinceClauseStart = 0;
	bool         isClosedClass         = false;
	bool         prevWordInPage        = false;
	uint8_t      prevDelimiter         = ' ';
	uint8_t      wordLen               = 0;
	uint32_t     curWordHash           = 0;
	uint32_t     prevWordHash          = 0;
	uint32_t     prev2WordHash         = 0;
	uint32_t     pageTopicHash         = 0;
	uint32_t     stemHash              = 0;
	uint32_t     affixHash             = 0;
	WordShape    wordShape             = WordShape::EMPTY;
	MorphZone    morphZone             = MorphZone::NONE;
	PosTag       prevPos               = PosTag::UNK;
	PosTag       prev2Pos              = PosTag::UNK;
	PosTag       prev3Pos              = PosTag::UNK;
	PosTag       curPos                = PosTag::UNK;
	WordCategory prevCategory          = WordCategory::NONE;
	WordCategory prev2Category         = WordCategory::NONE;
	WordCategory curCategory           = WordCategory::NONE;
	
	ProperType   prevProperType        = ProperType::NONE; // <-- ADD

	// Numeric / ISO-8601 & UTF-8 state
	uint8_t   isoState       = 0;
	uint8_t   utf8Remaining  = 0;
};

// ============================================================================
// BLOCK 2 OF 6: PARSERFSM CLASS DECLARATION, RESET & BIT-LEVEL LANGUAGE GUARD
// ============================================================================
class ParserFSM {
public:
	ParserFSM() {
		reset();
	}

	void reset() noexcept;
	void advanceBit(int bit) noexcept;
	void advanceByte(uint8_t c);
	uint16_t applyBitLevelLanguageMask(uint16_t prob, uint8_t bitIdx) const noexcept;

	const ContextSnapshot& snapshot() const noexcept {
		return snap_;
	}

private:
	ContextSnapshot snap_{};

	std::array<uint8_t, 64> curWordBuf_{};
	size_t   curWordLen_         = 0;
	bool     hasUpper_           = false;
	bool     hasLower_           = false;
	bool     hasDigit_           = false;
	bool     firstUpper_         = false;
	bool     curWordHasPeriod_   = false;

	bool     inXmlTag_           = false;
	bool     inXmlEntity_        = false;
	bool     justDecodedAmp_     = false;
	bool     inTitleTag_         = false;
	bool     inInterwiki_        = false;
	bool     inWikiLink_         = false;
	bool     inWikiLinkPipe_     = false;
	bool     inInfobox_          = false;
	int      infoboxStartDepth_  = 0;
	bool     readingInfoboxKey_  = false;
	bool     quoteOpen_          = false;
	int      wikiBraceDepth_     = 0;
	int      wikiBracketDepth_   = 0;
	uint8_t  isoStep_            = 0;
	uint8_t  utf8Rem_            = 0;
///	
	bool     postSentenceSpace_  = false;
	bool     subjectLocked_      = false;
	uint8_t  appositiveDepth_    = 0;

	std::array<uint32_t, 12> pageTitleHashes_{};
	size_t   pageTitleCount_     = 0;

	std::array<uint32_t, 32> recentContentHashes_{};
	size_t   recentContentPos_   = 0;
	uint32_t rollingTopicHash_   = 0;

	void           addPageTitleHash(uint32_t h) noexcept;
	void           updateIsoState(uint8_t c) noexcept;

///	
	bool           isCompletedWordAbbreviation() const noexcept;
	InfoboxValType classifyInfoboxKey() const noexcept;
	void           finalizeWord();
	PosTag         classifyClosedClass() const noexcept;
	WordCategory   classifyWordCategory(PosTag pos) const noexcept;
	void           updateWordShapeAndMorph() noexcept;
	Bucket         classifyBucket(uint8_t c) const noexcept;
};

inline void ParserFSM::reset() noexcept {
	snap_ = ContextSnapshot{};
	snap_.activeBucket          = Bucket::SENTENCE_GRAM;
	snap_.activeExpertMask      = getBucketActiveMask(Bucket::SENTENCE_GRAM);
	snap_.atDelimiter           = false;
	snap_.atWordStart           = true;
	snap_.sentenceStart         = true;
	snap_.clauseHasVerb         = false;
	snap_.subjectIsPlural       = false;
	snap_.inProperNounPhrase    = false;
	snap_.wordsSinceClauseStart = 0;
	snap_.prevDelimiter         = ' ';

	curWordBuf_.fill(0);
	curWordLen_         = 0;
	hasUpper_           = false;
	hasLower_           = false;
	hasDigit_           = false;
	firstUpper_         = false;
	curWordHasPeriod_   = false;
	inXmlTag_           = false;
	inXmlEntity_        = false;
	justDecodedAmp_     = false;
	inTitleTag_         = false;
	inInterwiki_        = false;
	inWikiLink_         = false;
	inWikiLinkPipe_     = false;
	inInfobox_          = false;
	infoboxStartDepth_  = 0;
	readingInfoboxKey_  = false;
	quoteOpen_          = false;
	wikiBraceDepth_     = 0;
	wikiBracketDepth_   = 0;
	isoStep_            = 0;
	utf8Rem_            = 0;
	
///	

	postSentenceSpace_  = false;
	subjectLocked_      = false;
	appositiveDepth_    = 0;
	pageTitleHashes_.fill(0);

	
///	
	pageTitleCount_     = 0;
	recentContentHashes_.fill(0);
	recentContentPos_   = 0;
	rollingTopicHash_   = 0;
}

inline void ParserFSM::advanceBit(int bit) noexcept {
	uint8_t shift = static_cast<uint8_t>(7u - snap_.bitIdx);
	snap_.partialMask |= static_cast<uint8_t>(1u << shift);
	if ((bit & 1) != 0) {
		snap_.partialByte |= static_cast<uint8_t>(1u << shift);
	}
	if (7u > snap_.bitIdx) {
		++snap_.bitIdx;
	}
}

inline uint16_t ParserFSM::applyBitLevelLanguageMask(uint16_t prob, uint8_t bitIdx) const noexcept {
	// 0. WikiPreTransform escape opcode (0x01..0x60) always has MSB == 0
	if (snap_.inEscapeSeq) {
		return (bitIdx == 0) ? PROB_MIN : prob;
	}

	// 1. UTF-8 multi-byte continuation guard (must start with binary 10xxxxxx)
	if (snap_.utf8Remaining > 0) {
		if (bitIdx == 0) return PROB_MAX; // Bit 7 must be 1
		if (bitIdx == 1) return PROB_MIN; // Bit 6 must be 0
	} else {
		// Outside UTF-8 continuation, 10xxxxxx (0x80..0xBF) cannot start a character
		if (bitIdx == 1 && (snap_.partialByte & 0x80u) != 0u) {
			return PROB_MAX; // Bit 6 must be 1 (0xC2..0xFE)
		}
	}

	// 2. ISO-8601 date guard (YYYY-MM-DD: month tens digit is ASCII '0' or '1' -> MSB 0)
	if (snap_.isoState == 5 && bitIdx == 0) {
		return PROB_MIN;
	}

	// 3. Post-determiner / preposition / auxiliary / modal ASCII onset guard
	if (snap_.atWordStart && !snap_.atDelimiter && snap_.prevDelimiter == ' ') {
		if (bitIdx == 0) {
			switch (snap_.prevPos) {
			case PosTag::DET_A:
			case PosTag::DET_AN:
			case PosTag::DET_THE:
			case PosTag::DET_DEM_QUANT:
			case PosTag::DET_POSS:
			case PosTag::PREP_OF:
			case PosTag::PREP_IN:
			case PosTag::PREP_TO:
			case PosTag::PREP_BY:
			case PosTag::PREP_FOR:
			case PosTag::AUX_BE:
			case PosTag::AUX_BE_NONFIN:
			case PosTag::AUX_HAVE:
			case PosTag::AUX_MODAL:
				return PROB_MIN; // Next byte is ASCII (MSB == 0)
			default:
				break;
			}
		}

		// 4. Determiner-phonology ("an ") bit-level vowel / silent-h onset mask
		// ASCII letters 'a'(0x61), 'e'(0x65), 'h'(0x68), 'i'(0x69), 'o'(0x6F), 'u'(0x75)
		// and uppercase 'A'(0x41), 'E'(0x45), 'H'(0x48), 'I'(0x49), 'O'(0x4F), 'U'(0x55)
		// all have bit 1 (0x40) == 1 (letter/punct block, never digits 0x30..0x39).
		// Further, for 0x40..0x7F letters, low 5 bits (1..26):
		//   a=1(00001), e=5(00101), h=8(01000), i=9(01001), o=15(01111), u=21(10101)
		// Notice bit 3 (mask 0x10, value >= 16) is ONLY 1 for 'u'/'U'(21); if bit 3 == 1,
		// bit 4 (mask 0x08) MUST be 0 (excludes 'x'(24)..'z'(26)) and bit 5 (mask 0x04) MUST be 1 (excludes 'p'(16)..'t'(20))!
		if (snap_.prevPos == PosTag::DET_AN && !snap_.inXmlTag && !snap_.inWikiMarkup) {
			if (bitIdx == 1) {
				return PROB_MAX; // Exclude digits/spaces (0x20..0x3F)
			}
			if ((snap_.partialByte & 0x40u) != 0u) {
				const uint8_t low5 = snap_.partialByte & 0x1Fu;
				if (bitIdx == 4 && (low5 & 0x10u) != 0u) {
					return PROB_MIN; // Exclude 'x'(24), 'y'(25), 'z'(26) after 'u' bit
				}
				if (bitIdx == 5 && (low5 & 0x10u) != 0u) {
					return PROB_MAX; // Exclude 'p'(16), 'q'(17), 'r'(18), 's'(19), 't'(20) -> forces 'u'(21)
				}
			}
		}

		// 4B. Determiner-phonology ("a ") consonant onset mask (soft floor for rare foreign titles)
		if (snap_.prevPos == PosTag::DET_A && !snap_.inXmlTag && !snap_.inWikiMarkup && !snap_.inInfobox) {
			if (bitIdx >= 3 && (snap_.partialByte & 0xE0u) == 0x60u) {
				const uint8_t low5 = snap_.partialByte & 0x1Fu;
				// Penalize 'a'(1=00001), 'e'(5=00101), 'i'(9=01001), 'o'(15=01111)
				if (bitIdx == 7 && (low5 == 0x00u || low5 == 0x04u || low5 == 0x08u || low5 == 0x0Eu)) {
					return static_cast<uint16_t>(PROB_MIN * 8u);
				}
			}
		}
	}

	// 5. B0_SENTENCE_GRAM English Second-Letter Phonotactic Filter (wordLen == 1)
	if (snap_.wordLen == 1 && !snap_.inXmlTag && !snap_.inWikiMarkup &&
	    !snap_.inEscapeSeq && !snap_.inInfobox && snap_.prevDelimiter == ' ' &&
	    snap_.b2 != '/' && snap_.b2 != '.') {
		const uint8_t c1 = snap_.b1;
		if (c1 >= 'a' && c1 <= 'z') {
			if (bitIdx >= 3 && (snap_.partialByte & 0xE0u) == 0x60u) {
				const uint8_t low5 = snap_.partialByte & 0x1Fu;

				// Rule A: After 'q', allow 'u'(21 = 10101b) and 'i'(9 = 01001b)
				if (c1 == 'q') {
					if (bitIdx == 4 && (low5 & 0x10u) != 0u) return PROB_MIN;
					if (bitIdx == 4 && (low5 & 0x10u) == 0u) return PROB_MAX;
					if (bitIdx == 5) return PROB_MAX;
					if (bitIdx == 6) return PROB_MIN;
					if (bitIdx == 7) return PROB_MAX;
				}

				// Rule B: Penalize impossible English initial bigrams ending in 'x'(24) or 'z'(26), leaving 'y'(25)
				const bool neverBeforeXZ =
				    (c1 == 'b' || c1 == 'c' || c1 == 'd' || c1 == 'f' || c1 == 'g' ||
				     c1 == 'h' || c1 == 'j' || c1 == 'k' || c1 == 'l' || c1 == 'm' ||
				     c1 == 'n' || c1 == 'p' || c1 == 'r' || c1 == 's' || c1 == 't' ||
				     c1 == 'v' || c1 == 'w');
				if (neverBeforeXZ) {
					if (bitIdx == 5 && (low5 & 0x18u) == 0x18u) return static_cast<uint16_t>(PROB_MIN * 8u);
					if (bitIdx == 6 && (low5 & 0x1Cu) == 0x18u) return static_cast<uint16_t>(PROB_MIN * 8u);
					if (bitIdx == 7 && (low5 & 0x1Eu) == 0x18u) return static_cast<uint16_t>(PROB_MAX - PROB_MIN * 8u);
				}

				// Rule C: Forbid impossible English initial bigrams ending in 'q'(17 = 10001b)
				if (bitIdx == 7 && (low5 & 0x1Eu) == 0x10u) {
					if (c1 == 'b' || c1 == 'c' || c1 == 'd' || c1 == 'f' || c1 == 'g' ||
					    c1 == 'h' || c1 == 'j' || c1 == 'k' || c1 == 'l' || c1 == 'm' ||
					    c1 == 'n' || c1 == 'p' || c1 == 'r' || c1 == 't' || c1 == 'v' ||
					    c1 == 'w' || c1 == 'z') {
						return static_cast<uint16_t>(PROB_MIN * 8u);
					}
				}
			}
		}
	}

	// 6. Third-Letter "qu" & "th" Phonotactic + Digit-in-Word Prose Guards (wordLen >= 2)
	if (snap_.wordLen >= 2 && !snap_.inXmlTag && !snap_.inWikiMarkup &&
	    !snap_.inEscapeSeq && !snap_.inInfobox && !snap_.inXmlEntity) {
		// 6A. Forbid digits '0'..'9' (0x30..0x39) inside pure lowercase words while keeping ':', ';', '<', '?' (0x3A..0x3F)
		if (hasLower_ && !hasDigit_ && !hasUpper_) {
			if (bitIdx == 4 && (snap_.partialByte & 0xF0u) == 0x30u) {
				return PROB_MAX; // Blocks '0'..'7' (0x30..0x37), keeps '8'..'9' and ':;<=>?' (0x38..0x3F)
			}
			if (bitIdx == 6 && (snap_.partialByte & 0xFCu) == 0x38u) {
				return PROB_MAX; // Blocks '8'(0x38) and '9'(0x39), keeps ':'(0x3A) and ';'(0x3B)
			}
		}

		// 6C. At wordLen == 2 after lowercase "qu", 3rd letter never 'x'(24) or 'z'(26) (keeps a,e,i,o,u,y)
		if (snap_.wordLen == 2 && snap_.b2 == 'q' && snap_.b1 == 'u') {
			if ((snap_.partialByte & 0xE0u) == 0x60u) {
				const uint8_t low5 = snap_.partialByte & 0x1Fu;
				if (bitIdx == 5 && (low5 & 0x18u) == 0x18u) return PROB_MIN;
				if (bitIdx == 6 && (low5 & 0x1Cu) == 0x18u) return PROB_MIN;
				if (bitIdx == 7 && (low5 & 0x1Eu) == 0x18u) return PROB_MAX;
			}
		}

		// 6D. At wordLen == 2 after word-initial "th" / "Th", 3rd letter excludes x(24), y(25), z(26)
		if (snap_.wordLen == 2 && (snap_.b2 == 't' || snap_.b2 == 'T') && snap_.b1 == 'h') {
			if (bitIdx == 4 && (snap_.partialByte & 0xE0u) == 0x60u && (snap_.partialByte & 0x10u) != 0u) {
				return PROB_MIN;
			}
		}

			}

	// 7C / 7D. Prose Punctuation Spacing Guards (outside Wiki/XML/Infobox)
	if (!snap_.inXmlTag && !snap_.inWikiMarkup && !snap_.inEscapeSeq && !snap_.inInfobox) {
		// F-09: No space immediately before closing punctuation (',' 0x2C, '.' 0x2E, ';' 0x3B, '?' 0x3F, '!' 0x21, ')' 0x29)
		if (bitIdx == 7 && snap_.b1 == ' ') {
			if (snap_.partialByte == 0x2Cu || snap_.partialByte == 0x2Eu) {
				return PROB_MAX;
			}
			if (snap_.partialByte == 0x20u || snap_.partialByte == 0x28u ||
			    snap_.partialByte == 0x3Au || snap_.partialByte == 0x3Eu) {
				return PROB_MIN;
			}
		}

		// F-10: No space (0x20) immediately after opening '(' or '['
		if (bitIdx == 7 && (snap_.b1 == '(' || snap_.b1 == '[') && snap_.partialByte == 0x20u) {
			return PROB_MAX;
		}
	}


	return prob;
}

// ============================================================================
// BLOCK 3 OF 6: WIKIPRETRANSFORM 96-TAG SYNC, INFOBOX KEY TYPING & ABBREVIATIONS
// ============================================================================
inline void ParserFSM::addPageTitleHash(uint32_t h) noexcept {
	if (h == 0) return;
	for (size_t i = 0; pageTitleCount_ > i; ++i) {
		if (pageTitleHashes_[i] == h) return;
	}
	if (pageTitleHashes_.size() > pageTitleCount_) {
		pageTitleHashes_[pageTitleCount_++] = h;
		snap_.pageTopicHash = mix32(snap_.pageTopicHash ^ h);
	}
}

inline bool ParserFSM::isCompletedWordAbbreviation() const noexcept {
	if (curWordLen_ == 0 || curWordLen_ > 6) return false;
	if (curWordHasPeriod_) return true; // e.g., "U.S.", "e.g.", "i.e.", "Ph.D."
	if (curWordLen_ == 1 && isAsciiUpper(curWordBuf_[0])) return true; // Middle initials ("John F.")

	std::array<char, 8> buf{};
	for (size_t i = 0; i < curWordLen_; ++i) {
		buf[i] = static_cast<char>(toAsciiLower(curWordBuf_[i]));
	}
	std::string_view w(buf.data(), curWordLen_);
	static constexpr std::array<std::string_view, 28> ABBREVS = {{
		"mr", "mrs", "ms", "dr", "prof", "st", "sr", "jr", "rev", "gen",
		"col", "maj", "capt", "lt", "sgt", "gov", "sen", "rep", "pres",
		"vs", "etc", "al", "fig", "vol", "no", "pp", "ed", "fl"
	}};
	for (std::string_view ab : ABBREVS) {
		if (w == ab) return true;
	}
	return false;
}

inline InfoboxValType ParserFSM::classifyInfoboxKey() const noexcept {
	if (curWordLen_ == 0) return InfoboxValType::NONE;
	std::array<char, 64> buf{};
	const size_t n = std::min<size_t>(curWordLen_, 63);
	for (size_t i = 0; i < n; ++i) {
		buf[i] = static_cast<char>(toAsciiLower(curWordBuf_[i]));
	}
	std::string_view k(buf.data(), n);
	if (k.find("date") != std::string_view::npos || k.find("year") != std::string_view::npos ||
	    k == "born" || k == "died" || k == "established" || k == "founded") {
		return InfoboxValType::DATE;
	}
	if (k.find("place") != std::string_view::npos || k.find("location") != std::string_view::npos ||
	    k.find("city") != std::string_view::npos || k.find("country") != std::string_view::npos ||
	    k.find("state") != std::string_view::npos || k.find("region") != std::string_view::npos) {
		return InfoboxValType::PLACE;
	}
	if (k.find("pop") != std::string_view::npos || k.find("area") != std::string_view::npos ||
	    k.find("elevation") != std::string_view::npos || k.find("length") != std::string_view::npos ||
	    k.find("height") != std::string_view::npos || k.find("weight") != std::string_view::npos ||
	    k.find("isbn") != std::string_view::npos || k.find("issn") != std::string_view::npos ||
	    k == "age" || k == "number" || k == "capacity" || k == "gdp") {
		return InfoboxValType::NUM;
	}
	if (k.find("name") != std::string_view::npos || k.find("author") != std::string_view::npos ||
	    k.find("leader") != std::string_view::npos || k.find("spouse") != std::string_view::npos) {
		return InfoboxValType::NAME;
	}
	return InfoboxValType::NONE;
}
///

// Zero-fold pass-through mode: structural tags remain inline in stream


///

// ============================================================================
// BLOCK 4 OF 6: BYTE-LEVEL STRUCTURAL, ESCAPE-TOKEN & 5-REGIME STATE ADVANCE
// ============================================================================
inline void ParserFSM::advanceByte(uint8_t c) {
	// 1. Shift rolling byte history & reset bit accumulators
	snap_.b4 = snap_.b3;
	snap_.b3 = snap_.b2;
	snap_.b2 = snap_.b1;
	snap_.b1 = c;
	snap_.last4Bytes = (snap_.last4Bytes << 8) | c;
	snap_.last8Bytes = (snap_.last8Bytes << 8) | c;
	snap_.bytePos   += 1;
	snap_.bitIdx      = 0;
	snap_.partialByte = 0;
	snap_.partialMask = 0;

///

	// 1B. Zero-fold pass-through mode
	snap_.inEscapeSeq = false;



///
	// 2. Update 2D line offset & MediaWiki table / Infobox / WikiLink coordinates
	if (c == '\n') {
		snap_.lineOffset            = 0;
		snap_.pipeColIdx            = 0;
		inInterwiki_                = false;
		inWikiLink_                 = false;
		inWikiLinkPipe_             = false;
		readingInfoboxKey_          = false;
		snap_.infoboxValType        = InfoboxValType::NONE;
		quoteOpen_                  = false;
		postSentenceSpace_          = true;
		snap_.clauseHasVerb         = false;
		snap_.subjectIsPlural       = false;
		snap_.inProperNounPhrase    = false;
		snap_.wordsSinceClauseStart = 0;
		subjectLocked_              = false;
		appositiveDepth_            = 0;
	} else {
		if (65535u > snap_.lineOffset) ++snap_.lineOffset;
		if (c == '|') {
			if (255u > snap_.pipeColIdx) ++snap_.pipeColIdx;
			if (inWikiLink_) {
				inWikiLinkPipe_ = true;
			} else if (inInfobox_ && wikiBraceDepth_ <= infoboxStartDepth_ + 2) {
				readingInfoboxKey_   = true;
				snap_.infoboxValType = InfoboxValType::NONE;
			}
		} else if (c == '=' && inInfobox_ && readingInfoboxKey_) {
			snap_.infoboxValType = classifyInfoboxKey();
			readingInfoboxKey_   = false;
		}
		if (c == '"') quoteOpen_ = !quoteOpen_;
	}
	snap_.quoteOpen      = quoteOpen_;
	snap_.inWikiLinkPipe = inWikiLinkPipe_;
	snap_.inInfobox      = inInfobox_;

	// 3. UTF-8 multi-byte sequence tracking
	if (utf8Rem_ > 0) {
		if ((c & 0xC0u) == 0x80u) {
			--utf8Rem_;
		} else {
			utf8Rem_ = 0;
		}
	} else if (c >= 0xC2u && 0xF4u >= c) {
		if      (0xE0u > c) utf8Rem_ = 1;
		else if (0xF0u > c) utf8Rem_ = 2;
		else                utf8Rem_ = 3;
	}
	snap_.utf8Remaining = utf8Rem_;

	// 4. XML tag & entity boundary tracking
	if (justDecodedAmp_) {
		justDecodedAmp_ = false;
		if (isAsciiAlpha(c) || c == '#') {
			inXmlEntity_ = true;
		}
	}
	if (c == '<') {
		inXmlTag_    = true;
		inXmlEntity_ = false;
	} else if (c == '>' && inXmlTag_) {
		inXmlTag_ = false;
		if ((snap_.last8Bytes & 0x0000FFFFFFFFFFFFULL) == 0x00003C706167653EULL) {
			pageTitleHashes_.fill(0);
			pageTitleCount_     = 0;
			snap_.pageTopicHash = 0;
			wikiBraceDepth_     = 0;
			wikiBracketDepth_   = 0;
			inInterwiki_        = false;
			inWikiLink_         = false;
			inWikiLinkPipe_     = false;
			inInfobox_          = false;
		}
		if ((snap_.last8Bytes & 0x00FFFFFFFFFFFFFFULL) == 0x003C7469746C653EULL) {
			inTitleTag_ = true;
			pageTitleHashes_.fill(0);
			pageTitleCount_ = 0;
		}
		if (snap_.last8Bytes == 0x3C2F7469746C653EULL) {
			inTitleTag_ = false;
		}
	} else if (!inXmlTag_) {
		if (c == '&' && !inXmlEntity_) {
			inXmlEntity_ = true;
		} else if (inXmlEntity_) {
			if (c == ';' || c == ' ' || c == '\n' || c == '<') {
				inXmlEntity_ = false;
			}
		}
	}
	snap_.inXmlTag    = inXmlTag_;
	snap_.inXmlEntity = inXmlEntity_;

	// 5. MediaWiki brace/bracket depth, [[link|pipe]] & line-start interwiki link tracking
	if (!inXmlTag_) {
		if (c == '{') {
			if (250 > wikiBraceDepth_) ++wikiBraceDepth_;
		} else if (c == '}') {
			if (wikiBraceDepth_ > 0) --wikiBraceDepth_;
			if (inInfobox_ && wikiBraceDepth_ <= infoboxStartDepth_) {
				inInfobox_           = false;
				readingInfoboxKey_   = false;
				snap_.infoboxValType = InfoboxValType::NONE;
			}
		} else if (c == '[') {
			if (250 > wikiBracketDepth_) ++wikiBracketDepth_;
			if (snap_.b2 == '[') {
				inWikiLink_     = true;
				inWikiLinkPipe_ = false;
			}
		} else if (c == ']') {
			if (wikiBracketDepth_ > 0) --wikiBracketDepth_;
			if (wikiBracketDepth_ == 0) {
				inInterwiki_    = false;
				inWikiLink_     = false;
				inWikiLinkPipe_ = false;
			}
		} else if (c == ':' && wikiBracketDepth_ >= 2 && snap_.lineOffset >= 4 && 14 >= snap_.lineOffset && curWordLen_ >= 2) {
			bool allLangChars = true;
			for (size_t k = 0; curWordLen_ > k; ++k) {
				uint8_t ch = curWordBuf_[k];
				if (!isAsciiLower(ch) && ch != '-') {
					allLangChars = false;
					break;
				}
			}
			if (allLangChars) {
				inInterwiki_ = true;
			}
		}
	}
	snap_.bracketDepth = static_cast<uint8_t>(std::min(255, wikiBraceDepth_ + wikiBracketDepth_));
	snap_.inWikiMarkup = (!inXmlTag_) && (wikiBraceDepth_ > 0 || inInterwiki_ || isWikiMarkupChar(c) ||
	                                      (c == 0x27u && snap_.b2 == 0x27u));

	// 6. ISO-8601 date/number FSM (YYYY-MM-DD)
	updateIsoState(c);
	snap_.isoState = isoStep_;

	// 7. Phase-synchronized word boundary, abbreviation & clause-aware token accumulation
	const bool isWordByte = isAsciiAlpha(c) || isAsciiDigit(c) || c >= 0x80u ||
	                        (c == 0x27u && curWordLen_ > 0) ||
	                        (c == '_' && inInfobox_ && readingInfoboxKey_);
	if (isWordByte) {
		if (curWordLen_ == 0) {
			firstUpper_         = isAsciiUpper(c);
			snap_.sentenceStart = postSentenceSpace_;
			postSentenceSpace_  = false;
		}
		if (isAsciiUpper(c)) hasUpper_ = true;
		if (isAsciiLower(c)) hasLower_ = true;
		if (isAsciiDigit(c)) hasDigit_ = true;
		if (63 > curWordLen_) {
			curWordBuf_[curWordLen_] = c;
		}
		++curWordLen_;
		uint8_t normC = toAsciiLower(c);
		snap_.curWordHash = mix32(snap_.curWordHash ^ normC ^ (static_cast<uint32_t>(curWordLen_) << 16));
		snap_.wordLen     = static_cast<uint8_t>(std::min<size_t>(63, curWordLen_));
		snap_.atDelimiter = false;
		snap_.atWordStart = false;
	} else {
		const bool wasInWord  = (curWordLen_ > 0);
		const bool wasAbbrev  = wasInWord && (c == '.') && isCompletedWordAbbreviation();
		if (c == '.' && wasInWord) {
			curWordHasPeriod_ = true;
		}
		if (wasInWord) {
			finalizeWord();
		}
		snap_.prevDelimiter = c;
		const bool isTrueOnsetLead =
		    (c == ' ' || c == '\n' || c == '\t' || c == '\r' ||
		     c == '(' || c == '[' || c == '{' || c == '>' || c == '/' ||
		     (c == '"' && quoteOpen_));
		snap_.atDelimiter   = wasInWord && !isTrueOnsetLead;
		snap_.atWordStart   = isTrueOnsetLead;
		snap_.wordLen       = 0;
		snap_.curWordHash   = 0;
		snap_.stemHash      = 0;
		snap_.affixHash     = 0;
		snap_.wordShape     = WordShape::EMPTY;
		snap_.morphZone     = MorphZone::NONE;
		snap_.curCategory   = WordCategory::NONE;
		snap_.isClosedClass = false;

		if (isStrongBoundaryChar(c) || c == '!' || c == '?') {
			postSentenceSpace_          = true;
			snap_.clauseHasVerb         = false;
			snap_.subjectIsPlural       = false;
			snap_.inProperNounPhrase    = false;
			snap_.prevProperType        = ProperType::NONE; // <-- ADD
			snap_.wordsSinceClauseStart = 0;
			subjectLocked_              = false;
			appositiveDepth_            = 0;
		} else if (c == '.') {
			if (wasAbbrev) {
				// Keep sentenceStart false after "U.S.", "Mr.", "St.", "pp."
				postSentenceSpace_ = false;
			} else {
				postSentenceSpace_          = true;
				snap_.clauseHasVerb         = false;
				snap_.subjectIsPlural       = false;
				snap_.inProperNounPhrase    = false;
				snap_.prevProperType        = ProperType::NONE; // <-- ADD
				snap_.wordsSinceClauseStart = 0;
				subjectLocked_              = false;
				appositiveDepth_            = 0;
			}
		} else if (c == ',') {
			postSentenceSpace_       = false;
			snap_.inProperNounPhrase = false;
			// Preserve clauseHasVerb & subjectIsPlural across appositive/date commas
			if (!snap_.clauseHasVerb && subjectLocked_) {
				appositiveDepth_ = (appositiveDepth_ == 0) ? 1u : 0u;
			} else {
				snap_.wordsSinceClauseStart = 0;
			}
		} else if (c == ':') {
			postSentenceSpace_          = false;
			snap_.clauseHasVerb         = false;
			snap_.subjectIsPlural       = false;
			snap_.inProperNounPhrase    = false;
			snap_.wordsSinceClauseStart = 0;
			subjectLocked_              = false;
		} else if (c != ' ' && c != '"' && c != ')' && c != ']') {
			postSentenceSpace_ = false;
		}
		snap_.sentenceStart = postSentenceSpace_;
	}

	// 8. Update markup lead mask for word-onset experts
	uint8_t mMask = 0;
	if (snap_.b1 == '[' || snap_.b1 == '{' || snap_.b1 == '|') mMask |= 0x02u;
	if (snap_.b1 == 0x27u || snap_.b1 == '"') mMask |= 0x04u;
	if (snap_.b1 == '>' || snap_.b1 == '\n') mMask |= 0x08u;
	if (snap_.b1 == '=' || snap_.b1 == '*' || snap_.b1 == '#') mMask |= 0x10u;
	snap_.markupLeadMask = mMask;

	// 9. Classify shape, morph zone, 4-category class, active regime & 64-bit expert mask
///

	// 9. Classify shape, morph zone, 4-category class, active regime & 64-bit expert mask
	if (inXmlTag_ || inXmlEntity_) {
		snap_.curCategory   = WordCategory::NUM_STRUCT;
		snap_.curPos        = PosTag::UNK;
		snap_.isClosedClass = false;
	} else if (curWordLen_ > 0) {
		updateWordShapeAndMorph();
	}
	snap_.activeBucket     = classifyBucket(c);
	snap_.activeExpertMask = getBucketActiveMask(snap_.activeBucket);


///

}

// ============================================================================
// BLOCK 5 OF 6: ISO-8601 DATE FSM, WORD FINALIZATION & ENGLISH CLAUSE/AGREEMENT POS
// ============================================================================
inline void ParserFSM::updateIsoState(uint8_t c) noexcept {
	if (4 > isoStep_) {
		isoStep_ = isAsciiDigit(c) ? static_cast<uint8_t>(isoStep_ + 1) : 0;
	} else if (isoStep_ == 4 || isoStep_ == 7) {
		isoStep_ = (c == '-') ? static_cast<uint8_t>(isoStep_ + 1) : (isAsciiDigit(c) ? 4 : 0);
	} else if (isoStep_ == 5 || isoStep_ == 6 || isoStep_ == 8 || isoStep_ == 9) {
		isoStep_ = isAsciiDigit(c) ? static_cast<uint8_t>(isoStep_ + 1) : 0;
	} else {
		isoStep_ = isAsciiDigit(c) ? 1 : 0;
	}
}
///

inline void ParserFSM::finalizeWord() {
	// Do not pollute prose word-bigram/POS history with raw XML tag names, entities, or interwiki prefixes
	if (inXmlTag_ || inXmlEntity_ || inInterwiki_) {
		if (inTitleTag_ && curWordLen_ >= 2) {
			addPageTitleHash(snap_.curWordHash);
		}
		curWordLen_       = 0;
		hasUpper_         = false;
		hasLower_         = false;
		hasDigit_         = false;
		firstUpper_       = false;
		curWordHasPeriod_ = false;
		snap_.curPos      = PosTag::UNK;
		snap_.curCategory = WordCategory::NUM_STRUCT;
		return;
	}

	uint32_t finishedHash = snap_.curWordHash;
	if (inTitleTag_ && curWordLen_ >= 2) {



///		
		addPageTitleHash(finishedHash);
		size_t subStart = 0;
		const size_t nTitle = std::min<size_t>(curWordLen_, 63);
		for (size_t i = 1; nTitle >= i; ++i) {
			bool split = (i == nTitle) ||
			             (isAsciiLower(curWordBuf_[i - 1]) && isAsciiUpper(curWordBuf_[i]));
			if (split) {
				size_t subLen = i - subStart;
				if (subLen >= 2 && nTitle > subLen) {
					uint32_t subH = 0;
					for (size_t k = 0; subLen > k; ++k) {
						uint8_t lc = toAsciiLower(curWordBuf_[subStart + k]);
						subH = mix32(subH ^ lc ^ (static_cast<uint32_t>(k + 1) << 16));
					}
					addPageTitleHash(subH);
				}
				subStart = i;
			}
		}
	}
///
	PosTag finishedPos       = classifyClosedClass();
	WordCategory finishedCat = classifyWordCategory(finishedPos);

	// 0. Semantic proper-noun tagging (PLACE / PERSON / ORG)
	ProperType finishedProper = ProperType::NONE;
	if (firstUpper_ && curWordLen_ >= 4 && curWordLen_ <= 16) {
		std::array<char, 16> lcTmp{};
		for (size_t i = 0; i < curWordLen_; ++i) {
			lcTmp[i] = static_cast<char>(toAsciiLower(curWordBuf_[i]));
		}
		if (const ProperEntry* pe = lookupExactProperNoun(std::string_view(lcTmp.data(), curWordLen_))) {
			finishedProper = pe->type;
		}
	}
	snap_.prevProperType = finishedProper;

	// 1. Track multi-word proper noun continuation ("United States Senate", "University of California")
	const bool isProperGlue = (finishedPos == PosTag::PREP_OF || finishedPos == PosTag::DET_THE ||
	                           finishedPos == PosTag::CONJ   || finishedPos == PosTag::PREP_IN);
	if (firstUpper_ && curWordLen_ >= 2) {
		snap_.inProperNounPhrase = true;
	} else if (!(snap_.inProperNounPhrase && isProperGlue)) {
		snap_.inProperNounPhrase = false;
	}

	// 2. Track clause-level subject number agreement (singular vs. plural) before main verb
	if (!snap_.clauseHasVerb && !subjectLocked_ && appositiveDepth_ == 0) {
		if (finishedPos == PosTag::NOUN_PL) {
			snap_.subjectIsPlural = true;
			subjectLocked_        = true;
		} else if (finishedPos == PosTag::NOUN) {
			snap_.subjectIsPlural = false;
			subjectLocked_        = true;
		} else if (finishedPos == PosTag::DET_DEM_QUANT && curWordLen_ >= 3) {
			const uint8_t c0 = toAsciiLower(curWordBuf_[0]);
			const uint8_t c1 = toAsciiLower(curWordBuf_[1]);
			// Plural demonstratives/quantifiers ("these", "those", "many", "several", "both", "few", "all")
			if ((c0 == 't' && c1 == 'h' && (curWordLen_ == 5)) || // these, those
			    (c0 == 'm' && c1 == 'a') || // many
			    (c0 == 's' && c1 == 'e') || // several
			    (c0 == 'b' && c1 == 'o') || // both
			    (c0 == 'f' && c1 == 'e') || // few
			    (c0 == 'a' && c1 == 'l')) { // all
				snap_.subjectIsPlural = true;
			}
		} else if (finishedPos == PosTag::PRON) {
			const uint8_t c0 = toAsciiLower(curWordBuf_[0]);
			const uint8_t c1 = (curWordLen_ >= 2) ? toAsciiLower(curWordBuf_[1]) : 0;
			if ((c0 == 't' && c1 == 'h' && curWordLen_ == 4 && toAsciiLower(curWordBuf_[2]) == 'e') || // they
			    (c0 == 'w' && c1 == 'e')) { // we
				snap_.subjectIsPlural = true;
				subjectLocked_        = true;
			} else if ((c0 == 'h' && c1 == 'e') || (c0 == 's' && c1 == 'h') || (c0 == 'i' && c1 == 't')) {
				snap_.subjectIsPlural = false;
				subjectLocked_        = true;
			}
		}
	}

	// 3. Update clause-level verb & distance state on every completed word
	if (finishedPos == PosTag::SUB_CONJ || finishedPos == PosTag::CONJ) {
		snap_.clauseHasVerb         = false;
		snap_.subjectIsPlural       = false;
		snap_.wordsSinceClauseStart = 0;
		subjectLocked_              = false;
		appositiveDepth_            = 0;
	} else {
		if (31u > snap_.wordsSinceClauseStart) {
			++snap_.wordsSinceClauseStart;
		}
		if (finishedPos == PosTag::AUX_BE || finishedPos == PosTag::AUX_HAVE ||
		    finishedPos == PosTag::AUX_MODAL || finishedPos == PosTag::VERB_ED ||
		    finishedPos == PosTag::VERB_3SG ||
		    (finishedPos == PosTag::VERB_INF && snap_.prevPos != PosTag::PREP_TO)) {
			snap_.clauseHasVerb = true;
		}
	}

	bool inPage = false;
	if (pageTitleCount_ > 0) {
		for (size_t i = 0; pageTitleCount_ > i; ++i) {
			if (pageTitleHashes_[i] == finishedHash) {
				inPage = true;
				break;
			}
		}
	} else if (curWordLen_ >= 4 && finishedCat != WordCategory::PARTICLE) {
		for (uint32_t h : recentContentHashes_) {
			if (h == finishedHash) {
				inPage = true;
				break;
			}
		}
		uint32_t evicted = recentContentHashes_[recentContentPos_];
		recentContentHashes_[recentContentPos_] = finishedHash;
		recentContentPos_ = (recentContentPos_ + 1u) & 31u;
		rollingTopicHash_ = mix32(rollingTopicHash_ ^ evicted ^ finishedHash);
		snap_.pageTopicHash = rollingTopicHash_;
	}

	snap_.prevWordInPage = inPage;
	snap_.prev2WordHash  = snap_.prevWordHash;
	snap_.prevWordHash   = finishedHash;
	snap_.prev3Pos       = snap_.prev2Pos;
	snap_.prev2Pos       = snap_.prevPos;
	snap_.prevPos        = finishedPos;
	snap_.curPos         = PosTag::UNK;
	snap_.prev2Category  = snap_.prevCategory;
	snap_.prevCategory   = finishedCat;
	snap_.curCategory    = WordCategory::NONE;

	curWordLen_       = 0;
	hasUpper_         = false;
	hasLower_         = false;
	hasDigit_         = false;
	firstUpper_       = false;
	curWordHasPeriod_ = false;
}
///
inline PosTag ParserFSM::classifyClosedClass() const noexcept {
	if (curWordLen_ == 0) return PosTag::UNK;
	if (hasDigit_) return PosTag::NUM;

	struct ClosedEntry {
		std::string_view word;
		PosTag           tag;
	};

	// Strictly lexicographically sorted compile-time closed-class & irregular-form table
	static constexpr std::array<ClosedEntry, 181> LEXICON = {{
		{ "a",         PosTag::DET_A         },
		{ "about",     PosTag::PREP          },
		{ "above",     PosTag::PREP          },
		{ "across",    PosTag::PREP          },
		{ "after",     PosTag::SUB_CONJ      },
		{ "against",   PosTag::PREP          },
		{ "all",       PosTag::DET_DEM_QUANT },
		{ "along",     PosTag::PREP          },
		{ "already",   PosTag::ADV_LY        },
		{ "also",      PosTag::ADV_LY        },
		{ "although",  PosTag::SUB_CONJ      },
		{ "always",    PosTag::ADV_LY        },
		{ "am",        PosTag::AUX_BE        },
		{ "among",     PosTag::PREP          },
		{ "an",        PosTag::DET_AN        },
		{ "and",       PosTag::CONJ          },
		{ "another",   PosTag::DET_DEM_QUANT },
		{ "any",       PosTag::DET_DEM_QUANT },
		{ "are",       PosTag::AUX_BE        },
		{ "around",    PosTag::PREP          },
		{ "as",        PosTag::PREP          },
		{ "at",        PosTag::PREP          },
		{ "be",        PosTag::AUX_BE_NONFIN },
		{ "became",    PosTag::VERB_ED       },
		{ "because",   PosTag::SUB_CONJ      },
		{ "been",      PosTag::AUX_BE_NONFIN },
		{ "before",    PosTag::SUB_CONJ      },
		{ "began",     PosTag::VERB_ED       },
		{ "behind",    PosTag::PREP          },
		{ "being",     PosTag::AUX_BE_NONFIN },
		{ "below",     PosTag::PREP          },
		{ "between",   PosTag::PREP          },
		{ "beyond",    PosTag::PREP          },
		{ "born",      PosTag::VERB_ED       },
		{ "both",      PosTag::DET_DEM_QUANT },
		{ "brought",   PosTag::VERB_ED       },
		{ "built",     PosTag::VERB_ED       },
		{ "but",       PosTag::CONJ          },
		{ "by",        PosTag::PREP_BY       },
		{ "came",      PosTag::VERB_ED       },
		{ "can",       PosTag::AUX_MODAL     },
		{ "children",  PosTag::NOUN_PL       },
		{ "could",     PosTag::AUX_MODAL     },
		{ "did",       PosTag::VERB_ED       },
		{ "do",        PosTag::VERB_INF      },
		{ "does",      PosTag::VERB_3SG      },
		{ "done",      PosTag::VERB_ED       },
		{ "during",    PosTag::PREP          },
		{ "each",      PosTag::DET_DEM_QUANT },
		{ "even",      PosTag::ADV_LY        },
		{ "every",     PosTag::DET_DEM_QUANT },
		{ "few",       PosTag::DET_DEM_QUANT },
		{ "for",       PosTag::PREP_FOR      },
		{ "found",     PosTag::VERB_ED       },
		{ "from",      PosTag::PREP          },
		{ "gave",      PosTag::VERB_ED       },
		{ "given",     PosTag::VERB_ED       },
		{ "gone",      PosTag::VERB_ED       },
		{ "had",       PosTag::AUX_HAVE      },
		{ "has",       PosTag::AUX_HAVE      },
		{ "have",      PosTag::AUX_HAVE      },
		{ "having",    PosTag::AUX_HAVE_INF  },
		{ "he",        PosTag::PRON          },
		{ "held",      PosTag::VERB_ED       },
		{ "her",       PosTag::DET_POSS      },
		{ "here",      PosTag::ADV_LY        },
		{ "him",       PosTag::PRON          },
		{ "his",       PosTag::DET_POSS      },
		{ "however",   PosTag::ADV_LY        },
		{ "in",        PosTag::PREP_IN       },
		{ "into",      PosTag::PREP          },
		{ "is",        PosTag::AUX_BE        },
		{ "it",        PosTag::PRON          },
		{ "its",       PosTag::DET_POSS      },
		{ "just",      PosTag::ADV_LY        },
		{ "knew",      PosTag::VERB_ED       },
		{ "known",     PosTag::VERB_ED       },
		{ "later",     PosTag::ADV_LY        },
		{ "led",       PosTag::VERB_ED       },
		{ "left",      PosTag::VERB_ED       },
		{ "less",      PosTag::ADV_LY        },
		{ "like",      PosTag::PREP          },
		{ "lost",      PosTag::VERB_ED       },
		{ "made",      PosTag::VERB_ED       },
		{ "many",      PosTag::DET_DEM_QUANT },
		{ "may",       PosTag::AUX_MODAL     },
		{ "me",        PosTag::PRON          },
		{ "men",       PosTag::NOUN_PL       },
		{ "met",       PosTag::VERB_ED       },
		{ "might",     PosTag::AUX_MODAL     },
		{ "more",      PosTag::ADV_LY        },
		{ "most",      PosTag::DET_DEM_QUANT },
		{ "much",      PosTag::DET_DEM_QUANT },
		{ "must",      PosTag::AUX_MODAL     },
		{ "my",        PosTag::DET_POSS      },
		{ "near",      PosTag::PREP          },
		{ "never",     PosTag::ADV_LY        },
		{ "no",        PosTag::DET_DEM_QUANT },
		{ "nor",       PosTag::CONJ          },
		{ "not",       PosTag::ADV_LY        },
		{ "now",       PosTag::ADV_LY        },
		{ "of",        PosTag::PREP_OF       },
		{ "often",     PosTag::ADV_LY        },
		{ "on",        PosTag::PREP          },
		{ "only",      PosTag::ADV_LY        },
		{ "or",        PosTag::CONJ          },
		{ "other",     PosTag::DET_DEM_QUANT },
		{ "our",       PosTag::DET_POSS      },
		{ "over",      PosTag::PREP          },
		{ "paid",      PosTag::VERB_ED       },
		{ "people",    PosTag::NOUN_PL       },
		{ "per",       PosTag::PREP          },
		{ "put",       PosTag::VERB_ED       },
		{ "run",       PosTag::VERB_ED       },
		{ "said",      PosTag::VERB_ED       },
		{ "same",      PosTag::DET_DEM_QUANT },
		{ "saw",       PosTag::VERB_ED       },
		{ "seen",      PosTag::VERB_ED       },
		{ "sent",      PosTag::VERB_ED       },
		{ "several",   PosTag::DET_DEM_QUANT },
		{ "shall",     PosTag::AUX_MODAL     },
		{ "she",       PosTag::PRON          },
		{ "should",    PosTag::AUX_MODAL     },
		{ "shown",     PosTag::VERB_ED       },
		{ "since",     PosTag::SUB_CONJ      },
		{ "so",        PosTag::CONJ          },
		{ "some",      PosTag::DET_DEM_QUANT },
		{ "soon",      PosTag::ADV_LY        },
		{ "still",     PosTag::ADV_LY        },
		{ "such",      PosTag::DET_DEM_QUANT },
		{ "taken",     PosTag::VERB_ED       },
		{ "than",      PosTag::PREP          },
		{ "that",      PosTag::DET_DEM_QUANT },
		{ "the",       PosTag::DET_THE       },
		{ "their",     PosTag::DET_POSS      },
		{ "them",      PosTag::PRON          },
		{ "then",      PosTag::ADV_LY        },
		{ "there",     PosTag::ADV_LY        },
		{ "therefore", PosTag::ADV_LY        },
		{ "these",     PosTag::DET_DEM_QUANT },
		{ "they",      PosTag::PRON          },
		{ "this",      PosTag::DET_DEM_QUANT },
		{ "those",     PosTag::DET_DEM_QUANT },
		{ "thought",   PosTag::VERB_ED       },
		{ "through",   PosTag::PREP          },
		{ "thus",      PosTag::ADV_LY        },
		{ "to",        PosTag::PREP_TO       },
		{ "told",      PosTag::VERB_ED       },
		{ "took",      PosTag::VERB_ED       },
		{ "toward",    PosTag::PREP          },
		{ "towards",   PosTag::PREP          },
		{ "under",     PosTag::PREP          },
		{ "until",     PosTag::SUB_CONJ      },
		{ "upon",      PosTag::PREP          },
		{ "us",        PosTag::PRON          },
		{ "usually",   PosTag::ADV_LY        },
		{ "very",      PosTag::ADV_LY        },
		{ "via",       PosTag::PREP          },
		{ "was",       PosTag::AUX_BE        },
		{ "we",        PosTag::PRON          },
		{ "went",      PosTag::VERB_ED       },
		{ "were",      PosTag::AUX_BE        },
		{ "when",      PosTag::SUB_CONJ      },
		{ "where",     PosTag::SUB_CONJ      },
		{ "which",     PosTag::PRON          },
		{ "while",     PosTag::SUB_CONJ      },
		{ "who",       PosTag::PRON          },
		{ "whom",      PosTag::PRON          },
		{ "whose",     PosTag::DET_POSS      },
		{ "will",      PosTag::AUX_MODAL     },
		{ "with",      PosTag::PREP          },
		{ "within",    PosTag::PREP          },
		{ "without",   PosTag::PREP          },
		{ "women",     PosTag::NOUN_PL       },
		{ "won",       PosTag::VERB_ED       },
		{ "would",     PosTag::AUX_MODAL     },
		{ "written",   PosTag::VERB_ED       },
		{ "wrote",     PosTag::VERB_ED       },
		{ "yet",       PosTag::CONJ          },
		{ "you",       PosTag::PRON          },
		{ "your",      PosTag::DET_POSS      }
	}};

	const size_t n = std::min<size_t>(curWordLen_, 16);
	std::array<char, 16> buf{};
	for (size_t i = 0; n > i; ++i) {
		buf[i] = static_cast<char>(toAsciiLower(curWordBuf_[i]));
	}
	std::string_view sv(buf.data(), n);

	if (curWordLen_ <= 10) {
		size_t lo = 0;
		size_t hi = LEXICON.size();
		while (lo < hi) {
			size_t mid = lo + ((hi - lo) >> 1);
			if (LEXICON[mid].word < sv) {
				lo = mid + 1;
			} else {
				hi = mid;
			}
		}
		if (lo < LEXICON.size() && LEXICON[lo].word == sv) {
			return LEXICON[lo].tag;
		}
	}

	if (!firstUpper_ && !hasUpper_ && curWordLen_ >= 4) {
		if (curWordLen_ >= 5 && std::memcmp(buf.data() + n - 3, "ing", 3) == 0) return PosTag::VERB_ING;
		if (std::memcmp(buf.data() + n - 2, "ed", 2) == 0) return PosTag::VERB_ED;
		if (std::memcmp(buf.data() + n - 2, "ly", 2) == 0) return PosTag::ADV_LY;

		// Descriptive adjectives (-al, -ic, -ive, -ous, -ful, -less, -ary, -ent, -ant)
		if (curWordLen_ >= 5) {
			if (std::memcmp(buf.data() + n - 3, "ive", 3) == 0 ||
			    std::memcmp(buf.data() + n - 3, "ous", 3) == 0 ||
			    std::memcmp(buf.data() + n - 3, "ful", 3) == 0 ||
			    std::memcmp(buf.data() + n - 3, "ary", 3) == 0 ||
			    std::memcmp(buf.data() + n - 3, "ent", 3) == 0 ||
			    std::memcmp(buf.data() + n - 3, "ant", 3) == 0) {
				return PosTag::ADJ;
			}
			if (curWordLen_ >= 6 && std::memcmp(buf.data() + n - 4, "less", 4) == 0) {
				return PosTag::ADJ;
			}
			if (std::memcmp(buf.data() + n - 2, "al", 2) == 0 ||
			    std::memcmp(buf.data() + n - 2, "ic", 2) == 0) {
				return PosTag::ADJ;
			}
			if (std::memcmp(buf.data() + n - 3, "ize", 3) == 0 ||
			    std::memcmp(buf.data() + n - 3, "ise", 3) == 0 ||
			    std::memcmp(buf.data() + n - 3, "ate", 3) == 0) {
				return PosTag::VERB_INF;
			}
		}

		// Infinitive / base verb following "to", auxiliary, or modal (exclude bare short nouns after "to")
		if (snap_.prevPos == PosTag::AUX_BE_NONFIN || snap_.prevPos == PosTag::AUX_MODAL ||
		    (snap_.prevPos == PosTag::PREP_TO && curWordLen_ >= 4 &&
		     snap_.prev2Pos != PosTag::PREP_IN && snap_.prev2Pos != PosTag::PREP_OF)) {
			return PosTag::VERB_INF;
		}

		// Plural nouns vs. 3rd-person singular present verbs (-s / -es)
		if (buf[n - 1] == 's' && buf[n - 2] != 's' && buf[n - 2] != 'u' && buf[n - 2] != 'i') {
			if (!snap_.clauseHasVerb && !snap_.subjectIsPlural &&
			    (snap_.prevPos == PosTag::NOUN || snap_.prevPos == PosTag::PRON)) {
				return PosTag::VERB_3SG;
			}
			return PosTag::NOUN_PL;
		}
	}

	// Capitalized plural entities (e.g. "States", "Americans")
	if (firstUpper_ && curWordLen_ >= 4 && buf[n - 1] == 's' && buf[n - 2] != 's' && buf[n - 2] != 'u') {
		return PosTag::NOUN_PL;
	}

	return PosTag::NOUN;
}

inline WordCategory ParserFSM::classifyWordCategory(PosTag pos) const noexcept {
	switch (pos) {
	case PosTag::NUM:
		return WordCategory::NUM_STRUCT;
	case PosTag::AUX_BE:
	case PosTag::AUX_BE_NONFIN:
	case PosTag::AUX_HAVE:
	case PosTag::AUX_HAVE_INF:
	case PosTag::AUX_MODAL:
	case PosTag::VERB_INF:
	case PosTag::VERB_ING:
	case PosTag::VERB_ED:
	case PosTag::VERB_3SG:
	case PosTag::ADV_LY:
		return WordCategory::VERB;
	case PosTag::DET_A:
	case PosTag::DET_AN:
	case PosTag::DET_THE:
	case PosTag::DET_DEM_QUANT:
	case PosTag::DET_POSS:
	case PosTag::PREP:
	case PosTag::PREP_OF:
	case PosTag::PREP_IN:
	case PosTag::PREP_TO:
	case PosTag::PREP_BY:
	case PosTag::PREP_FOR:
	case PosTag::CONJ:
	case PosTag::SUB_CONJ:
	case PosTag::PRON:
		return WordCategory::PARTICLE;
	case PosTag::NOUN:
	case PosTag::NOUN_PL:
	case PosTag::ADJ:
	case PosTag::UNK:
	default:
		return WordCategory::NOUN;
	}
}

// ============================================================================
// BLOCK 6 OF 6: WORD SHAPE, BUCKWALTER STEM/AFFIX HASHING & 5-REGIME CLASSIFIER
// ============================================================================
inline void ParserFSM::updateWordShapeAndMorph() noexcept {
	if (curWordLen_ == 0) {
		snap_.wordShape   = WordShape::EMPTY;
		snap_.morphZone   = MorphZone::NONE;
		snap_.curCategory = WordCategory::NONE;
		snap_.stemHash    = 0;
		snap_.affixHash   = 0;
		return;
	}
	if (hasDigit_ && !hasUpper_ && !hasLower_) {
		snap_.wordShape = WordShape::DIGITS;
	} else if (hasDigit_) {
		snap_.wordShape = WordShape::ALNUM;
	} else if (hasUpper_ && !hasLower_) {
		snap_.wordShape = WordShape::UPPER;
	} else if (firstUpper_ && hasLower_) {
		snap_.wordShape = WordShape::TITLE;
	} else if (hasLower_ && !hasUpper_) {
		snap_.wordShape = WordShape::LOWER;
	} else {
		snap_.wordShape = WordShape::MIXED_CASE;
	}
	PosTag pos = classifyClosedClass();
	WordCategory cat = classifyWordCategory(pos);
	snap_.curPos        = pos;
	snap_.curCategory   = cat;
	snap_.isClosedClass = (cat == WordCategory::PARTICLE);
	std::array<uint8_t, 64> lc{};
	const size_t n = std::min<size_t>(curWordLen_, 63);
	for (size_t i = 0; n > i; ++i) {
		lc[i] = toAsciiLower(curWordBuf_[i]);
	}
	size_t stemStart = 0;
	uint32_t prefHash = 0;
	if (n >= 5 && std::memcmp(lc.data(), "inter", 5) == 0) {
		stemStart = 5;
		prefHash = 0x101u;
	}
	else if (n >= 5 && std::memcmp(lc.data(), "trans", 5) == 0) {
		stemStart = 5;
		prefHash = 0x102u;
	}
	else if (n >= 5 && std::memcmp(lc.data(), "under", 5) == 0) {
		stemStart = 5;
		prefHash = 0x103u;
	}
	else if (n >= 4 && std::memcmp(lc.data(), "over", 4) == 0) {
		stemStart = 4;
		prefHash = 0x104u;
	}
	else if (n >= 3 && (std::memcmp(lc.data(), "dis", 3) == 0 ||
	                    std::memcmp(lc.data(), "pre", 3) == 0 ||
	                    std::memcmp(lc.data(), "non", 3) == 0 ||
	                    std::memcmp(lc.data(), "sub", 3) == 0)) {
		stemStart = 3;
		prefHash = 0x105u + lc[0];
	}
	else if (n >= 2 && ((lc[0] == 'u' && lc[1] == 'n') ||
	                    (lc[0] == 'r' && lc[1] == 'e') ||
	                    (lc[0] == 'i' && (lc[1] == 'n' || lc[1] == 'm')))) {
		stemStart = 2;
		prefHash = 0x120u + lc[0];
	}
	size_t stemEnd = n;
	uint32_t suffHash = 0;
	if (n > stemStart + 3) {
		if (n >= 4 && (std::memcmp(lc.data() + n - 4, "tion", 4) == 0 ||
		               std::memcmp(lc.data() + n - 4, "sion", 4) == 0 ||
		               std::memcmp(lc.data() + n - 4, "ment", 4) == 0 ||
		               std::memcmp(lc.data() + n - 4, "ness", 4) == 0 ||
		               std::memcmp(lc.data() + n - 4, "able", 4) == 0 ||
		               std::memcmp(lc.data() + n - 4, "ible", 4) == 0)) {
			stemEnd -= 4;
			suffHash = 0x200u + lc[n - 4];
		} else if (n >= 3 && (std::memcmp(lc.data() + n - 3, "ing", 3) == 0 ||
		                      std::memcmp(lc.data() + n - 3, "ous", 3) == 0 ||
		                      std::memcmp(lc.data() + n - 3, "ive", 3) == 0 ||
		                      std::memcmp(lc.data() + n - 3, "est", 3) == 0)) {
			stemEnd -= 3;
			suffHash = 0x220u + lc[n - 3];
		} else if (n >= 2 && ((lc[n - 2] == 'e' && (lc[n - 1] == 'd' || lc[n - 1] == 'r' || lc[n - 1] == 's')) ||
		                      (lc[n - 2] == 'l' && lc[n - 1] == 'y') ||
		                      (lc[n - 2] == 'a' && lc[n - 1] == 'l'))) {
			stemEnd -= 2;
			suffHash = 0x240u + lc[n - 2];
		} else if (lc[n - 1] == 's') {
			stemEnd -= 1;
			suffHash = 0x260u;
		}
	}
	uint32_t sHash = 0x811C9DC5u;
	for (size_t i = stemStart; stemEnd > i; ++i) {
		sHash = mix32(sHash ^ lc[i] ^ (static_cast<uint32_t>(i - stemStart) << 8));
	}
	snap_.stemHash  = sHash;
	snap_.affixHash = mix32((prefHash << 16) ^ suffHash ^ static_cast<uint32_t>(n - (stemEnd - stemStart)));
	if (2 >= curWordLen_ || (stemStart > 0 && stemStart >= curWordLen_)) {
		snap_.morphZone = MorphZone::PREFIX;
	} else if (5 >= curWordLen_ && suffHash == 0) {
		snap_.morphZone = MorphZone::STEM;
	} else {
		snap_.morphZone = MorphZone::SUFFIX;
	}
}

inline Bucket ParserFSM::classifyBucket(uint8_t c) const noexcept {
	const bool digitPunct       = ((c == '.' || c == ',' || c == '-') && isAsciiDigit(snap_.b2));
	const bool midWordApostrophe = (c == 0x27u && curWordLen_ > 1u && snap_.b2 != 0x27u);
	if (inXmlTag_ || inXmlEntity_ || snap_.inEscapeSeq ||
	        (!midWordApostrophe && (snap_.inWikiMarkup || isWikiMarkupChar(c))) ||
	        c >= 0x80u || snap_.utf8Remaining > 0 ||
	        isNumericOrMathSym(c) || digitPunct || isoStep_ >= 5 ||
	        snap_.curCategory == WordCategory::NUM_STRUCT) {
		return Bucket::NUM_STRUCT_UTF8;
	}
	if (snap_.atWordStart || snap_.atDelimiter) {
		return Bucket::SENTENCE_GRAM;
	}
	if (snap_.isClosedClass || snap_.curCategory == WordCategory::PARTICLE) {
		return Bucket::PARTICLE_GLUE;
	}

	if (snap_.curCategory == WordCategory::VERB || curWordLen_ >= 6) {
		return Bucket::VERB_MORPH;
	}
	return Bucket::NOUN_ENTITY;
}




} // namespace v9plus
