
v9plus (HutterEngine)

v9plus is a deterministic, bit-level, context-mixing lossless compression engine written in C++20 with AVX2 SIMD acceleration. Designed for large, heterogeneous corpora such as enwik9 (the 1 GB Hutter Prize Wikipedia XML benchmark), it combines a deterministic structural pre-transformer, an embedded zero-allocation English syntactic/discourse parser, 33 specialized statistical and linguistic predictors, a 5-regime hierarchical logit-mixing network, and an offline Cross-Entropy Reinforcement Learning (RL) hyperparameter optimizer.

Verified Benchmark (enwik9, 1,000,000,000 bytes)

Evaluated on an Intel Core i5-6300U @ 2.40 GHz (8.00 GB RAM, 7.88 GB usable):

Metric	Result
Raw Input Size	1,000,000,000 bytes (953.67 MB)
Pre-Transformed Size	911,213,660 bytes (8.87863% structural fold)
Compressed Payload	161,715,391 bytes
Compression Rate	1.2937 bpb (6.18x ratio)
Encode Throughput	25.82 KB/s (37,827.34 s total; 23.53 KB/s post-transform)
Decode Throughput	26.71 KB/s (36,556.33 s total; 24.34 KB/s post-transform)
Online Lexicon	4,500,000 trie nodes | 127,855,161 words tracked
Verification	PASS (100% bit-exact lossless round-trip)


System Architecture: Five-Tier Bit-Level Pipeline

Every byte of the pre-transformed stream is decomposed into 8 sequential binary decisions (\(\text{bitIdx} \in [0..7]\), MSB to LSB). Both encoder and decoder execute identical deterministic state machines at every bit boundary, requiring zero side-channel metadata beyond the 24-byte V10W archive header.
Raw Stream (enwik9)
 │
 ▼
[Tier 0] WikiPreTransform (96-tag deterministic folding) + Byte-Boundary Amortization (prepareByte)
 │
 ▼
[Tier 1] ParserFSM + DiscourseGrammarPlugin + 33 Specialists (E00..E32) ──► 12-bit Probs [1..4095]
 │
 ▼
[Tier 2] CoachMixer Stage 1 (AVX2 6-Context Logit Mixer) & Stage 2 (2-Squad Semi-Final Arbiter)
 │
 ▼
[Tier 3] QuatSimplexAPM (B0 word onset) + 4-Stage Serial ChainedAPMCascade
 │
 ▼
[Tier 4] ParserFSM::applyBitLevelLanguageMask ──► 32-Bit Renormalized ArithmeticCoder (E1/E2/E3)

Tier 0: Structural Pre-Transformation & Byte-Boundary Amortization

• WikiPreTransform: Single-pass scanner folding 96 deterministic XML schema, double-escaped HTML entity, citation template, and MediaWiki header tags into 2-byte escape sequences (0xFE followed by 0x01..0x60; literal 0xFE escaped as 0xFE 0x00). Achieves an 8.88% volume reduction on enwik9 while exposing clean lexical boundaries.
• Amortized prepareByte(): Multi-byte context hashing, ring-buffer LZP probing, and 256-way alphabet probability compilation happen once per byte at bitIdx == 0. Byte-level distributions are compiled into ByteBitHeap—a flat 512-node uint64_t binary segment tree—reducing bitIdx = 0..7 conditional probability queries to O(1) array lookups ((1 << bitIdx) | prefixBits).

Tier 1: Embedded Linguistic Parser & 33 Specialists

• ParserFSM & DiscourseGrammarPlugin: A zero-allocation online parser featuring a 181-word binary-searched closed-class/irregular verb lexicon (29 PosTag classes), Greco-Latin affix stripping (PREFIX / STEM / SUFFIX), abbreviation-aware sentence boundary detection, appositive-safe subject-number locking (subjectIsPlural), a 16-slot X-Bar/CFG shift-reduce constituent stack (PhraseTreeStack), article-scoped entity registration (up to 64 entities/page), pronoun dominance tracking, and correlative frame detection (between...and, from...to, either...or).
• 5 Linguistic & Structural Regimes (BUCKET_ACTIVE_MASK): Each byte is routed to one of five isolated weight banks, gating irrelevant experts to prevent logit noise:
	• B0_SENTENCE_GRAM (16.25% share, 2.9817 bpb): Clause boundaries and word onsets.
	• B1_NOUN_ENTITY (42.76% share, 1.1353 bpb): Proper nouns, <title> entities, and noun stems.
	• B2_VERB_MORPH (15.89% share, 0.8163 bpb): Verbs, participles, and derivational suffixes.
	• B3_PARTICLE_GLUE (6.99% share, 1.0082 bpb): Articles, prepositions, conjunctions, and pronouns.
	• B4_NUM_STRUCT_UTF8 (18.11% share, 1.3779 bpb): Numbers, ISO-8601 dates, UTF-8 codepoints, XML, and Wiki markup.
