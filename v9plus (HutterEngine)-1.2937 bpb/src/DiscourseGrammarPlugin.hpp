// ============================================================================
// BLOCK 1 OF 8: HEADER, INCLUDES & SYNTACTIC TREE CONSTITUENT ENUMS
// DiscourseGrammarPlugin.hpp (E25_ColStruct Prose Sub-Class + PhraseTreeStack)
// ============================================================================
#pragma once

#include "CoreTypes.hpp"
#include "BitHistoryTable.hpp"
#include "ByteBitHeap.hpp"
#include "ParserFSM.hpp"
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

struct TreeNodeEntry {
	PhraseNode type     = PhraseNode::NONE;
	bool       isPlural = false; // Propagated from Head Noun for Subject-Verb agreement
	bool       isProper = false; // Proper Noun Phrase flag
	uint8_t    depth    = 0;     // Embedding depth (0 = root, 1 = embedded PP/CP, etc.)
};
// ============================================================================
// BLOCK 2 OF 8: SHIFT-REDUCE PHRASE-STRUCTURE TREE STACK (X-BAR / CFG)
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
				return; // Absorbed inside open NP_INC ("the [early] ...")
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
// ============================================================================
// BLOCK 3 OF 8: PHRASETREESTACK X-BAR / CFG REDUCTION ENGINE
// ============================================================================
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

			// Rule 1: NP_INC + NP -> NP ("the" + "early morning" -> unified NP)
			if (left.type == PhraseNode::NP_INC && right.type == PhraseNode::NP) {
				left.type     = PhraseNode::NP;
				left.isPlural = right.isPlural;
				left.isProper = left.isProper || right.isProper;
				--top_;
				changed = true;
				continue;
			}

			// Rule 2: PP_INC + NP -> PP ("at" + "early morning" -> unified PP)
			if (left.type == PhraseNode::PP_INC && right.type == PhraseNode::NP) {
				left.type     = PhraseNode::PP;
				left.isPlural = false;
				--top_;
				changed = true;
				continue;
			}

			// Rule 3: NP + PP -> NP (Post-nominal PP attachment; preserves Head NP number!)
			if (left.type == PhraseNode::NP && right.type == PhraseNode::PP) {
				--top_;
				changed = true;
				continue;
			}

			// Rule 4: VP_AUX + VP_AUX -> VP_AUX ("will" + "have to be" -> single Aux chain)
			if (left.type == PhraseNode::VP_AUX && right.type == PhraseNode::VP_AUX) {
				--top_;
				changed = true;
				continue;
			}

			// Rule 5: VP_AUX + VP -> VP / VP_PAS ("is being" + "worked" -> VP_PAS)
			if (left.type == PhraseNode::VP_AUX && right.type == PhraseNode::VP) {
				left.type  = inPassive_ ? PhraseNode::VP_PAS : PhraseNode::VP;
				--top_;
				changed = true;
				continue;
			}

			// Rule 6: VP / VP_PAS + NP -> VP (Transitive verb + direct object)
			if ((left.type == PhraseNode::VP || left.type == PhraseNode::VP_PAS) &&
			    right.type == PhraseNode::NP) {
				--top_;
				changed = true;
				continue;
			}

			// Rule 7: VP / VP_PAS + PP -> VP (Verb + adjunct PP, e.g. "worked on [by me]")
			if ((left.type == PhraseNode::VP || left.type == PhraseNode::VP_PAS) &&
			    right.type == PhraseNode::PP) {
				left.type  = PhraseNode::VP;
				inPassive_ = false;
				--top_;
				changed = true;
				continue;
			}

			// Rule 8: Coordination (XP + CONJ_P + XP -> XP, e.g. "write and share")
			if (top_ >= 3 && stack_[top_ - 2].type == PhraseNode::CONJ_P) {
				TreeNodeEntry& firstXP = stack_[top_ - 3];
				if (firstXP.type == right.type) {
					if (firstXP.type == PhraseNode::NP) {
						firstXP.isPlural = true; // Coordinated NPs ("A and B") are plural
					}
					top_ -= 2;
					changed = true;
					continue;
				}
			}

			// Rule 9: Matrix Subject NP + VP -> S (locks true head-noun agreement!)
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
// BLOCK 4 OF 8: DISCOURSEGRAMMARPLUGIN CLASS DECLARATION & STATE MEMBERS
// ============================================================================
class DiscourseGrammarPlugin {
public:
	static constexpr size_t   MAX_PAGE_ENTITIES = 64;
	static constexpr size_t   MAX_NAME_LEN      = 24;
	static constexpr size_t   CLUSTER_BUCKETS   = 65536;
	static constexpr uint32_t CLUSTER_MASK      = CLUSTER_BUCKETS - 1;

	enum CorrelativeFrame : uint8_t {
		CF_NONE    = 0,
		CF_BETWEEN = 1, // expects "and"
		CF_FROM    = 2, // expects "to" / "until"
		CF_BOTH    = 3, // expects "and"
		CF_EITHER  = 4, // expects "or"
		CF_NEITHER = 5, // expects "nor"
		CF_SUCH_AS = 6, // expects "as"
		CF_KNOWN   = 7  // expects "as" / "for"
	};

