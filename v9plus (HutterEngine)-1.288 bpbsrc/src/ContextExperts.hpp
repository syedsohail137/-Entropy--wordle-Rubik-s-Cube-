// ============================================================================
// BLOCK 1 OF 6: HEADER & CONTEXTEXPERTS CLASS DECLARATION (v9: E00..E23)
// ============================================================================
#pragma once

#include "CoreTypes.hpp"
#include "BitHistoryTable.hpp"
#include "ParserFSM.hpp"
#include <array>
#include <cstdint>

namespace v9plus {

class ContextExperts {
public:
	explicit ContextExperts(const SquadTuningKnobs& knobs = SquadTuningKnobs{})
		: knobs_(knobs),
		  // Team A: Dense Byte Orders 0..9 + Case-Normalized Skip-Gram
		  m0_(12),
		  m1_(16),
		  m2_(20),
		  m3_(22),
		  m4_(22),
		  m5_(22),
		  m6_(22),
		  m7_(21),
		  m8_(21),
		  m9_(20),
		  mGap13_(20), // Bytes [b1, b3] + bucketTag
		  mGap14_(20), // Bytes [b1, b4] + bucketTag
		  mGap25_(20), // Case-normalized lower(b1..b5) + bucketTag
		  // Team B: 32-Bit 4-Byte Indirect & Cross-Word Chains
		  mIndir1_(21),
		  mIndir2_(21),
		  // Team C: Phase-Synced Clause-, Agreement- & Proper-Noun Syntactic Expectations (E15..E19)
		  mWord1Prefix_(22),
		  mWord2Bigram_(22),
		  mPosTag_(21),
		  mWordShape_(19),
		  mSyntaxFSM_(20),
		  // Team D: Lexical, Morphology & 3-Bit Sonority Phonotactics (E20..E23)
		  mBuckwStem1_(21),
		  mBuckwStem2_(21),
		  mMorphAffix_(20),
		  mPhonotactic_(20)
	{
		reset();
	}

	void reset() noexcept;
	void prepareByte(const ContextSnapshot& snap) noexcept;
	void predictAll(ExpertProbArray& probs, const ContextSnapshot& snap) noexcept;
	void updateAll(int bit, const ContextSnapshot& snap) noexcept;
	void advanceByte(uint8_t completedByte, const ContextSnapshot& snap) noexcept;

private:
	SquadTuningKnobs knobs_{};

	// Team A tables (E00..E12)
	BitHistoryTable m0_, m1_, m2_, m3_, m4_, m5_, m6_, m7_, m8_, m9_;
	BitHistoryTable mGap13_, mGap14_, mGap25_;

	// Team B tables (E13..E14: 32-bit 4-byte follower histories)
	BitHistoryTable mIndir1_, mIndir2_;
	std::array<uint32_t, 65536> indirTbl1_{};
	std::array<uint32_t, 65536> indirTbl2_{};

	// Team C tables (E15..E19)
	BitHistoryTable mWord1Prefix_, mWord2Bigram_, mPosTag_, mWordShape_, mSyntaxFSM_;

	// Team D tables (E20..E23)
	BitHistoryTable mBuckwStem1_, mBuckwStem2_, mMorphAffix_, mPhonotactic_;

	// Rolling 16-byte history & pre-computed Tier-0 context hashes
	std::array<uint8_t, 16>  hist_{};
	std::array<uint64_t, 24> baseCtx_{};
	uint64_t lastActiveMask_ = ALL_EXPERTS_MASK;
	uint16_t sonorityMask_   = 0; // Rolling 5-char x 3-bit sonority class mask (15 bits)

	static uint8_t classifySonority(uint8_t c) noexcept;