• BitHistoryTable: 256-state stationary-adaptive PAQ-style FSM (n0 + n1 <= 21 with asymmetric streak-reversal discounting) housed in an 8-byte, 4-way protected set-associative bucket (Bucket4Way) with lowest-observation-weight victim eviction.

Tiers 2 & 3: Regime-Isolated Neural Mixing & APM Calibration (CoachMixer)

1. Stage 1 (DynamicLogitMixer): Stretches active 12-bit probabilities into natural logit space (scale = 256), applies calibrated DEFAULT_EXPERT_GAINS, pads to 40 lanes (five 256-bit __m256 AVX2 registers), and computes a weighted sum across 6 orthogonal context tables updated via visit-annealed logistic regression.
2. Stage 2 (TeamInteractionMixer): Partitions the 33 experts into two macro-squads—SQUAD_WORDS (17 local subword, lexical, morphological, and numeric experts) and SQUAD_SENTENCES (16 long-range, syntactic, POS, and document-geometry experts)—and mixes an 8-feature interaction vector including squad means, confidences, cross-product (\(L_W \cdot L_S\)), and conflict gap (\(\vert{}L_W - L_S\vert{}\)).
3. Stage 3 (QuatSimplexAPM & ChainedAPMCascade): Applies a 2-tier octal word-onset simplex histogram on B0_SENTENCE_GRAM (bitIdx < 3), followed by 4 serial ResidualDampedAPM tables (Regime, Byte Transition, Clause/POS Syntax, and Global Tail) with confidence-based alpha tapering.

Tier 4: Bit-Level Language Guardrails & Arithmetic Coder

• applyBitLevelLanguageMask(): Enforces hard binary invariants prior to coding—clamping invalid UTF-8 continuation bits (10xxxxxx), invalid ISO-8601 month digits, non-ASCII bytes after determiners/prepositions, and phonologically impossible consonants after "an " to PROB_MIN (1) or PROB_MAX (4095).
• ArithmeticEncoder / ArithmeticDecoder: 32-bit interval coder ([0x00000000, 0xFFFFFFFF]) with E1/E2 MSB convergence and E3 underflow straddle renormalization.

The 33 Specialists (E00–E32)


Team A: Multi-Order Byte N-Grams & Skip-Grams (E00–E12)

• E00_Order0: Bucket-conditioned unigram byte model (12-bit table); root prior for the Order 0..9 chain.
• E01_Order1: Order-1 byte bigram conditioned on [bucketTag, b1] with fast adaptation (order1FastShift = 5).
• E02_Order2 – E06_Order6: Contiguous byte contexts of orders 2–6 (20- to 22-bit 4-way tables).
• E07_Order7 – E09_Order9: Deep contiguous byte contexts of orders 7–9 (20- to 21-bit 4-way tables).
• E10_Gap13: Non-contiguous skip-gram hashing [bucketTag, b1, b3].
• E11_Gap14: Non-contiguous skip-gram hashing [bucketTag, b1, b4].
• E12_Gap25: Case-normalized Order-5 hashing lower(b1..b5) with bucketTag to unify sentence-initial and mid-sentence words.

Team B: Indirect Contexts & Deep 64 MB Ring Memory (E13–E14, E24)

• E13_Indir1: Maps 2-byte context (b2, b1) through a 64K table storing the packed 32-bit history of the last 4 follower bytes.
• E14_Indir2: Cross-word indirect model mapping (prevWordHash & 0xFF00, b1) to its last 4 follower bytes.
• E24_MultiMatch: 64 MB cyclic history ring (2^26 bytes) combining a 2-way 12-byte template anchor probe (1M buckets), a 3-byte local LZP probe (32 KB window), and a 6-byte hash-chained phrase matcher (4M heads, up to 16 hops, MAX_MATCH_LEN = 1024), weighted by len².

Team C: Syntactic Expectations & Word Caches (E15–E19, E32)

