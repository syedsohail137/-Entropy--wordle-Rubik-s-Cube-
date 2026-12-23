// ============================================================================
// BLOCK 1 OF 10: HEADER, INCLUDES & SYNTACTIC + MARKUP TREE CONSTITUENT ENUMS
// DiscourseGrammarPlugin.hpp (E25_ColStruct: Prose + Wiki/XML/HTML/UTF-8)
// ============================================================================
#pragma once

#include "CoreTypes.hpp"
#include "BitHistoryTable.hpp"
#include "ByteBitHeap.hpp"
#include "ParserFSM.hpp"
#include "WikiPreTransform.hpp"
#include <array>
#include <vector>
#include <string_view>
#include <cstdint>
#include <cstring>
#include <algorithm>

namespace v9plus {

enum class PhraseNode : uint8_t {
	NONE   = 0,
	S      = 1,  // Matrix Clause (NP + VP)
	CP     = 2,  // Subordinate / Relative Clause (SUB_CONJ + S)
	NP     = 3,  // Complete Noun Phrase (Det + Adj* + N)
	NP_INC = 4,  // Incomplete NP (Det or Det + Adj awaiting Head Noun)
	VP     = 5,  // Complete Verb Phrase
	VP_AUX = 6,  // Auxiliary / Modal Chain awaiting Main Verb (will / is being / has)
	VP_PAS = 7,  // Passive VP (AUX_BE + V_ED -> expects "by" agent PP or adverb)
	PP     = 8,  // Complete Prepositional Phrase (Prep + NP)
	PP_INC = 9,  // Incomplete PP (Prep awaiting object NP)
	ADJP   = 10, // Adjective Phrase
	ADVP   = 11, // Adverbial Phrase
	CONJ_P = 12  // Coordination pivot awaiting matching XP (XP + and/or + [XP])
};


///

enum class MarkupNode : uint8_t {
	NONE          = 0,
	XML_PAGE      = 1,  // <page> ... </page>
	XML_REV       = 2,  // <revision> ... </revision>
	XML_CONTRIB   = 3,  // <contributor> ... </contributor>
	XML_TEXT      = 4,  // <text ...> ... </text>
	XML_REF       = 5,  // <ref ...> ... </ref>
	XML_OPEN_TAG  = 6,  // <... awaiting >
	XML_ENTITY    = 7,  // &... awaiting ;
	WIKI_TEMPLATE = 8,  // {{... awaiting }}
	WIKI_INFOBOX  = 9,  // {{Infobox ... awaiting }}
	WIKI_LINK     = 10, // [[... awaiting | or ]]
	WIKI_LINK_DSP = 11, // [[target|... awaiting ]]
	WIKI_HEADING  = 12, // ==... awaiting ==
	UTF8_SEQ      = 13, // 0xC2..0xF4 awaiting 10xxxxxx continuation bytes
	HTML_MATH     = 14, // <math> ... </math>
	HTML_TABLE    = 15  // <table> / {| ... </table> / |}
};



///


enum class XmlSchemaPhase : uint8_t {
	NONE        = 0,
	AFTER_PAGE  = 1, // expects <title>
	AFTER_TITLE = 2, // expects <ns> or <id>
	AFTER_NS    = 3, // expects <id>
	AFTER_ID    = 4, // expects <revision> or <redirect
	AFTER_REV   = 5, // expects <id> or <parentid>
	AFTER_TS    = 6, // expects <contributor>
	AFTER_CONTR = 7, // expects <comment>, <minor />, <model>, or <text
	AFTER_TEXT  = 8, // expects <sha1> or </revision>
	AFTER_SHA1  = 9  // expects </revision> -> </page>
};

struct TreeNodeEntry {
	PhraseNode type     = PhraseNode::NONE;
	bool       isPlural = false;
	bool       isProper = false;
	uint8_t    depth    = 0;
};

// ============================================================================
// BLOCK 2 OF 10: SHIFT-REDUCE PHRASE-STRUCTURE TREE STACK (X-BAR / CFG)
// ============================================================================
class PhraseTreeStack {
public:
	static constexpr size_t MAX_STACK = 16;

	PhraseTreeStack() noexcept {
		reset();
	}

	void reset() noexcept {
		stack_.fill(TreeNodeEntry{});
		top_           = 0;
		subjectPlural_ = false;
		hasMatrixSubj_ = false;
		inPassive_     = false;
	}

	void pushWord(PosTag pos, WordShape shape, bool isProperNoun) noexcept {
		if (pos == PosTag::UNK) return;

		TreeNodeEntry leaf{};
		leaf.isPlural = (pos == PosTag::NOUN_PL);
		leaf.isProper = isProperNoun || (shape == WordShape::TITLE);

		switch (pos) {
		case PosTag::DET_A:
		case PosTag::DET_AN:
		case PosTag::DET_THE:
		case PosTag::DET_DEM_QUANT:
		case PosTag::DET_POSS:
			leaf.type     = PhraseNode::NP_INC;
			leaf.isPlural = false;
			break;

		case PosTag::ADJ:
			if (top_ > 0 && stack_[top_ - 1].type == PhraseNode::NP_INC) {
				return;
			}
			leaf.type = PhraseNode::NP_INC;
			break;

		case PosTag::NOUN:
		case PosTag::NOUN_PL:
		case PosTag::PRON:
		case PosTag::NUM:
			leaf.type = PhraseNode::NP;
			if (pos == PosTag::PRON) {
				leaf.isPlural = false;
			}
			break;

		case PosTag::PREP:
		case PosTag::PREP_OF:
		case PosTag::PREP_IN:
		case PosTag::PREP_TO:
		case PosTag::PREP_BY:
		case PosTag::PREP_FOR:
			leaf.type = PhraseNode::PP_INC;
			break;

		case PosTag::AUX_BE:
		case PosTag::AUX_BE_NONFIN:
		case PosTag::AUX_HAVE:
		case PosTag::AUX_HAVE_INF:
		case PosTag::AUX_MODAL:
			leaf.type = PhraseNode::VP_AUX;
			if (pos == PosTag::AUX_BE || pos == PosTag::AUX_BE_NONFIN) {
				inPassive_ = true;
			}
			break;

		case PosTag::VERB_INF:
		case PosTag::VERB_ING:
		case PosTag::VERB_ED:
		case PosTag::VERB_3SG:
			leaf.type = PhraseNode::VP;
			if (pos != PosTag::VERB_ED) {
				inPassive_ = false;
			}
			break;

		case PosTag::ADV_LY:
			if (top_ > 0 && (stack_[top_ - 1].type == PhraseNode::VP_AUX ||
			                 stack_[top_ - 1].type == PhraseNode::VP ||
			                 stack_[top_ - 1].type == PhraseNode::VP_PAS)) {
				return;
			}
			leaf.type = PhraseNode::ADVP;
			break;

		case PosTag::CONJ:
			leaf.type = PhraseNode::CONJ_P;
			break;

		case PosTag::SUB_CONJ:
			leaf.type = PhraseNode::CP;
			break;

		default:
			return;
		}

		pushRaw(leaf);
		reduce();
	}

	uint32_t treeSignature() const noexcept {
		const PhraseNode t0 = (top_ >= 1) ? stack_[top_ - 1].type : PhraseNode::NONE;
		const PhraseNode t1 = (top_ >= 2) ? stack_[top_ - 2].type : PhraseNode::NONE;
		const PhraseNode t2 = (top_ >= 3) ? stack_[top_ - 3].type : PhraseNode::NONE;

		return (static_cast<uint32_t>(t0)            << 16) |
		       (static_cast<uint32_t>(t1)            << 12) |
		       (static_cast<uint32_t>(t2)            << 8)  |
		       (static_cast<uint32_t>(top_ & 0x0Fu)  << 4)  |
		       (subjectPlural_ ? 0x01u : 0u) |
		       (hasMatrixSubj_ ? 0x02u : 0u) |
		       (inPassive_     ? 0x04u : 0u);
	}

	PhraseNode topNode() const noexcept {
		return (top_ > 0) ? stack_[top_ - 1].type : PhraseNode::NONE;
	}

	PhraseNode coordinatedTarget() const noexcept {
		if (top_ >= 2 && stack_[top_ - 1].type == PhraseNode::CONJ_P) {
			return stack_[top_ - 2].type;
		}
		return PhraseNode::NONE;
	}

	bool    activeSubjectIsPlural() const noexcept { return subjectPlural_; }
	bool    isPassiveClause() const noexcept       { return inPassive_; }
	uint8_t embeddingDepth() const noexcept        { return static_cast<uint8_t>(top_); }

private:
	std::array<TreeNodeEntry, MAX_STACK> stack_{};
	size_t top_           = 0;
	bool   subjectPlural_ = false;
	bool   hasMatrixSubj_ = false;
	bool   inPassive_     = false;