	void predictTeamA(ExpertProbArray& probs, uint32_t bitSalt, uint64_t mask) noexcept;
	void predictTeamB(ExpertProbArray& probs, uint32_t bitSalt, uint64_t mask) noexcept;
	void predictTeamC(ExpertProbArray& probs, uint32_t bitSalt, uint64_t mask) noexcept;
	void predictTeamD(ExpertProbArray& probs, uint32_t bitSalt, uint64_t mask) noexcept;
};

// ============================================================================
// BLOCK 2 OF 6: RESET & TIER-0 AMORTIZED CONTEXT SEED COMPUTATION (bitIdx == 0)
// ============================================================================
inline void ContextExperts::reset() noexcept {
	m0_.reset();
	m1_.reset();
	m2_.reset();
	m3_.reset();
	m4_.reset();
	m5_.reset();
	m6_.reset();
	m7_.reset();
	m8_.reset();
	m9_.reset();
	mGap13_.reset();
	mGap14_.reset();
	mGap25_.reset();
	mIndir1_.reset();
	mIndir2_.reset();
	mWord1Prefix_.reset();
	mWord2Bigram_.reset();
	mPosTag_.reset();
	mWordShape_.reset();
	mSyntaxFSM_.reset();
	mBuckwStem1_.reset();
	mBuckwStem2_.reset();
	mMorphAffix_.reset();
	mPhonotactic_.reset();

	hist_.fill(0);
	baseCtx_.fill(0);
	indirTbl1_.fill(0);
	indirTbl2_.fill(0);
	lastActiveMask_ = ALL_EXPERTS_MASK;
	sonorityMask_   = 0;
}

inline uint8_t ContextExperts::classifySonority(uint8_t c) noexcept {
	if (c >= 0x80u) return 6u; // UTF-8 multi-byte
	if (isAsciiDigit(c)) return 7u;
	if (!isAsciiAlpha(c)) return 0u;
	uint8_t lc = toAsciiLower(c);
	if (lc == 'a' || lc == 'e' || lc == 'i' || lc == 'o' || lc == 'u') return 1u; // Vowel
	if (lc == 'l' || lc == 'r' || lc == 'w' || lc == 'y') return 2u; // Liquid / glide
	if (lc == 'm' || lc == 'n') return 3u; // Nasal
	if (lc == 's' || lc == 'z' || lc == 'f' || lc == 'v' || lc == 'h') return 4u; // Sibilant / fricative
	return 5u; // Stop / affricate (p, t, k, b, d, g, c, q, j, x)
}
//change after 1.291gb
inline void ContextExperts::prepareByte(const ContextSnapshot& snap) noexcept {
	lastActiveMask_ = snap.activeExpertMask;
	const uint8_t bucketTag = static_cast<uint8_t>(snap.activeBucket);

	// 1. Team A Base Seeds (Orders 0..9 + Bucket-Tagged Gaps + Case-Normalized Order-5)
	baseCtx_[E00_Order0] = hashCombine(0x1000u, bucketTag);
	baseCtx_[E01_Order1] = hashCombine(0x1001u, (static_cast<uint64_t>(bucketTag) << 8) | hist_[0]);

	uint64_t rolling = hist_[0];
	for (int ord = 2; ord <= 9; ++ord) {
		rolling = (rolling << 8) | hist_[ord - 1];
		baseCtx_[ord] = hashCombine(0x1000u + ord, rolling ^ (static_cast<uint64_t>(bucketTag) << 56));
	}

	baseCtx_[E10_Gap13] = hashCombine(0x1010u,
	                                  (static_cast<uint64_t>(bucketTag) << 16) | (static_cast<uint64_t>(hist_[0]) << 8) | hist_[2]);
	baseCtx_[E11_Gap14] = hashCombine(0x1011u,
	                                  (static_cast<uint64_t>(bucketTag) << 16) | (static_cast<uint64_t>(hist_[0]) << 8) | hist_[3]);

	uint64_t lower5 = 0;
	for (int i = 0; i < 5; ++i) {
		lower5 = (lower5 << 8) | toAsciiLower(hist_[i]);
	}
	baseCtx_[E12_Gap25] = hashCombine(0x1012u, lower5 ^ (static_cast<uint64_t>(bucketTag) << 48));

	// 2. Team B Base Seeds (32-bit 4-byte follower histories + cross-word follower chain)
	uint16_t k1 = static_cast<uint16_t>((hist_[1] << 8) | hist_[0]);
	uint32_t predNext1 = indirTbl1_[k1];
	baseCtx_[E13_Indir1] = hashCombine(0x2013u, (static_cast<uint64_t>(k1) << 32) | predNext1);

	uint16_t k2 = static_cast<uint16_t>((snap.prevWordHash & 0xFF00u) | hist_[0]);
	uint32_t predNext2 = indirTbl2_[k2];
	baseCtx_[E14_Indir2] = hashCombine(0x2014u, (static_cast<uint64_t>(k2) << 32) | predNext2);

	// 3. Team C Base Seeds (Clause-Verb, Subject-Number, Proper-Noun & WikiLink-Aware Expectations)
	if ((lastActiveMask_ & TEAM_C_MASK) != 0) {
		const uint64_t clauseSig =
		    (static_cast<uint64_t>(packGrammaticalExpectation16(snap)) << 8) |
		    (static_cast<uint64_t>(snap.inWikiLinkPipe ? 1u : 0u)     << 7) |
		    (static_cast<uint64_t>(snap.subjectIsPlural ? 1u : 0u)    << 6) |
		    (static_cast<uint64_t>(snap.clauseHasVerb ? 1u : 0u)      << 5) |
		    static_cast<uint64_t>(snap.wordsSinceClauseStart & 31u);

		if (snap.atDelimiter) {
			baseCtx_[E15_Word1_Prefix] = hashCombine(0x3015u,
			                             (1ULL << 48) |
			                             (static_cast<uint64_t>(snap.inProperNounPhrase ? 1u : 0u) << 47) |
			                             (static_cast<uint64_t>(snap.prevWordHash) << 16) |
			                             (static_cast<uint64_t>(snap.prevPos) << 8) | hist_[0]);
			baseCtx_[E16_Word2_Bigram] = hashCombine(0x3016u,
			                             (1ULL << 48) | (clauseSig << 24) |
			                             (static_cast<uint64_t>(snap.prev2Pos) << 16) |
			                             (static_cast<uint64_t>(snap.prevPos) << 8) | static_cast<uint8_t>(snap.quoteOpen));
		} else if (snap.atWordStart) {
			uint64_t onsetSig =
			    (static_cast<uint64_t>(snap.inProperNounPhrase ? 1u : 0u) << 56) |
			    (static_cast<uint64_t>(snap.prevWordHash)                 << 24) |
			    (static_cast<uint64_t>(snap.prevDelimiter)                << 16) |
			    (static_cast<uint64_t>(snap.markupLeadMask)               << 11) |
			    (clauseSig                                                << 5)  |
			    static_cast<uint8_t>(snap.prevPos);
			baseCtx_[E15_Word1_Prefix] = hashCombine(0x3015u, onsetSig);

			uint64_t trigramOnset =
			    (static_cast<uint64_t>(snap.prev2WordHash) << 32) |
			    (static_cast<uint64_t>(snap.prevWordHash) ^ (static_cast<uint64_t>(snap.pageTopicHash) << 1) ^ clauseSig);
			baseCtx_[E16_Word2_Bigram] = hashCombine(0x3016u, trigramOnset);
		} else {
			baseCtx_[E15_Word1_Prefix] = hashCombine(0x3015u,
			                             (static_cast<uint64_t>(snap.curWordHash) << 8) | snap.wordLen);
			baseCtx_[E16_Word2_Bigram] = hashCombine(0x3016u,
			                             (static_cast<uint64_t>(snap.prevWordHash) << 32) | snap.curWordHash);
		}

		// Stable inter-word POS chain (prev3Pos -> prev2Pos -> prevPos) + clauseSig + wordLen
		baseCtx_[E17_POS_Tag] = hashCombine(0x3017u,
		                                    (static_cast<uint64_t>(snap.prevDelimiter) << 34) |
		                                    (clauseSig                                 << 26) |
		                                    (static_cast<uint64_t>(snap.prev3Pos)      << 21) |
		                                    (static_cast<uint64_t>(snap.prev2Pos)      << 16) |
		                                    (static_cast<uint64_t>(snap.prevPos)       << 11) |
		                                    (static_cast<uint64_t>(snap.prev2Category) << 8)  |
		                                    (static_cast<uint64_t>(snap.atWordStart)   << 4)  |
		                                    std::min<uint8_t>(snap.wordLen, 15u));

		baseCtx_[E18_WordShape] = hashCombine(0x3018u,
		                                      (static_cast<uint64_t>(snap.inProperNounPhrase ? 1u : 0u) << 32) |
		                                      (static_cast<uint64_t>(snap.wordShape)                  << 24) |
		                                      (static_cast<uint64_t>(snap.sentenceStart)              << 16) |
		                                      (static_cast<uint64_t>(snap.wordLen)                    << 8)  | hist_[0]);

		const uint8_t phaseBits =
		    (snap.atDelimiter ? 1u : 0u) |
		    (snap.atWordStart ? 2u : 0u) |
		    (snap.inWikiMarkup ? 4u : 0u) |
		    (snap.inXmlTag ? 8u : 0u) |
		    (snap.quoteOpen ? 16u : 0u) |
		    (snap.clauseHasVerb ? 32u : 0u) |
		    (snap.subjectIsPlural ? 64u : 0u) |
		    (snap.inWikiLinkPipe ? 128u : 0u);

		baseCtx_[E19_SyntaxFSM] = hashCombine(0x3019u,
		                                      (static_cast<uint64_t>(snap.infoboxValType)     << 36) |
		                                      (static_cast<uint64_t>(snap.bracketDepth & 15u) << 28) |
		                                      (static_cast<uint64_t>(snap.prevPos)            << 20) |
		                                      (static_cast<uint64_t>(snap.markupLeadMask)     << 12) |
		                                      (static_cast<uint64_t>(phaseBits)               << 4)  |
		                                      (snap.prevDelimiter & 0x0Fu));
	}

	// 4. Team D Base Seeds (De-correlated Stem/Affix + 3-Bit Sonority Phonotactics)
	if ((lastActiveMask_ & TEAM_D_MASK) != 0) {
		if (snap.atWordStart || snap.atDelimiter) {
			baseCtx_[E20_BuckwStem1] = hashCombine(0x4020u,
			                                       (static_cast<uint64_t>(snap.prevCategory)  << 24) |
			                                       (static_cast<uint64_t>(snap.prev2Pos)      << 16) |
			                                       (static_cast<uint64_t>(snap.sentenceStart) << 12) |
			                                       (static_cast<uint64_t>(snap.atDelimiter)   << 8)  |
			                                       static_cast<uint8_t>(snap.prevDelimiter));
			baseCtx_[E21_BuckwStem2] = hashCombine(0x4021u,
			                                       (static_cast<uint64_t>(snap.prev2WordHash) << 24) |
			                                       (static_cast<uint64_t>(snap.prevPos)       << 8)  |
			                                       static_cast<uint8_t>(snap.sentenceStart));
			baseCtx_[E22_MorphAffixRole] = hashCombine(0x4022u,
			                               (static_cast<uint64_t>(snap.pageTopicHash) << 16) |
			                               (static_cast<uint64_t>(snap.prevPos)       << 8)  |
			                               static_cast<uint8_t>(snap.markupLeadMask));
			baseCtx_[E23_Phonotactic] = hashCombine(0x4023u,
			                                        (static_cast<uint64_t>(snap.prev2Pos)      << 16) |
			                                        (static_cast<uint64_t>(snap.prevPos)       << 8)  |
			                                        toAsciiLower(hist_[0]));
		} else {
			baseCtx_[E20_BuckwStem1] = hashCombine(0x4020u,
			                                       (static_cast<uint64_t>(snap.stemHash) << 8) | snap.wordLen);
			baseCtx_[E21_BuckwStem2] = hashCombine(0x4021u,
			                                       (static_cast<uint64_t>(snap.prevWordHash) << 32) | snap.stemHash);
			baseCtx_[E22_MorphAffixRole] = hashCombine(0x4022u,
			                               (static_cast<uint64_t>(snap.affixHash) << 16) |
			                               (static_cast<uint64_t>(snap.morphZone) << 8)  |
			                               static_cast<uint8_t>(snap.prevPos));
			baseCtx_[E23_Phonotactic] = hashCombine(0x4023u,
			                                        (static_cast<uint64_t>(sonorityMask_) << 16) |
			                                        (static_cast<uint64_t>(snap.wordLen)  << 8)  |
			                                        toAsciiLower(hist_[0]));
		}
	}
}


// ============================================================================
// BLOCK 3 OF 6: TEAM-GATED MASTER BIT PREDICTOR & TEAM A (E00..E12)
// ============================================================================
inline void ContextExperts::predictAll(ExpertProbArray& probs, const ContextSnapshot& snap) noexcept {
	const uint64_t mask    = snap.activeExpertMask;
	const uint32_t bitSalt = (static_cast<uint32_t>(snap.bitIdx) << 8) | snap.partialByte;
	predictTeamA(probs, bitSalt, mask);
	predictTeamB(probs, bitSalt, mask);
	if ((mask & TEAM_C_MASK) != 0) {
		predictTeamC(probs, bitSalt, mask);
	} else {
		for (int id = E15_Word1_Prefix; id <= E19_SyntaxFSM; ++id) {
			probs[id] = PROB_HALF;
		}
	}
	if ((mask & TEAM_D_MASK) != 0) {
		predictTeamD(probs, bitSalt, mask);
	} else {
		for (int id = E20_BuckwStem1; id <= E23_Phonotactic; ++id) {
			probs[id] = PROB_HALF;
		}
	}
}

inline void ContextExperts::predictTeamA(ExpertProbArray& probs, uint32_t bitSalt, uint64_t mask) noexcept {
	uint16_t p0 = isExpertActive(mask, E00_Order0) ? m0_.predict(hashCombine(baseCtx_[E00_Order0], bitSalt), PROB_HALF) : PROB_HALF;
	uint16_t p1 = isExpertActive(mask, E01_Order1) ? m1_.predict(hashCombine(baseCtx_[E01_Order1], bitSalt), p0) : PROB_HALF;
	uint16_t p2 = isExpertActive(mask, E02_Order2) ? m2_.predict(hashCombine(baseCtx_[E02_Order2], bitSalt), p1) : PROB_HALF;
	uint16_t p3 = isExpertActive(mask, E03_Order3) ? m3_.predict(hashCombine(baseCtx_[E03_Order3], bitSalt), p2) : PROB_HALF;
	uint16_t p4 = isExpertActive(mask, E04_Order4) ? m4_.predict(hashCombine(baseCtx_[E04_Order4], bitSalt), p3) : PROB_HALF;
	uint16_t p5 = isExpertActive(mask, E05_Order5) ? m5_.predict(hashCombine(baseCtx_[E05_Order5], bitSalt), p4) : PROB_HALF;
	uint16_t p6 = isExpertActive(mask, E06_Order6) ? m6_.predict(hashCombine(baseCtx_[E06_Order6], bitSalt), p5) : PROB_HALF;
	uint16_t p7 = isExpertActive(mask, E07_Order7) ? m7_.predict(hashCombine(baseCtx_[E07_Order7], bitSalt), p6) : PROB_HALF;
	uint16_t p8 = isExpertActive(mask, E08_Order8) ? m8_.predict(hashCombine(baseCtx_[E08_Order8], bitSalt), p7) : PROB_HALF;
	uint16_t p9 = isExpertActive(mask, E09_Order9) ? m9_.predict(hashCombine(baseCtx_[E09_Order9], bitSalt), p8) : PROB_HALF;
	probs[E00_Order0] = p0;
	probs[E01_Order1] = p1;
	probs[E02_Order2] = p2;
	probs[E03_Order3] = p3;
	probs[E04_Order4] = p4;
	probs[E05_Order5] = p5;
	probs[E06_Order6] = p6;
	probs[E07_Order7] = p7;
	probs[E08_Order8] = p8;
	probs[E09_Order9] = p9;
	probs[E10_Gap13]  = isExpertActive(mask, E10_Gap13)  ? mGap13_.predict(hashCombine(baseCtx_[E10_Gap13], bitSalt), p2) : PROB_HALF;
	probs[E11_Gap14]  = isExpertActive(mask, E11_Gap14)  ? mGap14_.predict(hashCombine(baseCtx_[E11_Gap14], bitSalt), p2) : PROB_HALF;
	probs[E12_Gap25]  = isExpertActive(mask, E12_Gap25)  ? mGap25_.predict(hashCombine(baseCtx_[E12_Gap25], bitSalt), p4) : PROB_HALF;
}

// ============================================================================
// BLOCK 4 OF 6: TEAMS B, C & D PREDICTORS WITH HIERARCHICAL FALLBACKS
// ============================================================================
inline void ContextExperts::predictTeamB(ExpertProbArray& probs, uint32_t bitSalt, uint64_t mask) noexcept {
	probs[E13_Indir1] = isExpertActive(mask, E13_Indir1)
	                    ? mIndir1_.predict(hashCombine(baseCtx_[E13_Indir1], bitSalt), probs[E02_Order2])
	                    : PROB_HALF;
	probs[E14_Indir2] = isExpertActive(mask, E14_Indir2)
	                    ? mIndir2_.predict(hashCombine(baseCtx_[E14_Indir2], bitSalt), probs[E13_Indir1])
	                    : PROB_HALF;
}

inline void ContextExperts::predictTeamC(ExpertProbArray& probs, uint32_t bitSalt, uint64_t mask) noexcept {
	const uint16_t p15 = isExpertActive(mask, E15_Word1_Prefix)
	                     ? mWord1Prefix_.predict(hashCombine(baseCtx_[E15_Word1_Prefix], bitSalt), probs[E02_Order2])
	                     : PROB_HALF;
	probs[E15_Word1_Prefix] = p15;
	probs[E16_Word2_Bigram] = isExpertActive(mask, E16_Word2_Bigram)
	                          ? mWord2Bigram_.predict(hashCombine(baseCtx_[E16_Word2_Bigram], bitSalt), p15)
	                          : PROB_HALF;
	probs[E17_POS_Tag] = isExpertActive(mask, E17_POS_Tag)
	                     ? mPosTag_.predict(hashCombine(baseCtx_[E17_POS_Tag], bitSalt), probs[E01_Order1])
	                     : PROB_HALF;
	probs[E18_WordShape] = isExpertActive(mask, E18_WordShape)
	                       ? mWordShape_.predict(hashCombine(baseCtx_[E18_WordShape], bitSalt), probs[E01_Order1])
	                       : PROB_HALF;
	probs[E19_SyntaxFSM] = isExpertActive(mask, E19_SyntaxFSM)
	                       ? mSyntaxFSM_.predict(hashCombine(baseCtx_[E19_SyntaxFSM], bitSalt), probs[E01_Order1])
	                       : PROB_HALF;
}

inline void ContextExperts::predictTeamD(ExpertProbArray& probs, uint32_t bitSalt, uint64_t mask) noexcept {
	const uint16_t p20 = isExpertActive(mask, E20_BuckwStem1)
	                     ? mBuckwStem1_.predict(hashCombine(baseCtx_[E20_BuckwStem1], bitSalt), probs[E15_Word1_Prefix])
	                     : PROB_HALF;
	probs[E20_BuckwStem1] = p20;
	probs[E21_BuckwStem2] = isExpertActive(mask, E21_BuckwStem2)
	                        ? mBuckwStem2_.predict(hashCombine(baseCtx_[E21_BuckwStem2], bitSalt), p20)
	                        : PROB_HALF;
	probs[E22_MorphAffixRole] = isExpertActive(mask, E22_MorphAffixRole)
	                            ? mMorphAffix_.predict(hashCombine(baseCtx_[E22_MorphAffixRole], bitSalt), probs[E02_Order2])
	                            : PROB_HALF;
	probs[E23_Phonotactic] = isExpertActive(mask, E23_Phonotactic)
	                         ? mPhonotactic_.predict(hashCombine(baseCtx_[E23_Phonotactic], bitSalt), probs[E02_Order2])
	                         : PROB_HALF;
}
// ============================================================================
// BLOCK 5 OF 6: TEAM-GATED BIT-HISTORY TABLE UPDATES (Called after each bit)
// ============================================================================
inline void ContextExperts::updateAll(int bit, const ContextSnapshot& snap) noexcept {
	const uint64_t mask = snap.activeExpertMask;
	if (isExpertActive(mask, E00_Order0)) m0_.update(bit, 4);
	if (isExpertActive(mask, E01_Order1)) m1_.update(bit, knobs_.order1FastShift);
	if (isExpertActive(mask, E02_Order2)) m2_.update(bit, 5);
	if (isExpertActive(mask, E03_Order3)) m3_.update(bit, 5);
	if (isExpertActive(mask, E04_Order4)) m4_.update(bit, 4);
	if (isExpertActive(mask, E05_Order5)) m5_.update(bit, 4);
	if (isExpertActive(mask, E06_Order6)) m6_.update(bit, 4);
	if (isExpertActive(mask, E07_Order7)) m7_.update(bit, 3);
	if (isExpertActive(mask, E08_Order8)) m8_.update(bit, 3);
	if (isExpertActive(mask, E09_Order9)) m9_.update(bit, 3);
	if (isExpertActive(mask, E10_Gap13))  mGap13_.update(bit, 4);
	if (isExpertActive(mask, E11_Gap14))  mGap14_.update(bit, 4);
	if (isExpertActive(mask, E12_Gap25))  mGap25_.update(bit, 4);
	if (isExpertActive(mask, E13_Indir1)) mIndir1_.update(bit, 4);
	if (isExpertActive(mask, E14_Indir2)) mIndir2_.update(bit, 4);
	if ((mask & TEAM_C_MASK) != 0) {
		if (isExpertActive(mask, E15_Word1_Prefix)) mWord1Prefix_.update(bit, 4);
		if (isExpertActive(mask, E16_Word2_Bigram)) mWord2Bigram_.update(bit, 4);
		if (isExpertActive(mask, E17_POS_Tag))      mPosTag_.update(bit, 4);
		if (isExpertActive(mask, E18_WordShape))    mWordShape_.update(bit, 4);
		if (isExpertActive(mask, E19_SyntaxFSM))    mSyntaxFSM_.update(bit, 4);
	}
	if ((mask & TEAM_D_MASK) != 0) {
		if (isExpertActive(mask, E20_BuckwStem1))     mBuckwStem1_.update(bit, 4);
		if (isExpertActive(mask, E21_BuckwStem2))     mBuckwStem2_.update(bit, 4);
		if (isExpertActive(mask, E22_MorphAffixRole)) mMorphAffix_.update(bit, 4);
		if (isExpertActive(mask, E23_Phonotactic))    mPhonotactic_.update(bit, 4);
	}
}

// ============================================================================
// BLOCK 6 OF 6: END-OF-BYTE INDIRECT CHAIN & HISTORY RING ADVANCE (bitIdx == 7)
// ============================================================================
inline void ContextExperts::advanceByte(uint8_t completedByte, const ContextSnapshot& snap) noexcept {
	uint16_t k1 = static_cast<uint16_t>((hist_[1] << 8) | hist_[0]);
	indirTbl1_[k1] = (indirTbl1_[k1] << 8) | completedByte;
	uint16_t k2 = static_cast<uint16_t>((snap.prevWordHash & 0xFF00u) | hist_[0]);
	indirTbl2_[k2] = (indirTbl2_[k2] << 8) | completedByte;
	uint8_t sonClass = classifySonority(completedByte);
	if (sonClass > 0u) {
		sonorityMask_ = static_cast<uint16_t>(((sonorityMask_ << 3) | sonClass) & 0x7FFFu);
	} else {
		sonorityMask_ = 0u;
	}
	for (int i = 15; i > 0; --i) {
		hist_[i] = hist_[i - 1];
	}
	hist_[0] = completedByte;
}

} // namespace v9plus