	enum PronounDominance : uint8_t {
		PD_NONE = 0,
		PD_HE   = 1, // Male biography
		PD_SHE  = 2, // Female biography
		PD_IT   = 3, // Organization / place / object
		PD_THEY = 4  // Group / plural subject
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

private:
	struct PageEntity {
		uint8_t len   = 0;
		uint8_t count = 0;
		std::array<uint8_t, MAX_NAME_LEN> name{};
	};

	BitHistoryTable      mDiscourseHist_;
	std::vector<uint8_t> wordToCluster_;
	PhraseTreeStack      treeStack_{};

	// Article-level state (reset on every <page>)
	std::array<PageEntity, MAX_PAGE_ENTITIES> entities_{};
	size_t           entityCount_   = 0;
	std::array<uint16_t, 5> pronounCounts_{}; // NONE, HE, SHE, IT, THEY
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

	std::array<uint32_t, 256> byteWeights_{};
	ByteBitHeap               heap_{};
	uint64_t                  totalWeight_ = 0;
	bool                      hasSignal_   = false;

	void resetArticleState() noexcept;
	void addWordWeight(std::string_view w, uint32_t weight) noexcept;
	void buildTreeOnsetPriors(const ContextSnapshot& snap) noexcept;
	void buildOnsetPriors(const ContextSnapshot& snap) noexcept;
	void buildMidWordEntityCompletions(const ContextSnapshot& snap) noexcept;
	void registerEntitySurname() noexcept;
	void onWordCompleted(const ContextSnapshot& snap) noexcept;
};
// ============================================================================
// BLOCK 5 OF 8: LIFECYCLE HOOKS (RESET, PREPAREBYTE, PREDICTBIT, UPDATEBIT)
// ============================================================================
inline void DiscourseGrammarPlugin::reset() noexcept {
	mDiscourseHist_.reset();
	std::fill(wordToCluster_.begin(), wordToCluster_.end(), 0);
	resetArticleState();
	prevTopicHash_ = 0;
	prevCluster_   = 0;
	curWord_.fill(0);
	curWordLen_   = 0;
	inSectionHdr_ = false;
	secHdrHash_   = 0;
	byteWeights_.fill(0);
	heap_.clear();
	totalWeight_  = 0;
	hasSignal_    = false;
}

inline void DiscourseGrammarPlugin::prepareByte(const ContextSnapshot& snap) noexcept {
	byteWeights_.fill(0);
	totalWeight_ = 0;
	hasSignal_   = false;

	if (snap.inEscapeSeq || snap.inXmlTag || snap.inWikiMarkup ||
	        snap.activeBucket == Bucket::NUM_STRUCT_UTF8) {
		heap_.clear();
		return;
	}

	if (snap.atWordStart && !snap.atDelimiter) {
		buildTreeOnsetPriors(snap);
		buildOnsetPriors(snap);
	} else if (curWordLen_ > 0) {
		buildMidWordEntityCompletions(snap);
	}

	uint64_t tot = 0;
	for (uint32_t w : byteWeights_) tot += w;
	if (tot > 0) {
		heap_.buildFromWeights(byteWeights_);
		totalWeight_ = tot;
		hasSignal_   = true;
	} else {
		heap_.clear();
	}
}

inline uint16_t DiscourseGrammarPlugin::predictBit(const ContextSnapshot& snap) noexcept {
	if (!hasSignal_ || snap.inEscapeSeq || snap.inXmlTag ||
	        snap.activeBucket == Bucket::NUM_STRUCT_UTF8) {
		return PROB_HALF;
	}

	const uint16_t rawP = heap_.predictBit(snap.bitIdx, snap.partialByte);
	const uint32_t conf = static_cast<uint32_t>(std::min<uint64_t>(totalWeight_ * 2ull, 56ull));
	const uint16_t priorP = clampProb(static_cast<int32_t>(
	                                      ((64u - conf) * PROB_HALF + conf * rawP + 32u) >> 6));

	const uint32_t tSig = treeStack_.treeSignature();
	const uint64_t ctx  = hashCombine(0xD15C0u,
	                                  (static_cast<uint64_t>(tSig)                    << 40) |
	                                  (static_cast<uint64_t>(sectionHash_ & 0xFFFFu)  << 24) |
	                                  (static_cast<uint64_t>(corrFrame_)              << 21) |
	                                  (static_cast<uint64_t>(domPronoun_)             << 18) |
	                                  (static_cast<uint64_t>(prevCluster_)            << 10) |
	                                  (static_cast<uint64_t>(snap.bitIdx)             << 7)  |
	                                  (snap.partialByte >> 1));

	const uint16_t histP = mDiscourseHist_.predict(ctx, priorP);
	const uint32_t blended = (static_cast<uint32_t>(priorP) * 3u + static_cast<uint32_t>(histP) + 2u) >> 2;
	return clampProb(static_cast<int32_t>(blended));
}

inline void DiscourseGrammarPlugin::updateBit(int bit, const ContextSnapshot& snap) noexcept {
	if (hasSignal_ && !snap.inEscapeSeq && !snap.inXmlTag &&
	        snap.activeBucket != Bucket::NUM_STRUCT_UTF8) {
		mDiscourseHist_.update(bit, 4);
	}
}
// ============================================================================
// BLOCK 6 OF 8: END-OF-BYTE SYNCHRONIZATION & ARTICLE STATE RESET
// ============================================================================
inline void DiscourseGrammarPlugin::resetArticleState() noexcept {
	entities_.fill(PageEntity{});
	entityCount_ = 0;
	pronounCounts_.fill(0);
	domPronoun_  = PD_NONE;
	sectionHash_ = 0;
	corrFrame_   = CF_NONE;
	corrAge_     = 0;
	prevCapWord_ = false;
	treeStack_.reset();
}

inline void DiscourseGrammarPlugin::advanceByte(uint8_t c, const ContextSnapshot& snap) noexcept {
	// Detect new <page> boundary via pageTopicHash reset
	if (snap.pageTopicHash == 0 && prevTopicHash_ != 0) {
		resetArticleState();
	}
	prevTopicHash_ = snap.pageTopicHash;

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

	// Accumulate word characters
	if (isAsciiAlpha(c) || (c == '\'' && curWordLen_ > 0)) {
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
}
// ============================================================================
// BLOCK 7 OF 8: SYNTACTIC TREE & DISCOURSE WORD-ONSET PRIORS (B0_SENTENCE_GRAM)
// ============================================================================
inline void DiscourseGrammarPlugin::addWordWeight(std::string_view w, uint32_t weight) noexcept {
	if (!w.empty()) {
		byteWeights_[static_cast<uint8_t>(w[0])] += weight;
	}
}

inline void DiscourseGrammarPlugin::buildTreeOnsetPriors(const ContextSnapshot& snap) noexcept {
	const PhraseNode top   = treeStack_.topNode();
	const PhraseNode coord = treeStack_.coordinatedTarget();

	// 1. Coordinated Constituent Symmetry (XP + CONJ_P + [XP], e.g. "to write and [share]")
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
			// Coordinated verb phrase expects another verb (lower-case onset)
			for (uint8_t ch = 'a'; 'z' >= ch; ++ch) {
				byteWeights_[ch] += 3u;
			}
		}
		return;
	}