	void pushRaw(TreeNodeEntry e) noexcept {
		if (top_ >= MAX_STACK) {
			for (size_t i = 1; MAX_STACK > i; ++i) {
				stack_[i - 1] = stack_[i];
			}
			top_ = MAX_STACK - 1;
		}
		e.depth = static_cast<uint8_t>(top_);
		stack_[top_++] = e;
	}

	void reduce() noexcept {
		bool changed = true;
		while (changed && top_ >= 2) {
			changed = false;
			TreeNodeEntry& right = stack_[top_ - 1];
			TreeNodeEntry& left  = stack_[top_ - 2];

			if (left.type == PhraseNode::NP_INC && right.type == PhraseNode::NP) {
				left.type     = PhraseNode::NP;
				left.isPlural = right.isPlural;
				left.isProper = left.isProper || right.isProper;
				--top_;
				changed = true;
				continue;
			}
			if (left.type == PhraseNode::PP_INC && right.type == PhraseNode::NP) {
				left.type     = PhraseNode::PP;
				left.isPlural = false;
				--top_;
				changed = true;
				continue;
			}
			if (left.type == PhraseNode::NP && right.type == PhraseNode::PP) {
				--top_;
				changed = true;
				continue;
			}
			if (left.type == PhraseNode::VP_AUX && right.type == PhraseNode::VP_AUX) {
				--top_;
				changed = true;
				continue;
			}
			if (left.type == PhraseNode::VP_AUX && right.type == PhraseNode::VP) {
				left.type  = inPassive_ ? PhraseNode::VP_PAS : PhraseNode::VP;
				--top_;
				changed = true;
				continue;
			}
			if ((left.type == PhraseNode::VP || left.type == PhraseNode::VP_PAS) &&
			    right.type == PhraseNode::NP) {
				--top_;
				changed = true;
				continue;
			}
			if ((left.type == PhraseNode::VP || left.type == PhraseNode::VP_PAS) &&
			    right.type == PhraseNode::PP) {
				left.type  = PhraseNode::VP;
				inPassive_ = false;
				--top_;
				changed = true;
				continue;
			}
			if (top_ >= 3 && stack_[top_ - 2].type == PhraseNode::CONJ_P) {
				TreeNodeEntry& firstXP = stack_[top_ - 3];
				if (firstXP.type == right.type) {
					if (firstXP.type == PhraseNode::NP) {
						firstXP.isPlural = true;
					}
					top_ -= 2;
					changed = true;
					continue;
				}
			}
			if (left.type == PhraseNode::NP &&
			    (right.type == PhraseNode::VP || right.type == PhraseNode::VP_AUX ||
			     right.type == PhraseNode::VP_PAS)) {
				if (top_ == 2 && !hasMatrixSubj_) {
					subjectPlural_ = left.isPlural;
					hasMatrixSubj_ = true;
				}
				if (right.type == PhraseNode::VP) {
					left.type = PhraseNode::S;
					--top_;
					changed = true;
					continue;
				}
			}
		}
	}
};

// ============================================================================
// BLOCK 3 OF 10: WIKIXMLSTRUCT NESTED MARKUP / UTF-8 TAG STACK SUBCLASS
// ============================================================================
class WikiXmlStructStack {
public:
	static constexpr size_t MAX_DEPTH = 16;

	WikiXmlStructStack() noexcept {
		reset();
	}

	void reset() noexcept {
		stack_.fill(MarkupNode::NONE);
		top_        = 0;
		schema_     = XmlSchemaPhase::NONE;
		utf8Lead_   = 0;
		utf8Rem_    = 0;
		inQuote_    = false;
	}

	void push(MarkupNode node) noexcept {
		if (node == MarkupNode::NONE) return;
		if (top_ > 0 && stack_[top_ - 1] == node &&
		    (node == MarkupNode::XML_OPEN_TAG || node == MarkupNode::XML_ENTITY ||
		     node == MarkupNode::WIKI_HEADING || node == MarkupNode::UTF8_SEQ)) {
			return;
		}
		if (top_ >= MAX_DEPTH) {
			for (size_t i = 1; MAX_DEPTH > i; ++i) {
				stack_[i - 1] = stack_[i];
			}
			top_ = MAX_DEPTH - 1;
		}
		stack_[top_++] = node;
	}