• E15_Word1_Prefix: Phase-synchronized intra-word prefix model (curWordHash + wordLen) switching to word-onset expectations at atWordStart.
• E16_Word2_Bigram: Word-bigram model (prevWordHash + curWordHash mid-word; prev2WordHash + prevWordHash + pageTopicHash at onset).
• E17_POS_Tag: Inter-word syntactic chain hashing prev3Pos -> prev2Pos -> prevPos, clause flags (clauseHasVerb, subjectIsPlural), and wordLen.
• E18_WordShape: Orthographic shape (LOWER, TITLE, UPPER, MIXED_CASE, DIGITS, ALNUM) combined with inProperNounPhrase and sentenceStart.
• E19_SyntaxFSM: Structural-syntactic state model combining infoboxValType, bracketDepth, prevPos, markupLeadMask, and 8 clause/markup phase bits.
• E32_WordBigramCache: Multi-tier associative surface-word cache (up to 24 bytes/word) across 6 tables—word trigram (8x), bigram (4x), skip-1 bigram (3x), stem transition (3x), page-topic burst (3x), and POS transition (2x)—backed by a 512-word recency ring and a suffix-aware delimiter boundary model.

Team D: Lexical, UTF-8/IPA & Greco-Latin Morphology (E20–E23, E29–E31)

• E20_BuckwStem1: Stem-conditioned character predictor (stemHash + wordLen) inspired by Buckwalter morphological decomposition.
• E21_BuckwStem2: Cross-word stem collocation predictor (prevWordHash + stemHash).
• E22_MorphAffixRole: Affix and morphological zone predictor (affixHash + morphZone + prevPos).
• E23_Phonotactic: 3-bit articulatory sonority model classifying characters into 8 phonetic classes over a rolling 5-character (15-bit) window.
• E29_OnlineLexicon: Bounded 4,500,000-node move-to-front prefix trie tracking uppercase ratios, a 4K context-conditioned word-onset histogram, and a 4-way stemSuffixHist_ fallback table for unseen inflections of known roots.
• E30_Utf8Codepoint: Word-anchored Unicode codepoint and equivalence-class tile predictor (two 131K × 8-way LFU tables) with /.../ and [...] IPA span detection and 32 core IPA pronunciation priors (ə, ˈ, ɪ, ː, ʃ, etc.).
• E31_WpmeMorph: Online Greco-Latin morpheme transition graph (111 prefixes, 310 root stems, 152 suffixes) segmenting words into prefix -> root -> linking vowel -> suffix with trailing-suffix rescue for OOV roots.

Team E: 2D Document Geometry, Chronology & Local Burst (E25–E28)

• E25_ColStruct: Dual-mode specialist using a 2D line buffer (aboveByte, aboveNext, lineOffset, pipeColIdx, relAnchorOff_) inside tables/Infoboxes/XML, and delegating to DiscourseGrammarPlugin (PhraseTreeStack + page entities) in natural prose.
• E26_NumChrono: Numeric and chronological FSM recognizing 9 canonical patterns (NP_YEAR_19_20, NP_INT_SHORT, NP_INT_LONG, NP_DECIMAL, NP_THOUSANDS, NP_TIME_RATIO, NP_RANGE_DASH, NP_CURRENCY) paired with isoState and infoboxValType.
• E27_LocalBurst: 64 KB sliding-window hash-chained bigram cache with distance-decayed weights (10x within 512 B, 6x within 4 KB, 3x within 64 KB).
• E28_PPMD: Variable-order (Order 0–5) interpolated PPM-D+ stored in a 262K × 8-way associative table with exponential order scaling (1, 3, 9, 27, 72, 160).

Essay: Telemetry as an Information-Theoretic Diagnostic Instrument

In large-scale context-mixing compressors, overall bits-per-byte (bpb) is a single scalar outcome that conceals where code space is actually spent and which models earn their computational budget. v9plus addresses this by embedding an online, bit-exact telemetry framework (TelemetryReporter and SquadTelemetrySnapshot) alongside a stratified trace recorder (TraceRLOptimizer) that turns compression execution into a high-resolution diagnostic instrument.

1. Regime Entropy Accounting (5-Regime Breakdown)