	// 2. Active Phrase-Node Expectations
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
		// Incomplete Prepositional Phrase ("in [the/a/Entity]") -> expects NP onset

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
		// Incomplete Noun Phrase ("the [noun/adj]") -> suppresses verb/prep onsets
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
		// Auxiliary chain ("was [born/a/the]", "will [be/have]")
		addWordWeight("a",    10u);
		addWordWeight("the",  10u);
		addWordWeight("born", 10u);
		addWordWeight("be",   8u);
		addWordWeight("been", 8u);
		addWordWeight("not",  8u);
		break;

	case PhraseNode::VP_PAS:
		// Passive VP ("was defeated [by]", "is located [in]")
		addWordWeight("by", 20u);
		addWordWeight("in", 14u);
		addWordWeight("to", 8u);
		addWordWeight("on", 6u);
		break;

	case PhraseNode::NP:
		// Complete Subject NP at depth 1 -> expects finite Verb or Preposition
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
	// 1. Correlative frame expectation ("between X [and]", "from 1990 [to]")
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

	// 2. Dominant article pronoun priming at sentence/clause start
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

	// 3. Article-registered entity surnames (after "First Last" introduction)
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
// BLOCK 8 OF 8: MID-WORD ENTITY COMPLETION & WORD-BOUNDARY TREE UPDATE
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

inline void DiscourseGrammarPlugin::onWordCompleted(const ContextSnapshot& snap) noexcept {
	std::array<char, MAX_NAME_LEN> lc{};
	const size_t n = std::min<size_t>(curWordLen_, MAX_NAME_LEN);
	for (size_t i = 0; n > i; ++i) {
		lc[i] = static_cast<char>(toAsciiLower(curWord_[i]));
	}
	std::string_view w(lc.data(), n);

// 1. Shift & reduce completed word onto the X-Bar / CFG PhraseTreeStack
	const PosTag completedPos = snap.prevPos;
	treeStack_.pushWord(completedPos, snap.wordShape, snap.inProperNounPhrase);

	// 2. Update correlative frame triggers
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

	// 3. Update article pronoun dominance (he/she/it/they)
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

	// 4. Register multi-word proper name surnames ("FirstName [LastName]")
	const bool isCap = isAsciiUpper(curWord_[0]);
	if (isCap && prevCapWord_ && !snap.sentenceStart) {
		registerEntitySurname();
	}
	prevCapWord_ = isCap;

	// 5. Update online distributional semantic cluster from syntactic context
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

} // namespace v9plus