	void popTo(MarkupNode target) noexcept {
		for (size_t i = top_; i > 0; --i) {
			if (stack_[i - 1] == target) {
top_ = i - 1;
return;
}
}
}
void popOne() noexcept {
if (top_ > 0) --top_;
}
MarkupNode top() const noexcept {
return (top_ > 0) ? stack_[top_ - 1] : MarkupNode::NONE;
}
bool contains(MarkupNode target) const noexcept {
for (size_t i = 0; top_ > i; ++i) {
if (stack_[i] == target) return true;
}
return false;
}
void setSchemaPhase(XmlSchemaPhase ph) noexcept { schema_ = ph; }
XmlSchemaPhase schemaPhase() const noexcept      { return schema_; }
void beginUtf8(uint8_t lead, uint8_t rem) noexcept {
utf8Lead_ = lead;
utf8Rem_  = rem;
push(MarkupNode::UTF8_SEQ);
}
void stepUtf8() noexcept {
if (utf8Rem_ > 0) {
--utf8Rem_;
if (utf8Rem_ == 0) {
utf8Lead_ = 0;
popTo(MarkupNode::UTF8_SEQ);
}
}
}
void clearUtf8() noexcept {
utf8Lead_ = 0;
utf8Rem_  = 0;
popTo(MarkupNode::UTF8_SEQ);
}
uint8_t utf8Lead() const noexcept { return utf8Lead_; }
uint8_t utf8Rem() const noexcept  { return utf8Rem_; }
void    toggleQuote() noexcept    { inQuote_ = !inQuote_; }
void    clearQuote() noexcept     { inQuote_ = false; }
bool    inQuote() const noexcept  { return inQuote_; }
uint32_t signature() const noexcept {
const MarkupNode m0 = (top_ >= 1) ? stack_[top_ - 1] : MarkupNode::NONE;
const MarkupNode m1 = (top_ >= 2) ? stack_[top_ - 2] : MarkupNode::NONE;
const MarkupNode m2 = (top_ >= 3) ? stack_[top_ - 3] : MarkupNode::NONE;
return (static_cast<uint32_t>(m0)           << 20) |
(static_cast<uint32_t>(m1)           << 16) |
(static_cast<uint32_t>(m2)           << 12) |
(static_cast<uint32_t>(schema_)      << 8)  |
(static_cast<uint32_t>(top_ & 0x0Fu) << 4)  |
(static_cast<uint32_t>(utf8Rem_ & 3u)<< 1)  |
(inQuote_ ? 1u : 0u);
}
private:
std::array<MarkupNode, MAX_DEPTH> stack_{};
size_t         top_      = 0;
XmlSchemaPhase schema_   = XmlSchemaPhase::NONE;
uint8_t        utf8Lead_ = 0;
uint8_t        utf8Rem_  = 0;
bool           inQuote_  = false;
};
// ============================================================================
// BLOCK 4 OF 10: DISCOURSEGRAMMARPLUGIN CLASS DECLARATION (PROSE + WIKIXMLSTRUCT)
// ============================================================================
class DiscourseGrammarPlugin {
public:
static constexpr size_t   MAX_PAGE_ENTITIES = 64;
static constexpr size_t   MAX_NAME_LEN      = 24;
static constexpr size_t   MAX_MARKUP_TOK    = 40;
static constexpr size_t   CLUSTER_BUCKETS   = 65536;
static constexpr uint32_t CLUSTER_MASK      = CLUSTER_BUCKETS - 1;
enum CorrelativeFrame : uint8_t {
CF_NONE    = 0,
CF_BETWEEN = 1,
CF_FROM    = 2,
CF_BOTH    = 3,
CF_EITHER  = 4,
CF_NEITHER = 5,
CF_SUCH_AS = 6,
CF_KNOWN   = 7
};
enum PronounDominance : uint8_t {
PD_NONE = 0,
PD_HE   = 1,
PD_SHE  = 2,
PD_IT   = 3,
PD_THEY = 4
};
DiscourseGrammarPlugin()
: mDiscourseHist_(20),
wordToCluster_(CLUSTER_BUCKETS, 0)
{
reset();
}
void     reset() noexcept;
void     prepareByte(const ContextSnapshot& snap) noexcept;
uint16_t predictBit(const ContextSnapshot& snap) noexcept;
void     updateBit(int bit, const ContextSnapshot& snap) noexcept;
void     advanceByte(uint8_t c, const ContextSnapshot& snap) noexcept;
bool hasActiveSignal() const noexcept {
return hasSignal_;
}
const PhraseTreeStack& tree() const noexcept {
return treeStack_;
}
const WikiXmlStructStack& markupTree() const noexcept {
return markupStack_;
}
private:
struct PageEntity {
uint8_t len   = 0;
uint8_t count = 0;
std::array<uint8_t, MAX_NAME_LEN> name{};
};
BitHistoryTable      mDiscourseHist_;
std::vector<uint8_t> wordToCluster_;
PhraseTreeStack      treeStack_{};
WikiXmlStructStack   markupStack_{};
// Article-level prose state (reset on every )
std::array<PageEntity, MAX_PAGE_ENTITIES> entities_{};
size_t           entityCount_   = 0;
std::array<uint16_t, 5> pronounCounts_{};
PronounDominance domPronoun_    = PD_NONE;
uint32_t         sectionHash_   = 0;
uint32_t         prevTopicHash_ = 0;
// Clause & word state
CorrelativeFrame corrFrame_     = CF_NONE;
uint8_t          corrAge_       = 0;
uint8_t          prevCluster_   = 0;
bool             prevCapWord_   = false;
bool             inSectionHdr_  = false;
uint32_t         secHdrHash_    = 0;
std::array<uint8_t, MAX_NAME_LEN> curWord_{};
size_t curWordLen_ = 0;
// WikiXmlStruct token & template state
std::array<uint8_t, MAX_MARKUP_TOK> curMarkupTok_{};
size_t   curMarkupLen_      = 0;
uint8_t  markupTrigger_     = 0; // '<', '&', '{', '[', '|', '='
uint8_t  prevByte_          = 0;
uint8_t  prev2Byte_         = 0;
uint16_t lastClosedTagHash_ = 0;
uint16_t articleTplHash_    = 0;
bool     inMarkupMode_      = false;
/* std::array<uint32_t, 256> byteWeights_{};
ByteBitHeap               heap_{}; */
std::array<uint32_t, 256> byteWeights_{};
std::array<uint16_t, 256> fallbackCharHist_{};
ByteBitHeap               heap_{};

uint64_t                  totalWeight_ = 0;
bool                      hasSignal_   = false;
static bool isMarkupContext(const ContextSnapshot& snap) noexcept;
void resetArticleState() noexcept;
void addWordWeight(std::string_view w, uint32_t weight) noexcept;
void addCompletionWeight(std::string_view fullTok, size_t matchedLen, uint32_t weight) noexcept;
// Prose helpers
void buildTreeOnsetPriors(const ContextSnapshot& snap) noexcept;
void buildOnsetPriors(const ContextSnapshot& snap) noexcept;
void buildMidWordEntityCompletions(const ContextSnapshot& snap) noexcept;
void registerEntitySurname() noexcept;
void onWordCompleted(const ContextSnapshot& snap) noexcept;
// WikiXmlStruct helpers
void buildXmlAndEntityPriors(const ContextSnapshot& snap) noexcept;
void buildWikiTemplateAndLinkPriors(const ContextSnapshot& snap) noexcept;
void buildUtf8ContinuationPriors(const ContextSnapshot& snap) noexcept;
void advanceMarkupState(uint8_t c, const ContextSnapshot& snap) noexcept;
void commitClosedXmlTag() noexcept;
};
// ============================================================================
// BLOCK 5 OF 10: LIFECYCLE HOOKS (RESET, PREPAREBYTE, PREDICTBIT, UPDATEBIT)
// ============================================================================
inline bool DiscourseGrammarPlugin::isMarkupContext(const ContextSnapshot& snap) noexcept {
return snap.inXmlTag ||
snap.inXmlEntity ||
snap.inWikiMarkup ||
snap.inInfobox ||
snap.inWikiLinkPipe ||
(snap.utf8Remaining > 0) ||
(snap.pipeColIdx > 0) ||
(snap.activeBucket == Bucket::NUM_STRUCT_UTF8);
}
inline void DiscourseGrammarPlugin::reset() noexcept {
mDiscourseHist_.reset();
std::fill(wordToCluster_.begin(), wordToCluster_.end(), 0);
resetArticleState();
prevTopicHash_     = 0;
prevCluster_       = 0;
curWord_.fill(0);
curWordLen_        = 0;
curMarkupTok_.fill(0);
curMarkupLen_      = 0;
markupTrigger_     = 0;
prevByte_          = 0;
prev2Byte_         = 0;
lastClosedTagHash_ = 0;
articleTplHash_    = 0;
inMarkupMode_      = false;
inSectionHdr_      = false;
secHdrHash_        = 0;
/* byteWeights_.fill(0);
heap_.clear(); */
byteWeights_.fill(0);
fallbackCharHist_.fill(0);
heap_.clear();

totalWeight_       = 0;
hasSignal_         = false;
}
inline void DiscourseGrammarPlugin::prepareByte(const ContextSnapshot& snap) noexcept {
byteWeights_.fill(0);
totalWeight_  = 0;
hasSignal_    = false;
inMarkupMode_ = false;
if (snap.inEscapeSeq) {
heap_.clear();
return;
}
if (isMarkupContext(snap) || markupTrigger_ != 0 || markupStack_.utf8Rem() > 0) {
inMarkupMode_ = true;
buildXmlAndEntityPriors(snap);
buildWikiTemplateAndLinkPriors(snap);
buildUtf8ContinuationPriors(snap);
} else {
if (snap.atWordStart && !snap.atDelimiter) {
buildTreeOnsetPriors(snap);
buildOnsetPriors(snap);
} else if (curWordLen_ > 0) {
buildMidWordEntityCompletions(snap);
}
}
/* uint64_t tot = 0;
for (uint32_t w : byteWeights_) tot += w;
if (tot > 0) {
heap_.buildFromWeights(byteWeights_);
totalWeight_ = tot;
hasSignal_   = true;
} else {
heap_.clear();
}
} */
uint64_t tot = 0;
for (uint32_t w : byteWeights_) tot += w;
if (tot == 0) {
for (size_t b = 0; b < 256; ++b) {
byteWeights_[b] = static_cast<uint32_t>(fallbackCharHist_[b]) + 1u;
}
tot = 1; // Low-weight fallback so predictBit() scales conf = 2/64
}
heap_.buildFromWeights(byteWeights_);
totalWeight_ = tot;
hasSignal_   = true;
}


inline uint16_t DiscourseGrammarPlugin::predictBit(const ContextSnapshot& snap) noexcept {
if (!hasSignal_ || snap.inEscapeSeq) {
return PROB_HALF;
}
const uint16_t rawP = heap_.predictBit(snap.bitIdx, snap.partialByte);
const uint32_t conf = static_cast<uint32_t>(std::min<uint64_t>(totalWeight_ * 2ull, 56ull));
const uint16_t priorP = clampProb(static_cast<int32_t>(
((64u - conf) * PROB_HALF + conf * rawP + 32u) >> 6));
uint64_t ctx = 0;
if (inMarkupMode_) {
const uint32_t mSig = markupStack_.signature();
ctx = hashCombine(0x57494B49u, // "WIKI"
(static_cast<uint64_t>(mSig)                   << 32) |
(static_cast<uint64_t>(lastClosedTagHash_)     << 16) |
(static_cast<uint64_t>(snap.pipeColIdx & 15u)  << 12) |
(static_cast<uint64_t>(snap.bitIdx)            << 8)  |
snap.partialByte);
} else {
const uint32_t tSig = treeStack_.treeSignature();
ctx = hashCombine(0xD15C0u,
(static_cast<uint64_t>(tSig)                   << 40) |
(static_cast<uint64_t>(sectionHash_ & 0xFFFFu) << 24) |
(static_cast<uint64_t>(corrFrame_)             << 21) |
(static_cast<uint64_t>(domPronoun_)            << 18) |
(static_cast<uint64_t>(prevCluster_)           << 10) |
(static_cast<uint64_t>(snap.bitIdx)            << 7)  |
(snap.partialByte >> 1));
}
const uint16_t histP = mDiscourseHist_.predict(ctx, priorP);
const uint32_t blended = (static_cast<uint32_t>(priorP) * 3u + static_cast<uint32_t>(histP) + 2u) >> 2;
return clampProb(static_cast<int32_t>(blended));
}
inline void DiscourseGrammarPlugin::updateBit(int bit, const ContextSnapshot& snap) noexcept {
if (hasSignal_ && !snap.inEscapeSeq) {
mDiscourseHist_.update(bit, 4);
}
}
// ============================================================================
// BLOCK 6 OF 10: END-OF-BYTE SYNCHRONIZATION & ARTICLE STATE RESET
// ============================================================================
inline void DiscourseGrammarPlugin::resetArticleState() noexcept {
	entities_.fill(PageEntity{});
	entityCount_ = 0;
	pronounCounts_.fill(0);
	domPronoun_        = PD_NONE;
	sectionHash_       = 0;
	corrFrame_         = CF_NONE;
	corrAge_           = 0;
	prevCapWord_       = false;
	curMarkupLen_      = 0;
	markupTrigger_     = 0;
	lastClosedTagHash_ = 0;
	articleTplHash_    = 0;
	treeStack_.reset();
	markupStack_.reset();
}

/* inline void DiscourseGrammarPlugin::advanceByte(uint8_t c, const ContextSnapshot& snap) noexcept {
	// Guard WikiPreTransform 0xFE escape pairs so they never corrupt markup or UTF-8 FSMs
	if (c == WikiPreTransform::ESC_BYTE || snap.inEscapeSeq) { */
	inline void DiscourseGrammarPlugin::advanceByte(uint8_t c, const ContextSnapshot& snap) noexcept {
	if (fallbackCharHist_[c] < 4096u) {
		++fallbackCharHist_[c];
	} else {
		for (size_t b = 0; b < 256; ++b) fallbackCharHist_[b] >>= 1;
	}
	// Guard WikiPreTransform 0xFE escape pairs so they never corrupt markup or UTF-8 FSMs
	if (c == WikiPreTransform::ESC_BYTE || snap.inEscapeSeq) {

		markupStack_.clearUtf8();
		curMarkupLen_  = 0;
		markupTrigger_ = 0;
		prev2Byte_     = prevByte_;
		prevByte_      = c;
		return;
	}

	// Detect new <page> boundary via pageTopicHash reset
	if (snap.pageTopicHash == 0 && prevTopicHash_ != 0) {
		resetArticleState();
	}
	prevTopicHash_ = snap.pageTopicHash;

	// Advance WikiXmlStruct nested tag, template, entity & UTF-8 state machine
	advanceMarkupState(c, snap);

	// Track == Section Headers ==
	if (c == '=' && 3u >= snap.lineOffset) {
		inSectionHdr_ = true;
		secHdrHash_   = 0x811C9DC5u;
	} else if (inSectionHdr_) {
		if (c == '\n') {
			inSectionHdr_ = false;
			sectionHash_  = secHdrHash_;
		} else if (c != '=' && c != ' ') {
			secHdrHash_ = mix32(secHdrHash_ ^ toAsciiLower(c));
		}
	}

	// Accumulate prose word characters when outside XML tags/entities
///
	// Accumulate prose word characters when outside XML tags/entities (aligned with ParserFSM)
	const bool isProseWordByte =
	    !snap.inXmlTag && !snap.inXmlEntity &&
	    (isAsciiAlpha(c) || isAsciiDigit(c) || (c >= 0x80u && c != WikiPreTransform::ESC_BYTE) ||
	     (c == '\'' && curWordLen_ > 0));

	if (isProseWordByte) {
		if (MAX_NAME_LEN > curWordLen_) {
			curWord_[curWordLen_++] = c;
		}
	} else {
		if (curWordLen_ > 0) {
			onWordCompleted(snap);
			curWordLen_ = 0;
		}
		if (c == '.' || c == '!' || c == '?' || c == '\n') {
			corrFrame_   = CF_NONE;
			corrAge_     = 0;
			prevCapWord_ = false;
			treeStack_.reset();
		} else if (corrFrame_ != CF_NONE && ++corrAge_ > 12) {
			corrFrame_ = CF_NONE;
			corrAge_   = 0;
		}
	}


///

	prev2Byte_ = prevByte_;
	prevByte_  = c;
}

// ============================================================================
// BLOCK 7 OF 10: SYNTACTIC TREE & DISCOURSE WORD-ONSET PRIORS (PROSE)
// ============================================================================
inline void DiscourseGrammarPlugin::addWordWeight(std::string_view w, uint32_t weight) noexcept {
	if (!w.empty()) {
		byteWeights_[static_cast<uint8_t>(w[0])] += weight;
	}
}

inline void DiscourseGrammarPlugin::addCompletionWeight(
    std::string_view fullTok, size_t matchedLen, uint32_t weight) noexcept
{
	if (fullTok.size() > matchedLen) {
		byteWeights_[static_cast<uint8_t>(fullTok[matchedLen])] += weight;
	}
}

inline void DiscourseGrammarPlugin::buildTreeOnsetPriors(const ContextSnapshot& snap) noexcept {
	const PhraseNode top   = treeStack_.topNode();
	const PhraseNode coord = treeStack_.coordinatedTarget();

	if (top == PhraseNode::CONJ_P && coord != PhraseNode::NONE) {
		if (coord == PhraseNode::NP || coord == PhraseNode::PP) {
			addWordWeight("the", 14u);
			addWordWeight("a",   8u);
			addWordWeight("his", 6u);
			addWordWeight("her", 6u);
			addWordWeight("its", 6u);
			for (size_t i = 0; entityCount_ > i; ++i) {
				if (entities_[i].len > 0) {
					byteWeights_[entities_[i].name[0]] += 6u;
				}
			}
		} else if (coord == PhraseNode::VP) {
			for (uint8_t ch = 'a'; 'z' >= ch; ++ch) {
				byteWeights_[ch] += 3u;
			}
		}
		return;
	}

	switch (top) {
	case PhraseNode::NONE:
	case PhraseNode::S:
	case PhraseNode::CP:
		for (size_t i = 0; entityCount_ > i; ++i) {
			if (entities_[i].len > 0) {
				byteWeights_[entities_[i].name[0]] += static_cast<uint32_t>(entities_[i].count) * 4u;
			}
		}
		break;

	case PhraseNode::PP_INC:
		addWordWeight("the", 18u);
		addWordWeight("a",   10u);
		addWordWeight("an",  6u);
		for (size_t i = 0; entityCount_ > i; ++i) {
			if (entities_[i].len > 0) {
				byteWeights_[entities_[i].name[0]] += static_cast<uint32_t>(entities_[i].count) * 3u;
			}
		}
		break;

	case PhraseNode::NP_INC:
		for (uint8_t ch = 'a'; 'z' >= ch; ++ch) {
			byteWeights_[ch] += 2u;
		}
		if (snap.inProperNounPhrase) {
			for (uint8_t ch = 'A'; 'Z' >= ch; ++ch) {
				byteWeights_[ch] += 4u;
			}
		}
		break;

	case PhraseNode::VP_AUX:
		addWordWeight("a",    10u);
		addWordWeight("the",  10u);
		addWordWeight("born", 10u);
		addWordWeight("be",   8u);
		addWordWeight("been", 8u);
		addWordWeight("not",  8u);
		break;

	case PhraseNode::VP_PAS:
		addWordWeight("by", 20u);
		addWordWeight("in", 14u);
		addWordWeight("to", 8u);
		addWordWeight("on", 6u);
		break;

	case PhraseNode::NP:
		if (treeStack_.embeddingDepth() == 1) {
			if (treeStack_.activeSubjectIsPlural()) {
				addWordWeight("were", 16u);
				addWordWeight("are",  14u);
				addWordWeight("have", 12u);
			} else {
				addWordWeight("was",  18u);
				addWordWeight("is",   16u);
				addWordWeight("has",  12u);
			}
			addWordWeight("of", 12u);
			addWordWeight("in", 10u);
		}
		break;

	default:
		break;
	}
}

inline void DiscourseGrammarPlugin::buildOnsetPriors(const ContextSnapshot& snap) noexcept {
	if (corrFrame_ != CF_NONE && corrAge_ >= 1) {
		switch (corrFrame_) {
		case CF_BETWEEN:
		case CF_BOTH:
			addWordWeight("and", 28u);
			break;
		case CF_FROM:
			addWordWeight("to",    24u);
			addWordWeight("until", 10u);
			break;
		case CF_EITHER:
			addWordWeight("or", 28u);
			break;
		case CF_NEITHER:
			addWordWeight("nor", 28u);
			break;
		case CF_SUCH_AS:
		case CF_KNOWN:
			addWordWeight("as", 26u);
			break;
		default:
			break;
		}
	}

	if ((snap.sentenceStart || snap.prevPos == PosTag::CONJ || snap.prevPos == PosTag::SUB_CONJ) &&
	        domPronoun_ != PD_NONE) {
		const bool cap = snap.sentenceStart;
		switch (domPronoun_) {
		case PD_HE:
			addWordWeight(cap ? "He"  : "he",  22u);
			addWordWeight(cap ? "His" : "his", 12u);
			break;
		case PD_SHE:
			addWordWeight(cap ? "She" : "she", 22u);
			addWordWeight(cap ? "Her" : "her", 12u);
			break;
		case PD_IT:
			addWordWeight(cap ? "It"  : "it",  18u);
			addWordWeight(cap ? "Its" : "its", 10u);
			break;
		case PD_THEY:
			addWordWeight(cap ? "They"  : "they",  18u);
			addWordWeight(cap ? "Their" : "their", 10u);
			break;
		default:
			break;
		}
	}

	if (snap.sentenceStart || snap.prevPos == PosTag::PREP_BY ||
	        snap.prevPos == PosTag::PREP_OF || snap.prevPos == PosTag::PREP ||
	        snap.prevPos == PosTag::DET_THE) {
		for (size_t i = 0; entityCount_ > i; ++i) {
			const auto& ent = entities_[i];
			if (ent.len > 0) {
				byteWeights_[ent.name[0]] += static_cast<uint32_t>(ent.count) * 4u;
			}
		}
	}
}

// ============================================================================
// BLOCK 8 OF 10: MID-WORD ENTITY COMPLETION & WORD-BOUNDARY TREE UPDATE
// ============================================================================
inline void DiscourseGrammarPlugin::buildMidWordEntityCompletions(const ContextSnapshot& snap) noexcept {
	(void)snap;
	for (size_t i = 0; entityCount_ > i; ++i) {
		const auto& ent = entities_[i];
		if (ent.len > curWordLen_ &&
		        std::memcmp(ent.name.data(), curWord_.data(), curWordLen_) == 0) {
			byteWeights_[ent.name[curWordLen_]] += static_cast<uint32_t>(ent.count) * 8u;
		}
	}
}

inline void DiscourseGrammarPlugin::registerEntitySurname() noexcept {
	if (3 > curWordLen_ || curWordLen_ > MAX_NAME_LEN) return;
	for (size_t i = 0; entityCount_ > i; ++i) {
		if (entities_[i].len == curWordLen_ &&
		        std::memcmp(entities_[i].name.data(), curWord_.data(), curWordLen_) == 0) {
			if (32u > entities_[i].count) {
				++entities_[i].count;
			}
			return;
		}
	}

	size_t slot = entityCount_;
	if (MAX_PAGE_ENTITIES > entityCount_) {
		++entityCount_;
	} else {
		uint8_t minCnt = 255u;
		slot = 0;
		for (size_t i = 0; MAX_PAGE_ENTITIES > i; ++i) {
			if (minCnt > entities_[i].count) {
				minCnt = entities_[i].count;
				slot   = i;
			}
		}
	}

	PageEntity& dst = entities_[slot];
	dst.len   = static_cast<uint8_t>(curWordLen_);
	dst.count = 2u;
	std::memcpy(dst.name.data(), curWord_.data(), curWordLen_);
}
///

inline void DiscourseGrammarPlugin::onWordCompleted(const ContextSnapshot& snap) noexcept {
	std::array<char, MAX_NAME_LEN> lc{};
	const size_t n = std::min<size_t>(curWordLen_, MAX_NAME_LEN);
	for (size_t i = 0; n > i; ++i) {
		lc[i] = static_cast<char>(toAsciiLower(curWord_[i]));
	}
	std::string_view w(lc.data(), n);

	const PosTag completedPos = (snap.curPos != PosTag::UNK) ? snap.curPos : snap.prevPos;
	treeStack_.pushWord(completedPos, snap.wordShape, snap.inProperNounPhrase);



///
	if (w == "between")      { corrFrame_ = CF_BETWEEN; corrAge_ = 0; }
	else if (w == "from")    { corrFrame_ = CF_FROM;    corrAge_ = 0; }
	else if (w == "both")    { corrFrame_ = CF_BOTH;    corrAge_ = 0; }
	else if (w == "either")  { corrFrame_ = CF_EITHER;  corrAge_ = 0; }
	else if (w == "neither") { corrFrame_ = CF_NEITHER; corrAge_ = 0; }
	else if (w == "such")    { corrFrame_ = CF_SUCH_AS; corrAge_ = 0; }
	else if (w == "known")   { corrFrame_ = CF_KNOWN;   corrAge_ = 0; }
	else if ((corrFrame_ == CF_BETWEEN || corrFrame_ == CF_BOTH) && w == "and") { corrFrame_ = CF_NONE; }
	else if (corrFrame_ == CF_FROM && (w == "to" || w == "until"))              { corrFrame_ = CF_NONE; }
	else if (corrFrame_ == CF_EITHER && w == "or")                              { corrFrame_ = CF_NONE; }
	else if (corrFrame_ == CF_NEITHER && w == "nor")                            { corrFrame_ = CF_NONE; }
	else if ((corrFrame_ == CF_SUCH_AS || corrFrame_ == CF_KNOWN) && w == "as") { corrFrame_ = CF_NONE; }

	PronounDominance obs = PD_NONE;
	if (w == "he" || w == "his" || w == "him")          obs = PD_HE;
else if (w == "she" || w == "her" || w == "hers")   obs = PD_SHE;
else if (w == "it" || w == "its")                   obs = PD_IT;
else if (w == "they" || w == "their" || w == "them") obs = PD_THEY;
	if (obs != PD_NONE) {
		++pronounCounts_[obs];
		uint16_t bestC = 0;
		for (int p = 1; 4 >= p; ++p) {
			if (pronounCounts_[p] > bestC) {
				bestC       = pronounCounts_[p];
				domPronoun_ = static_cast<PronounDominance>(p);
			}
		}
	}

const bool isCap = isAsciiUpper(curWord_[0]);
if (isCap && prevCapWord_ && !snap.sentenceStart) {
registerEntitySurname();
}
prevCapWord_ = isCap;
uint32_t wHash = 0x811C9DC5u;
for (size_t i = 0; n > i; ++i) {
wHash = mix32(wHash ^ static_cast<uint8_t>(lc[i]));
}
const uint8_t ctxSig = static_cast<uint8_t>(
mix32((static_cast<uint32_t>(completedPos) << 8) ^
(static_cast<uint32_t>(snap.wordShape) << 4) ^
(snap.clauseHasVerb ? 1u : 0u)) & 0xFFu);
uint8_t& slot = wordToCluster_[wHash & CLUSTER_MASK];
prevCluster_  = (slot != 0) ? slot : ctxSig;
slot          = ctxSig;
}
// ============================================================================
// BLOCK 9 OF 10: WIKIXMLSTRUCT CANDIDATE BUILDERS (XML, ENTITIES, WIKI, UTF-8)
// ============================================================================
inline void DiscourseGrammarPlugin::buildXmlAndEntityPriors(const ContextSnapshot& snap) noexcept {
std::string_view cur(reinterpret_cast<const char*>(curMarkupTok_.data()), curMarkupLen_);
auto matchesPrefix = [&](std::string_view cand) noexcept -> bool {
return cand.size() > cur.size() &&
(cur.empty() || std::memcmp(cand.data(), cur.data(), cur.size()) == 0);
};

///

// 1. Inside <... XML / HTML tag
if (markupTrigger_ == '<' || snap.inXmlTag) {
struct XmlTagPrior { std::string_view tag; uint8_t w; };

		static constexpr std::array<XmlTagPrior, 32> XML_TAGS = {{
			{ "page>\n    <title>", 14 },
			{ "/title>\n    <", 14 },
			{ "ns>0</ns>\n    <id>", 14 },
			{ "id>", 12 },
			{ "/id>\n    <revision>\n      <id>", 16 },
			{ "/id>\n      <timestamp>", 14 },
			{ "/id>\n      <contributor>\n        <", 14 },
			{ "parentid>", 12 },
			{ "/parentid>\n      <timestamp>", 14 },
			{ "timestamp>", 12 },
			{ "/timestamp>\n      <contributor>\n        <", 14 },
			{ "contributor>\n        <", 12 },
			{ "/username>\n        <id>", 14 },
			{ "ip>", 10 },
			{ "/ip>\n      </contributor>\n      ", 12 },
			{ "/contributor>\n      <", 12 },
			{ "comment>", 10 },
			{ "minor />\n", 12 },
			{ "model>wikitext</model>\n", 14 },
			{ "format>text/x-wiki</format>\n", 14 },
			{ "text xml:space=\"preserve\">", 18 },
			{ "text bytes=\"", 14 },
			{ "sha1>", 12 },
			{ "/sha1>\n", 12 },
			{ "/text>\n    </revision>\n  </page>\n", 16 },
			{ "redirect title=\"", 12 },
			{ "restrictions>", 8 },
			{ "mediawiki ", 8 },
			{ "siteinfo>", 8 },
			{ "/siteinfo>", 8 },
			{ "namespaces>", 8 },
			{ "namespace key=\"", 8 }
		}};
		static constexpr std::array<XmlTagPrior, 44> INLINE_TAGS = {{
			{ "ref name=\"", 22 },
			{ "ref group=\"", 12 },
			{ "ref>", 18 },
			{ "/ref>", 24 },
			{ "references />", 16 },
			{ "references/>", 12 },
			{ "br />", 18 },
			{ "br/>", 12 },
			{ "br>", 10 },
			{ "small>", 10 },
			{ "/small>", 10 },
			{ "!-- ", 10 },
			{ "sub>", 10 },
			{ "/sub>", 10 },
			{ "sup>", 10 },
			{ "/sup>", 10 },
			{ "math>", 12 },
			{ "/math>", 12 },
			{ "nowiki>", 10 },
			{ "/nowiki>", 10 },
			{ "nowiki />", 10 },
			{ "gallery>", 10 },
			{ "/gallery>", 10 },
			{ "blockquote>", 10 },
			{ "/blockquote>", 10 },
			{ "code>", 10 },
			{ "/code>", 10 },
			{ "span ", 10 },
			{ "/span>", 10 },
			{ "div ", 10 },
			{ "/div>", 10 },
			{ "center>", 8 },
			{ "/center>", 8 },
			{ "big>", 8 },
			{ "/big>", 8 },
			{ "onlyinclude>", 8 },
			{ "/onlyinclude>", 8 },
			{ "noinclude>", 8 },
			{ "/noinclude>", 8 },
			{ "includeonly>", 8 },
			{ "/includeonly>", 8 },
			{ "table>", 8 },
			{ "/table>", 8 },
			{ "tr>", 8 }
		}};

for (const auto& item : XML_TAGS) {
if (matchesPrefix(item.tag)) {
uint32_t bonus = item.w;
if ((markupStack_.schemaPhase() == XmlSchemaPhase::AFTER_PAGE  && item.tag[0] == 't') ||
(markupStack_.schemaPhase() == XmlSchemaPhase::AFTER_TITLE && (item.tag[0] == 'n' || item.tag[0] == 'i')) ||
(markupStack_.schemaPhase() == XmlSchemaPhase::AFTER_ID    && item.tag[0] == 'r') ||
(markupStack_.schemaPhase() == XmlSchemaPhase::AFTER_TS    && item.tag[0] == 'c') ||
(markupStack_.schemaPhase() == XmlSchemaPhase::AFTER_CONTR && item.tag[0] == 't')) {
bonus += 14u;
}
addCompletionWeight(item.tag, cur.size(), bonus);
}
}
for (const auto& item : INLINE_TAGS) {
if (matchesPrefix(item.tag)) {
uint32_t bonus = item.w;
if (item.tag[0] == '/' &&
    ((item.tag == "/ref>" && markupStack_.contains(MarkupNode::XML_REF)) ||
     (item.tag == "/math>" && markupStack_.contains(MarkupNode::HTML_MATH)) ||
     (item.tag == "/table>" && markupStack_.contains(MarkupNode::HTML_TABLE)))) {
bonus += 16u;
}
addCompletionWeight(item.tag, cur.size(), bonus);
}
}
return;
}
// 2. Inside &...; XML / HTML entity (including double-escaped &amp;... & numeric refs)
if (markupTrigger_ == '&' || snap.inXmlEntity) {
struct EntityPrior { std::string_view ent; uint8_t w; };
static constexpr std::array<EntityPrior, 44> ENTITIES = {{
{ "quot;", 24 },
{ "amp;", 22 },
{ "lt;", 20 },
{ "gt;", 20 },
{ "apos;", 16 },
{ "ndash;", 18 },
{ "mdash;", 16 },
{ "nbsp;", 18 },
{ "lsquo;", 14 },
{ "rsquo;", 14 },
{ "ldquo;", 14 },
{ "rdquo;", 14 },
{ "hellip;", 14 },
{ "middot;", 12 },
{ "bull;", 12 },
{ "deg;", 14 },
{ "times;", 14 },
{ "minus;", 14 },
{ "plusmn;", 12 },
{ "divide;", 10 },
{ "approx;", 10 },
{ "ne;", 10 },
{ "le;", 10 },
{ "ge;", 10 },
{ "micro;", 10 },
{ "copy;", 10 },
{ "reg;", 10 },
{ "trade;", 10 },
{ "euro;", 10 },
{ "pound;", 10 },
{ "rarr;", 10 },
{ "larr;", 10 },
{ "alpha;", 10 },
{ "beta;", 10 },
{ "gamma;", 10 },
{ "delta;", 10 },
{ "pi;", 10 },
{ "sigma;", 10 },
{ "omega;", 10 },
{ "amp;quot;", 22 },
{ "amp;ndash;", 18 },
{ "amp;mdash;", 18 },
{ "amp;lt;", 16 },
{ "lt;ref", 16 }
}};
for (const auto& item : ENTITIES) {
if (matchesPrefix(item.ent)) {
addCompletionWeight(item.ent, cur.size(), item.w);
}
}
if (cur.empty()) {
byteWeights_['#'] += 12u;
} else if (cur[0] == '#') {
static constexpr std::array<EntityPrior, 8> NUM_REFS = {{
{ "#160;", 16 },
{ "#8211;", 14 },
{ "#8212;", 14 },
{ "#8217;", 12 },
{ "#91;", 10 },
{ "#93;", 10 },
{ "#124;", 10 },
{ "#x", 10 }
}};
for (const auto& item : NUM_REFS) {
if (matchesPrefix(item.ent)) {
addCompletionWeight(item.ent, cur.size(), item.w);
}
}
}
return;
}



///

//
// 3. Schema-driven next-tag expectation at line start right after '>'
// 3. Schema-driven next-tag & indentation expectation after '>' and '\n'
const XmlSchemaPhase ph = markupStack_.schemaPhase();
if (ph != XmlSchemaPhase::NONE) {
	if (prevByte_ == '>') {
		byteWeights_['\n'] += 32u;
	} else if (prevByte_ == '\n') {
		if (ph == XmlSchemaPhase::AFTER_SHA1 || ph == XmlSchemaPhase::AFTER_TEXT) {
			byteWeights_[' '] += 36u;
		} else {
			byteWeights_[' '] += 40u;
		}
	} else if (prevByte_ == ' ' && snap.lineOffset <= 10u) {
		// Exact MediaWiki XML indentation depths:
		// 2 spaces: </page>
		// 4 spaces: <title>, <ns>, <id>, <revision>, </revision>
		// 6 spaces: <id>, <parentid>, <timestamp>, <contributor>, </contributor>, <comment>, <minor />, <model>, <format>, <text>, <sha1>
		// 8 spaces: <username>, <id> inside <contributor>
		uint8_t targetIndent = 6u;
		if (ph == XmlSchemaPhase::AFTER_PAGE || ph == XmlSchemaPhase::AFTER_TITLE ||
		    ph == XmlSchemaPhase::AFTER_NS   || ph == XmlSchemaPhase::AFTER_ID) {
			targetIndent = 4u;
		} else if (markupStack_.top() == MarkupNode::XML_CONTRIB) {
			targetIndent = 8u;
		} else if (ph == XmlSchemaPhase::AFTER_SHA1 && markupStack_.top() == MarkupNode::XML_PAGE) {
			targetIndent = 2u;
		}

		if (snap.lineOffset < targetIndent) {
			byteWeights_[' '] += 44u;
		} else if (snap.lineOffset == targetIndent) {
			byteWeights_['<'] += 48u;
		}
	}
}
}

///

inline void DiscourseGrammarPlugin::buildWikiTemplateAndLinkPriors(const ContextSnapshot& snap) noexcept {
std::string_view cur(reinterpret_cast<const char*>(curMarkupTok_.data()), curMarkupLen_);
auto matchesPrefix = [&](std::string_view cand) noexcept -> bool {
return cand.size() > cur.size() &&
(cur.empty() || std::memcmp(cand.data(), cur.data(), cur.size()) == 0);
};
// 0. Line-start Magic Words & Redirects (__NOTOC__, #REDIRECT [[)
if (markupTrigger_ == '_' || markupTrigger_ == '#') {
struct MagicPrior { std::string_view tok; uint8_t w; };
static constexpr std::array<MagicPrior, 8> MAGIC = {{
{ "_NOTOC__", 20 },
{ "_TOC__", 16 },
{ "_FORCETOC__", 14 },
{ "_NOEDITSECTION__", 14 },
{ "_DISAMBIG__", 16 },
{ "REDIRECT [[", 26 },
{ "redirect [[", 18 },
{ "REDIRECT[[", 14 }
}};
for (const auto& item : MAGIC) {
if (matchesPrefix(item.tok)) {
addCompletionWeight(item.tok, cur.size(), item.w);
}
}
return;
}
// 1. Inside {{... template, Infobox header, or {| WikiTable
if (markupTrigger_ == '{') {
struct TplPrior { std::string_view tpl; uint8_t w; };
static constexpr std::array<TplPrior, 48> TEMPLATES = {{
{ "{cite web|", 24 },
{ "{cite book|", 20 },
{ "{cite journal|", 18 },
{ "{cite news|", 18 },
{ "{cite encyclopedia|", 14 },
{ "{citation|", 14 },
{ "{sfn|", 14 },
{ "{harvnb|", 12 },
{ "{Infobox ", 24 },
{ "{reflist}}", 22 },
{ "{Reflist}}", 14 },
{ "{coord|", 18 },
{ "{DEFAULTSORT:", 22 },
{ "{Convert|", 16 },
{ "{convert|", 16 },
{ "{lang-", 16 },
{ "{IPA-", 16 },
{ "{IPA-en|", 16 },
{ "{IPAc-en|", 16 },
{ "{IPA|", 14 },
{ "{Birth date and age|", 16 },
{ "{Death date and age|", 14 },
{ "{birth date and age|", 14 },
{ "{start date|", 12 },
{ "{end date|", 12 },
{ "{Main|", 16 },
{ "{main|", 14 },
{ "{See also|", 14 },
{ "{Further|", 12 },
{ "{About|", 14 },
{ "{about|", 14 },
{ "{Other uses|", 12 },
{ "{Redirect|", 12 },
{ "{Distinguish|", 12 },
{ "{citation needed|", 16 },
{ "{cn|", 12 },
{ "{fact|", 12 },
{ "{dead link|", 12 },
{ "{unreferenced|", 12 },
{ "{refimprove|", 12 },
{ "{disambiguation}}", 16 },
{ "{flag|", 16 },
{ "{flagicon|", 16 },
{ "{flagcountry|", 14 },
{ "{USA}}", 14 },
{ "{UK}}", 14 },
{ "{commons category|", 14 },
{ "| class=\"wikitable\"", 20 }
}};
for (const auto& item : TEMPLATES) {
if (matchesPrefix(item.tpl)) {
addCompletionWeight(item.tpl, cur.size(), item.w);
}
}
return;
}
// 2. Inside [[... WikiLink or namespace
if (markupTrigger_ == '[') {
struct LinkPrior { std::string_view lnk; uint8_t w; };
static constexpr std::array<LinkPrior, 10> LINKS = {{
{ "[Category:", 24 },
{ "[File:", 18 },
{ "[Image:", 16 },
{ "[Wikipedia:", 14 },
{ "[wikt:", 12 },
{ "[Category:Living people]]", 20 },
{ "[Category:Articles ", 16 },
{ "[Category:People from ", 14 },
{ "[Category:19", 14 },
{ "[Category:20", 14 }
}};
for (const auto& item : LINKS) {
if (matchesPrefix(item.lnk)) {
addCompletionWeight(item.lnk, cur.size(), item.w);
}
}
if (cur.size() >= 3u) {
byteWeights_[']'] += 10u;
byteWeights_['|'] += 8u;
}
return;
}
// 3. Inside template/Infobox parameter key or WikiTable row after '|'
if (markupTrigger_ == '|' && (snap.inWikiMarkup || snap.inInfobox || snap.bracketDepth > 0 || snap.lineOffset <= 2u)) {
struct KeyPrior { std::string_view key; uint8_t w; };
static constexpr std::array<KeyPrior, 42> KEYS = {{
{ " title = ", 22 },
{ " url = ", 22 },
{ " date = ", 20 },
{ " accessdate = ", 20 },
{ " access-date = ", 18 },
{ " publisher = ", 18 },
{ " author = ", 18 },
{ " last = ", 18 },
{ " first = ", 18 },
{ " year = ", 16 },
{ " pages = ", 16 },
{ " page = ", 14 },
{ " work = ", 16 },
{ " website = ", 16 },
{ " journal = ", 14 },
{ " volume = ", 14 },
{ " issue = ", 14 },
{ " isbn = ", 14 },
{ " archive-url = ", 14 },
{ " archive-date = ", 14 },
{ " birth_date = ", 18 },
{ " birth_place = ", 18 },
{ " death_date = ", 16 },
{ " death_place = ", 16 },
{ " birth_name = ", 14 },
{ " nationality = ", 14 },
{ " occupation = ", 16 },
{ " years_active = ", 14 },
{ " known_for = ", 14 },
{ " spouse = ", 14 },
{ " children = ", 14 },
{ " alma_mater = ", 14 },
{ " name = ", 18 },
{ " image = ", 18 },
{ " caption = ", 16 },
{ " location = ", 14 },
{ " country = ", 16 },
{ " population_total = ", 14 },
{ " area_total_km2 = ", 14 },
{ " coordinates = ", 14 },
{ " genre = ", 14 },
{ " label = ", 14 }
}};
for (const auto& item : KEYS) {
if (matchesPrefix(item.key)) {
uint32_t bonus = item.w;
if (snap.inInfobox && item.key.find('_') != std::string_view::npos) {
bonus += 10u;
}
addCompletionWeight(item.key, cur.size(), bonus);
}
}
if (cur.empty() && snap.lineOffset <= 2u) {
byteWeights_['-'] += 18u; // |- table row
byteWeights_['}'] += 18u; // |} table end
byteWeights_['+'] += 10u; // |+ table caption
}
return;
}
// 4. Inside == Section Header ==
if (markupTrigger_ == '=') {
struct SecPrior { std::string_view sec; uint8_t w; };
static constexpr std::array<SecPrior, 20> SECTIONS = {{
{ "= References ==", 24 },
{ "= External links ==", 24 },
{ "= See also ==", 22 },
{ "= History ==", 20 },
{ "= Geography ==", 18 },
{ "= Demographics ==", 18 },
{ "= Biography ==", 18 },
{ "= Early life ==", 18 },
{ "= Career ==", 18 },
{ "= Personal life ==", 16 },
{ "= Discography ==", 16 },
{ "= Filmography ==", 16 },
{ "= Bibliography ==", 14 },
{ "= Further reading ==", 16 },
{ "= Notes ==", 16 },
{ "= Awards ==", 14 },
{ "= Politics ==", 14 },
{ "= Economy ==", 14 },
{ "= Culture ==", 14 },
{ "= Education ==", 14 }
}};
for (const auto& item : SECTIONS) {
if (matchesPrefix(item.sec)) {
addCompletionWeight(item.sec, cur.size(), item.w);
}
}
}
}





///
inline void DiscourseGrammarPlugin::buildUtf8ContinuationPriors(const ContextSnapshot& snap) noexcept {
if (snap.utf8Remaining == 0 && markupStack_.utf8Rem() == 0) return;
const uint8_t lead = markupStack_.utf8Lead();
// Valid UTF-8 continuation bytes are strictly 0x80..0xBF
for (uint32_t b = 0x80u; 0xBFu >= b; ++b) {
byteWeights_[b] += 2u;
}
if (lead == 0xC3u) {
// Latin-1 Supplement diacritics (é, ü, ö, ä, ñ, ç, á, í, ó, ú)
for (uint32_t b = 0x80u; 0xBFu >= b; ++b) byteWeights_[b] += 6u;
byteWeights_[0xA9u] += 14u; // é
byteWeights_[0xBCu] += 10u; // ü
byteWeights_[0xB6u] += 10u; // ö
byteWeights_[0xA4u] += 10u; // ä
byteWeights_[0xA1u] += 10u; // á
byteWeights_[0xADu] += 10u; // í
byteWeights_[0xB3u] += 10u; // ó
byteWeights_[0xB1u] += 8u;  // ñ
} else if (lead == 0xC9u || lead == 0xCAu) {
// IPA Extensions (ə, ɛ, ɪ, ʃ, ʊ, ʌ, ˈ, ˌ, ː)
for (uint32_t b = 0x80u; 0xBFu >= b; ++b) byteWeights_[b] += 8u;
if (lead == 0xC9u) {
byteWeights_[0x99u] += 18u; // ə
byteWeights_[0xAAu] += 14u; // ɪ
byteWeights_[0x9Bu] += 12u; // ɛ
} else {
byteWeights_[0x88u] += 16u; // ˈ
byteWeights_[0x90u] += 14u; // ː
byteWeights_[0x83u] += 12u; // ʃ
}
} else if (lead == 0xE2u) {
// General Punctuation (en-dash 0xE2 0x80 0x93, em-dash 0x94, curly quotes 0x98..0x9D)
if (prevByte_ == 0xE2u) {
byteWeights_[0x80u] += 36u;
byteWeights_[0x82u] += 10u; // Currency symbols (€)
} else if (prevByte_ == 0x80u) {
byteWeights_[0x93u] += 22u; // –
byteWeights_[0x94u] += 18u; // —
byteWeights_[0x99u] += 20u; // ’
byteWeights_[0x9Cu] += 16u; // “
byteWeights_[0x9Du] += 16u; // ”
}
}
}
// ============================================================================
// BLOCK 10 OF 10: WIKIXMLSTRUCT STATE MACHINE & NAMESPACE CLOSURE
// ============================================================================

///

inline void DiscourseGrammarPlugin::commitClosedXmlTag() noexcept {
std::string_view tag(reinterpret_cast<const char*>(curMarkupTok_.data()), curMarkupLen_);
uint16_t h = 0;
for (size_t i = 0; tag.size() > i; ++i) {
h = static_cast<uint16_t>((h * 131u) ^ static_cast<uint8_t>(tag[i]));
}
lastClosedTagHash_ = h;
if (tag.rfind("page>", 0) == 0) {
markupStack_.push(MarkupNode::XML_PAGE);
markupStack_.setSchemaPhase(XmlSchemaPhase::AFTER_PAGE);
} else if (tag.rfind("/page>", 0) == 0) {
markupStack_.popTo(MarkupNode::XML_PAGE);
markupStack_.setSchemaPhase(XmlSchemaPhase::NONE);
} else if (tag.rfind("/title>", 0) == 0) {
markupStack_.setSchemaPhase(XmlSchemaPhase::AFTER_TITLE);
} else if (tag.rfind("/ns>", 0) == 0) {
markupStack_.setSchemaPhase(XmlSchemaPhase::AFTER_NS);
} else if (tag.rfind("/id>", 0) == 0) {
if (markupStack_.top() == MarkupNode::XML_CONTRIB) {
markupStack_.setSchemaPhase(XmlSchemaPhase::AFTER_TS);
} else if (markupStack_.top() == MarkupNode::XML_REV) {
markupStack_.setSchemaPhase(XmlSchemaPhase::AFTER_REV);
} else if (markupStack_.top() == MarkupNode::XML_PAGE) {
markupStack_.setSchemaPhase(XmlSchemaPhase::AFTER_ID);
}
} else if (tag.rfind("revision>", 0) == 0) {
markupStack_.push(MarkupNode::XML_REV);
markupStack_.setSchemaPhase(XmlSchemaPhase::AFTER_REV);
} else if (tag.rfind("/revision>", 0) == 0) {
markupStack_.popTo(MarkupNode::XML_REV);
markupStack_.setSchemaPhase(XmlSchemaPhase::AFTER_SHA1);
} else if (tag.rfind("/timestamp>", 0) == 0) {
markupStack_.setSchemaPhase(XmlSchemaPhase::AFTER_TS);
} else if (tag.rfind("contributor>", 0) == 0) {
markupStack_.push(MarkupNode::XML_CONTRIB);
} else if (tag.rfind("/contributor>", 0) == 0) {
markupStack_.popTo(MarkupNode::XML_CONTRIB);
markupStack_.setSchemaPhase(XmlSchemaPhase::AFTER_CONTR);
} else if (tag.rfind("/model>", 0) == 0 || tag.rfind("/format>", 0) == 0 ||
           tag.rfind("/comment>", 0) == 0 || tag.rfind("minor", 0) == 0) {
markupStack_.setSchemaPhase(XmlSchemaPhase::AFTER_CONTR);
} else if (tag.rfind("text", 0) == 0) {
markupStack_.push(MarkupNode::XML_TEXT);
markupStack_.setSchemaPhase(XmlSchemaPhase::NONE);
} else if (tag.rfind("/text>", 0) == 0) {
markupStack_.popTo(MarkupNode::XML_TEXT);
markupStack_.setSchemaPhase(XmlSchemaPhase::AFTER_TEXT);
} else if (tag.rfind("/sha1>", 0) == 0) {
markupStack_.setSchemaPhase(XmlSchemaPhase::AFTER_SHA1);

///

} else if (tag.rfind("ref", 0) == 0 && (tag.size() < 2 || tag[tag.size() - 2] != '/')) {
markupStack_.push(MarkupNode::XML_REF);
} else if (tag.rfind("/ref>", 0) == 0) {
markupStack_.popTo(MarkupNode::XML_REF);
} else if (tag.rfind("math", 0) == 0) {
markupStack_.push(MarkupNode::HTML_MATH);
} else if (tag.rfind("/math>", 0) == 0) {
markupStack_.popTo(MarkupNode::HTML_MATH);
} else if (tag.rfind("table", 0) == 0) {
markupStack_.push(MarkupNode::HTML_TABLE);
} else if (tag.rfind("/table>", 0) == 0) {
markupStack_.popTo(MarkupNode::HTML_TABLE);
}
}



////
//


inline void DiscourseGrammarPlugin::advanceMarkupState(uint8_t c, const ContextSnapshot& snap) noexcept {
(void)snap;
// 1. UTF-8 multi-byte sequence tracking
if (markupStack_.utf8Rem() > 0) {
if ((c & 0xC0u) == 0x80u) {
markupStack_.stepUtf8();
} else {
markupStack_.clearUtf8();
}
} else if (c >= 0xC2u && 0xF4u >= c) {
uint8_t rem = (0xE0u > c) ? 1u : ((0xF0u > c) ? 2u : 3u);
markupStack_.beginUtf8(c, rem);
}
if (c == '"') {
markupStack_.toggleQuote();
} else if (c == '\n') {
markupStack_.clearQuote();
}
// 2. Active markup token accumulation & structural frame transitions
if (markupTrigger_ == '<') {
if (MAX_MARKUP_TOK > curMarkupLen_) {
curMarkupTok_[curMarkupLen_++] = c;
}
if (c == '>') {
markupStack_.popTo(MarkupNode::XML_OPEN_TAG);
commitClosedXmlTag();
curMarkupLen_  = 0;
markupTrigger_ = 0;
} else if (c == '\n' || curMarkupLen_ >= MAX_MARKUP_TOK) {
markupStack_.popTo(MarkupNode::XML_OPEN_TAG);
curMarkupLen_  = 0;
markupTrigger_ = 0;
}
return;
}
if (markupTrigger_ == '&') {
if (MAX_MARKUP_TOK > curMarkupLen_) {
curMarkupTok_[curMarkupLen_++] = c;
}
if (c == ';' || c == ' ' || c == '\n' || c == '<' || curMarkupLen_ >= 16u) {
markupStack_.popTo(MarkupNode::XML_ENTITY);
curMarkupLen_  = 0;
markupTrigger_ = 0;
}
return;
}
if (markupTrigger_ == '{') {
if (MAX_MARKUP_TOK > curMarkupLen_) {
curMarkupTok_[curMarkupLen_++] = c;
}
if (c == '|' || c == '}' || c == '\n' || curMarkupLen_ >= 24u) {
if (curMarkupLen_ >= 8u && std::memcmp(curMarkupTok_.data(), "{Infobox", 8) == 0) {
markupStack_.push(MarkupNode::WIKI_INFOBOX);
} else {
markupStack_.push(MarkupNode::WIKI_TEMPLATE);
}
uint16_t h = 0;
for (size_t i = 0; curMarkupLen_ > i; ++i) {
h = static_cast<uint16_t>((h * 131u) ^ curMarkupTok_[i]);
}
articleTplHash_ = h;
curMarkupLen_   = 0;
markupTrigger_  = (c == '|') ? '|' : 0;
}
return;
}
if (markupTrigger_ == '[') {
if (MAX_MARKUP_TOK > curMarkupLen_) {
curMarkupTok_[curMarkupLen_++] = c;
}
if (c == '|' || c == ']' || c == '\n' || curMarkupLen_ >= 24u) {
markupStack_.push((c == '|') ? MarkupNode::WIKI_LINK_DSP : MarkupNode::WIKI_LINK);
curMarkupLen_  = 0;
markupTrigger_ = 0;
}
return;
}
if (markupTrigger_ == '|') {
if (MAX_MARKUP_TOK > curMarkupLen_) {
curMarkupTok_[curMarkupLen_++] = c;
}
if (c == '=' || c == '|' || c == '}' || c == '\n' || curMarkupLen_ >= 20u) {
curMarkupLen_  = 0;
markupTrigger_ = (c == '|') ? '|' : 0;
}
return;
}

///


if (markupTrigger_ == '=' || markupTrigger_ == '_' || markupTrigger_ == '#') {
if (MAX_MARKUP_TOK > curMarkupLen_) {
curMarkupTok_[curMarkupLen_++] = c;
}
if (c == '\n' || c == '[' || curMarkupLen_ >= 22u) {
if (markupTrigger_ == '=') {
markupStack_.popTo(MarkupNode::WIKI_HEADING);
}
curMarkupLen_  = 0;
markupTrigger_ = 0;
}
return;
}
// 3. Detect new markup trigger characters & closing brackets
if (c == '<') {
markupTrigger_ = '<';
curMarkupLen_  = 0;
markupStack_.push(MarkupNode::XML_OPEN_TAG);
} else if (c == '&') {
markupTrigger_ = '&';
curMarkupLen_  = 0;
markupStack_.push(MarkupNode::XML_ENTITY);
} else if (c == '{' && prevByte_ == '{') {
markupTrigger_ = '{';
curMarkupLen_  = 0;
} else if (c == '[' && prevByte_ == '[') {
markupTrigger_ = '[';
curMarkupLen_  = 0;
} else if (c == '|') {
if (prevByte_ == '{') {
markupStack_.push(MarkupNode::HTML_TABLE);
}
markupTrigger_ = '|';
curMarkupLen_  = 0;
} else if (c == '}' && prevByte_ == '|') {
markupStack_.popTo(MarkupNode::HTML_TABLE);
} else if (c == '_' && prevByte_ == '_' && snap.lineOffset <= 3u) {
markupTrigger_ = '_';
curMarkupLen_  = 0;
} else if (c == '#' && snap.lineOffset <= 1u) {
markupTrigger_ = '#';
curMarkupLen_  = 0;
} else if (c == '=' && prevByte_ == '=' && snap.lineOffset <= 3u) {



	
	
///	
markupTrigger_ = '=';
curMarkupLen_  = 0;
markupStack_.push(MarkupNode::WIKI_HEADING);
} else if (c == '}' && prevByte_ == '}') {
if (markupStack_.top() == MarkupNode::WIKI_INFOBOX) {
markupStack_.popTo(MarkupNode::WIKI_INFOBOX);
} else {
markupStack_.popTo(MarkupNode::WIKI_TEMPLATE);
}
} else if (c == ']' && prevByte_ == ']') {
if (markupStack_.top() == MarkupNode::WIKI_LINK_DSP) {
markupStack_.popTo(MarkupNode::WIKI_LINK_DSP);
} else {
markupStack_.popTo(MarkupNode::WIKI_LINK);
}
}
}
} // namespace v9plus