At every bit boundary, HutterEngine::updateModels computes the exact Shannon code length \(-\log_2 P(\text{bit})\) of the mixer's calibrated output and attributes it to the active linguistic regime. On the 1 GB enwik9 run (1.4198 bpb on the 911.2 MB pre-transformed stream; 1.2937 bpb relative to raw input), the regime breakdown reveals a sharp structural asymmetry:
• High-Predictability Interior Regimes: B2_VERB_MORPH (15.89% of the stream) compresses to 0.8163 bpb, and B3_PARTICLE_GLUE (6.99%) reaches 1.0082 bpb. Once a word's onset is known, closed-class function words and regular inflectional tails (-ing, -ed, -tion) become nearly deterministic. B1_NOUN_ENTITY—which accounts for 42.76% of all bytes—achieves 1.1353 bpb, consuming 442.39 Mbits across 389.66 MB.
• The Word-Onset Bottleneck: B0_SENTENCE_GRAM accounts for only 16.25% of the stream (148.09 MB), yet costs 441.56 Mbits (2.9817 bpb)—nearly equal to the entire B1_NOUN_ENTITY budget despite being less than two-fifths its size. Telemetry isolates the fundamental bottleneck of natural-language compression: predicting the first character of a new word after a delimiter carries roughly three times the entropy of completing that word. This empirical finding directly motivated QuatSimplexAPM, DiscourseGrammarPlugin, and WordBigramCacheExpert's boundary-template tables.

2. Marginal Logit Gain & Specialist Attribution

Evaluating a specialist in isolation is misleading because context mixers rely on complementary error cancellation rather than standalone accuracy. v9plus measures each expert's marginal utility via Net Logit/Bit:
\(\text{Net\ Logit/Bit}_{e}=\frac{1}{N_{\text{active},e}}\sum _{t\in \text{active}(e)}(2y_{t}-1)\cdot \frac{\text{stretch}(p_{e,t})}{\text{LOGIT\_SCALE}\cdot \ln 2}\)
This metric rewards confident, accurate predictions while penalizing overconfident errors, normalized strictly over the bits where expert e was unmasked (activeBits). Across enwik9, the 33-specialist leaderboard exposes clear scale-dependent dynamics:
• Deep Contiguous Contexts Dominate at 1 GB Scale: E07_Order7 (+7.12847 net logit/bit, 100% fire rate) and E08_Order8 (+6.93296) lead the entire roster, outperforming short-range E01_Order1 (+4.17846) and E00_Order0 (+3.12726) once the 21-bit 4-way tables saturate with corpus statistics.
• Syntactic & Multilingual Orthogonality: E16_Word2_Bigram (#8, +6.49193), E30_Utf8Codepoint (#9, +6.46053), E15_Word1_Prefix (#10, +6.31488), and E20_BuckwStem1 (#11, +6.31377) rank immediately behind the deep n-gram models, confirming that word-level bigrams, Unicode/IPA tiles, and morphological stems provide high-precision signal orthogonal to raw byte history.
• Sparse High-Precision Specialists: E26_NumChrono is active on only 25.10% of the stream (and fires on 71.01% of those bits), yet delivers +4.53612 net logit/bit when triggered—demonstrating the value of regime-gating (BUCKET_ACTIVE_MASK) to keep specialized models silent outside their domain.

3. Closing the Loop: Importance-Weighted Surrogate RL

Telemetry in v9plus is not passive reporting; it feeds directly into --record-trace and --rl-tune (TraceRLOptimizer.hpp). Because full 1 GB runs take ~10.5 hours on dual-core mobile hardware, TraceStore captures a stratified 3.5M-bit trace (~300 MB) across 32 post-warmup macro-strata while injecting 512-byte micro-windows until rare regimes (B3_PARTICLE_GLUE) reach at least 200,000 bits. During offline Cross-Entropy Method (CEM) optimization over all 208 parameters (10 mixer learning rates/alphas, 33 expert gains, and 165 binary regime gates), each bit's cross-entropy loss is reweighted by its inverse sampling ratio (\(w_b = \text{trueShare}_b / \text{traceShare}_b\)). Telemetry thus closes the engineering loop—turning per-bit probability logs into an unbiased, minute-scale surrogate objective for continuous architectural refinement.

Build & CLI Usage


Compilation

Requires a C++20 compiler with AVX2 support (GCC, Clang, or MSVC):
bash
g++ -O3 -std=c++20 -march=native -DNDEBUG main.cpp -o v9plus
Use code with caution.

Commands

bash
# Full round-trip benchmark with telemetry report and 100% lossless verification
./v9plus bench enwik9_1000mb.txt [output.v9p]

# Standalone compression and decompression
./v9plus -c input.txt archive.v9p
./v9plus -d archive.v9p restored.txt

# Two-phase offline Cross-Entropy RL hyperparameter optimization
./v9plus --record-trace enwik9_1000mb.txt trace.v10t
./v9plus --rl-tune trace.v10t --gens 25 --pop 24
Use code with caution.
