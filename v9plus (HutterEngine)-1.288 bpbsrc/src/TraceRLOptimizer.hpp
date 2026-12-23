// ============================================================================
// BLOCK 1 OF 6: HEADER, TRACE RECORD STRUCT & STRATIFIED CONFIG (v9)
// ============================================================================
#pragma once

#include "CoreTypes.hpp"
#include "CoachMixer.hpp"
#include <vector>
#include <array>
#include <string>
#include <fstream>
#include <iostream>
#include <random>
#include <cmath>
#include <cstring>
#include <cstdint>
#include <algorithm>
#include <numeric>

namespace v9plus {

// ============================================================================
// v9 SURROGATE TRACE RECORDER & CROSS-ENTROPY RL KNOB OPTIMIZER
// Captures a stratified multi-offset trace across the full corpus (skipping
// cold-start warmup and enforcing minimum per-regime bit quotas), then runs
// Cross-Entropy Method (CEM) RL optimization with importance-weighted BPB.
// ============================================================================
#pragma pack(push, 1)
struct TraceBitRecord {
    uint8_t  trueBit;
    uint8_t  bitIdx;
    uint8_t  partialByte;
    uint8_t  activeBucket;
    uint8_t  b1;
    uint8_t  b2;
    uint8_t  prevPos;
    uint8_t  wordShape;
    uint8_t  gramFlags;        // Bit-packed: sentenceStart|prevWordInPage|clauseHasVerb|subjectIsPlural|inProperNounPhrase|inWikiLinkPipe|atWordStart|atDelimiter
    uint8_t  structFlags;      // Bit-packed: inXmlTag|inWikiMarkup|inEscapeSeq|(prevCategory<<3)|(infoboxValType<<6)
    uint8_t  markupLeadMask;
    uint8_t  prevDelimiter;
    uint64_t activeExpertMask;
    uint16_t probs[NUM_EXPERTS]; // 33 * 2 = 66 bytes (Total record = 86 bytes/bit)
};
#pragma pack(pop)

struct StratifiedTraceConfig {
    size_t   totalTargetBits  = 3500000u; // ~300 MB trace file (437.5 KB of sampled bytes)
 //   uint64_t warmupBytes      = 2097152u; // Skip first 2 MB so E04..E09 & E29 warm up
	uint64_t warmupBytes      = 1048576u;   // Skip first 1 MB so E04..E09 & E29 warm up
    size_t   numStrata        = 32u;      // 32 evenly spaced macro-strata across the stream
    uint32_t windowBytes      = 4096u;    // 4 KB contiguous blocks preserve online LR dynamics
    size_t   minBitsPerBucket = 200000u;  // Guarantee rare regimes get >= 200K bits
};

// Complete tunable RL parameter vector (Genome)
struct RLKnobGenome {
    std::array<BucketTuningKnob, NUM_BUCKETS> buckets = DEFAULT_BUCKET_KNOBS;
    std::array<float, NUM_EXPERTS>            expertGain = DEFAULT_EXPERT_GAINS;
    std::array<uint64_t, NUM_BUCKETS>         bucketMasks = BUCKET_ACTIVE_MASK;
};

// ============================================================================
// BLOCK 2 OF 6: STRATIFIED TRACE FILE RECORDER & LOADER
// ============================================================================
class TraceStore {
public:
    static constexpr uint32_t TRACE_MAGIC   = 0x56313054u; // "v9"
    static constexpr uint32_t TRACE_VERSION = 3u;

    bool openForWriteStratified(
        const std::string& path,
        uint64_t totalTransformedBytes,
        const StratifiedTraceConfig& cfg = StratifiedTraceConfig{})
    {
        ofs_.open(path, std::ios::binary | std::ios::trunc);
        if (!ofs_) return false;

        cfg_             = cfg;
        writtenCount_    = 0;
        finalizedCount_  = 0;
        activeWindowRem_ = 0;
        bucketCounts_.fill(0);
        trueBucketBits_.fill(0);
        bucketWeights_.fill(1.0);

        // Compute evenly spaced macro-stratum offsets after warmupBytes
        stratumOffsets_.clear();
        if (totalTransformedBytes > cfg_.warmupBytes + cfg_.windowBytes) {
            uint64_t usable = totalTransformedBytes - cfg_.warmupBytes - cfg_.windowBytes;
            uint64_t step   = std::max<uint64_t>(cfg_.windowBytes, usable / cfg_.numStrata);
            for (size_t s = 0; s < cfg_.numStrata; ++s) {
                uint64_t off = cfg_.warmupBytes + s * step;
                if (off < totalTransformedBytes) {
                    stratumOffsets_.push_back(off);
                }
            }
        } else {
            // Fallback for small test inputs (< 2 MB): record from byte 0
            stratumOffsets_.push_back(0);
        }
        nextStratumIdx_ = 0;

        const uint32_t magic   = TRACE_MAGIC;
        const uint32_t version = TRACE_VERSION;
        const uint64_t zero    = 0;
        ofs_.write(reinterpret_cast<const char*>(&magic), sizeof(magic));
        ofs_.write(reinterpret_cast<const char*>(&version), sizeof(version));
        ofs_.write(reinterpret_cast<const char*>(&zero), sizeof(zero));
        ofs_.write(reinterpret_cast<const char*>(trueBucketBits_.data()), sizeof(trueBucketBits_));
        ofs_.write(reinterpret_cast<const char*>(bucketCounts_.data()), sizeof(bucketCounts_));
        return static_cast<bool>(ofs_);
    }

    void reserveBits(size_t /*numBits*/) noexcept {
        // Streaming mode uses < 1 MB RAM
    }

    // Called once per byte at bitIdx == 0 in HutterEngine::compress()
    void onByteBoundary(uint64_t bytePos, Bucket currentBucket) noexcept {
        if (!ofs_.is_open()) return;
        const size_t bIdx = static_cast<size_t>(currentBucket) % NUM_BUCKETS;
        trueBucketBits_[bIdx] += 8;

        if (writtenCount_ >= cfg_.totalTargetBits) {
            activeWindowRem_ = 0;
            return;
        }

        // 1. Trigger scheduled macro-stratum contiguous window
        if (nextStratumIdx_ < stratumOffsets_.size() && bytePos >= stratumOffsets_[nextStratumIdx_]) {
            activeWindowRem_ = cfg_.windowBytes;
            ++nextStratumIdx_;
            return;
        }

        // 2. Opportunistically open a 512-byte micro-window if a rare regime is below quota
        if (activeWindowRem_ == 0 && bytePos >= cfg_.warmupBytes) {
            if (bucketCounts_[bIdx] < cfg_.minBitsPerBucket) {
                activeWindowRem_ = 512u;
            }
        }
    }

    void appendBit(int bit, const ExpertProbArray& probs, const ContextSnapshot& snap) {
        if (!ofs_.is_open() || activeWindowRem_ == 0 || writtenCount_ >= cfg_.totalTargetBits) {
            return;
        }

        const size_t bIdx = static_cast<size_t>(snap.activeBucket) % NUM_BUCKETS;
        TraceBitRecord rec{};
        rec.trueBit          = static_cast<uint8_t>(bit & 1);
        rec.bitIdx           = snap.bitIdx;
        rec.partialByte      = snap.partialByte;
        rec.activeBucket     = static_cast<uint8_t>(bIdx);
        rec.b1               = snap.b1;
        rec.b2               = snap.b2;
        rec.prevPos          = static_cast<uint8_t>(snap.prevPos);
        rec.wordShape        = static_cast<uint8_t>(snap.wordShape);
        rec.gramFlags        =
            (snap.sentenceStart      ? 0x01u : 0u) |
            (snap.prevWordInPage     ? 0x02u : 0u) |
            (snap.clauseHasVerb      ? 0x04u : 0u) |
            (snap.subjectIsPlural    ? 0x08u : 0u) |
            (snap.inProperNounPhrase ? 0x10u : 0u) |
            (snap.inWikiLinkPipe     ? 0x20u : 0u) |
            (snap.atWordStart        ? 0x40u : 0u) |
            (snap.atDelimiter        ? 0x80u : 0u);
        rec.structFlags      =
            (snap.inXmlTag           ? 0x01u : 0u) |
            (snap.inWikiMarkup       ? 0x02u : 0u) |
            (snap.inEscapeSeq        ? 0x04u : 0u) |
            ((static_cast<uint8_t>(snap.prevCategory)   & 0x07u) << 3) |
            ((static_cast<uint8_t>(snap.infoboxValType) & 0x03u) << 6);
        rec.markupLeadMask   = snap.markupLeadMask;
        rec.prevDelimiter    = snap.prevDelimiter;
        rec.activeExpertMask = snap.activeExpertMask;
        for (size_t e = 0; e < NUM_EXPERTS; ++e) {
            rec.probs[e] = probs[e];
        }

        ofs_.write(reinterpret_cast<const char*>(&rec), sizeof(TraceBitRecord));
        ++writtenCount_;
        ++bucketCounts_[bIdx];

        if (snap.bitIdx == 7 && activeWindowRem_ > 0) {
            --activeWindowRem_;
        }
    }

    bool finalizeWrite() {
        if (!ofs_.is_open()) return false;
        ofs_.seekp(sizeof(uint32_t) * 2u, std::ios::beg);
        ofs_.write(reinterpret_cast<const char*>(&writtenCount_), sizeof(writtenCount_));
        ofs_.write(reinterpret_cast<const char*>(trueBucketBits_.data()), sizeof(trueBucketBits_));
        ofs_.write(reinterpret_cast<const char*>(bucketCounts_.data()), sizeof(bucketCounts_));
        ofs_.close();
        finalizedCount_ = writtenCount_;
        return finalizedCount_ > 0;
    }

    size_t size() const noexcept {
        if (ofs_.is_open()) return static_cast<size_t>(writtenCount_);
        return !records_.empty() ? records_.size() : static_cast<size_t>(finalizedCount_);
    }

    bool loadFromFile(const std::string& path) {
        std::ifstream ifs(path, std::ios::binary);
        if (!ifs) return false;

        uint32_t magic   = 0;
        uint32_t version = 0;
        uint64_t count   = 0;
        ifs.read(reinterpret_cast<char*>(&magic), sizeof(magic));
        ifs.read(reinterpret_cast<char*>(&version), sizeof(version));
        ifs.read(reinterpret_cast<char*>(&count), sizeof(count));
        ifs.read(reinterpret_cast<char*>(trueBucketBits_.data()), sizeof(trueBucketBits_));
        ifs.read(reinterpret_cast<char*>(bucketCounts_.data()), sizeof(bucketCounts_));

        if (!ifs || magic != TRACE_MAGIC || version != TRACE_VERSION || count == 0) {
            return false;
        }

        records_.resize(static_cast<size_t>(count));
        ifs.read(reinterpret_cast<char*>(records_.data()),
                 static_cast<std::streamsize>(count * sizeof(TraceBitRecord)));
        if (!ifs) return false;

        // Compute inverse-frequency importance weights so stratified oversampling
        // optimizes true full-stream BPB without bias
        uint64_t totalTrueBits  = 0;
        uint64_t totalTraceBits = 0;
        for (size_t b = 0; b < NUM_BUCKETS; ++b) {
            totalTrueBits  += trueBucketBits_[b];
            totalTraceBits += bucketCounts_[b];
        }

        for (size_t b = 0; b < NUM_BUCKETS; ++b) {
            if (totalTrueBits > 0 && totalTraceBits > 0 && bucketCounts_[b] > 0) {
                double trueShare  = static_cast<double>(trueBucketBits_[b]) / static_cast<double>(totalTrueBits);
                double traceShare = static_cast<double>(bucketCounts_[b])   / static_cast<double>(totalTraceBits);
                bucketWeights_[b] = (traceShare > 1e-9) ? (trueShare / traceShare) : 1.0;
            } else {
                bucketWeights_[b] = 1.0;
            }
        }
        return true;
    }

    const std::vector<TraceBitRecord>&      records() const noexcept { return records_; }
    const std::array<double, NUM_BUCKETS>&   bucketWeights() const noexcept { return bucketWeights_; }
    const std::array<uint64_t, NUM_BUCKETS>& traceBucketBits() const noexcept { return bucketCounts_; }

private:
    std::ofstream                     ofs_;
    StratifiedTraceConfig             cfg_{};
    std::vector<uint64_t>             stratumOffsets_;
    size_t                            nextStratumIdx_  = 0;
    uint32_t                          activeWindowRem_ = 0;
    uint64_t                          writtenCount_    = 0;
    uint64_t                          finalizedCount_  = 0;
    std::array<uint64_t, NUM_BUCKETS> bucketCounts_{};
    std::array<uint64_t, NUM_BUCKETS> trueBucketBits_{};
    std::array<double, NUM_BUCKETS>   bucketWeights_{};
    std::vector<TraceBitRecord>       records_;
};

// ============================================================================
// BLOCK 3 OF 6: IMPORTANCE-WEIGHTED OFFLINE TRACE REPLAY SIMULATOR
// Replays CoachMixer (DynamicLogitMixer + TeamInteraction + QuatSimplex + APM)
// over a recorded TraceStore with exact v9 grammatical flags.
// ============================================================================
inline double evaluateGenomeBpb(
    const std::vector<TraceBitRecord>& trace,
    const RLKnobGenome& genome,
    const std::array<double, NUM_BUCKETS>& bucketImportanceWeights,
    CoachMixer* reusableMixer = nullptr)
{
    if (trace.empty()) return 8.0;

    CoachMixer localMixer;
    CoachMixer& mixer = reusableMixer ? *reusableMixer : localMixer;
    mixer.reconfigure(genome.buckets, genome.expertGain);
    ContextSnapshot snap{};

    ExpertProbArray rawProbs{};

    double weightedBitsCost = 0.0;
    double totalWeight      = 0.0;

    for (const auto& rec : trace) {
        const size_t bIdx = static_cast<size_t>(rec.activeBucket) % NUM_BUCKETS;
        snap.bitIdx             = rec.bitIdx;
        snap.partialByte        = rec.partialByte;
        snap.activeBucket       = static_cast<Bucket>(bIdx);
        snap.b1                 = rec.b1;
        snap.b2                 = rec.b2;
        snap.prevPos            = static_cast<PosTag>(rec.prevPos);
        snap.wordShape          = static_cast<WordShape>(rec.wordShape);
        snap.sentenceStart      = ((rec.gramFlags & 0x01u) != 0u);
        snap.prevWordInPage     = ((rec.gramFlags & 0x02u) != 0u);
        snap.clauseHasVerb      = ((rec.gramFlags & 0x04u) != 0u);
        snap.subjectIsPlural    = ((rec.gramFlags & 0x08u) != 0u);
        snap.inProperNounPhrase = ((rec.gramFlags & 0x10u) != 0u);
        snap.inWikiLinkPipe     = ((rec.gramFlags & 0x20u) != 0u);
        snap.atWordStart        = ((rec.gramFlags & 0x40u) != 0u);
        snap.atDelimiter        = ((rec.gramFlags & 0x80u) != 0u);
        snap.inXmlTag           = ((rec.structFlags & 0x01u) != 0u);
        snap.inWikiMarkup       = ((rec.structFlags & 0x02u) != 0u);
        snap.inEscapeSeq        = ((rec.structFlags & 0x04u) != 0u);
        snap.prevCategory       = static_cast<WordCategory>((rec.structFlags >> 3) & 0x07u);
        snap.infoboxValType     = static_cast<InfoboxValType>((rec.structFlags >> 6) & 0x03u);
        snap.markupLeadMask     = rec.markupLeadMask;
        snap.prevDelimiter      = rec.prevDelimiter;
        snap.activeExpertMask   = rec.activeExpertMask & genome.bucketMasks[bIdx];

        if (rec.bitIdx == 0) {
            mixer.prepareByte(snap);
        }

        for (size_t e = 0; e < NUM_EXPERTS; ++e) {
            rawProbs[e] = (((snap.activeExpertMask >> e) & 1ULL) != 0ULL) ? rec.probs[e] : PROB_HALF;
        }

        const uint16_t pFinal = mixer.predictAndCalibrate(rawProbs, snap);

        double pTrue = (rec.trueBit != 0)
            ? (static_cast<double>(pFinal) / 4096.0)
            : (static_cast<double>(4096u - pFinal) / 4096.0);
        if (pTrue < 1e-9) pTrue = 1e-9;

        const double w = bucketImportanceWeights[bIdx];
        weightedBitsCost += w * (-std::log2(pTrue));
        totalWeight      += w;

        mixer.update(rec.trueBit, rec.bitIdx);
    }

    return (totalWeight > 0.0) ? (weightedBitsCost / (totalWeight / 8.0)) : 8.0;
}
// ============================================================================
// BLOCK 4 OF 6: CROSS-ENTROPY METHOD (CEM) RL POLICY OPTIMIZER
// Maintains a multivariate diagonal Gaussian distribution over:
//   - 5 stage1LR parameters      [4.0 .. 28.0]
//   - 5 apmBlendAlpha parameters [16.0 .. 112.0]
//   - 33 expertGain multipliers  [0.25 .. 1.75] (initialized at DEFAULT_EXPERT_GAINS)
// Plus Bernoulli gate probabilities over the 5x33 regime switches.
// ============================================================================


class CrossEntropyRLTuner {
public:
    //static constexpr size_t NUM_CONT_DIMS = (NUM_BUCKETS * 2) + NUM_EXPERTS; // 10 + 33 = 43
	 static constexpr size_t NUM_CONT_DIMS = (NUM_BUCKETS * 3) + NUM_EXPERTS; // 15 + 33 = 48 (stage1LR, stage2LR, apmBlendAlpha, gains)

	

    struct Config {
        size_t   generations = 25;
        size_t   population  = 24;
        size_t   eliteCount  = 6;
        float    momentum    = 0.70f;
        uint32_t seed        = 20261128u;
    };

    CrossEntropyRLTuner() {
        resetPolicy();
    }

    void resetPolicy() {
        for (size_t b = 0; b < NUM_BUCKETS; ++b) {
            mean_[b]               = static_cast<float>(DEFAULT_BUCKET_KNOBS[b].stage1LR);
            std_[b]                = 3.5f;
            mean_[NUM_BUCKETS + b] = static_cast<float>(DEFAULT_BUCKET_KNOBS[b].apmBlendAlpha);
            std_[NUM_BUCKETS + b]  = 12.0f;
        }
        for (size_t e = 0; e < NUM_EXPERTS; ++e) {
            mean_[NUM_BUCKETS * 2 + e] = DEFAULT_EXPERT_GAINS[e];
            std_[NUM_BUCKETS * 2 + e]  = 0.18f;
        }
        for (size_t b = 0; b < NUM_BUCKETS; ++b) {
            for (size_t e = 0; e < NUM_EXPERTS; ++e) {
                bool baseOn = ((BUCKET_ACTIVE_MASK[b] >> e) & 1ULL) != 0ULL;
                gateProb_[b][e] = baseOn ? 0.94f : 0.06f;
            }
        }
    }

    RLKnobGenome sampleGenome(std::mt19937& rng, std::array<float, NUM_CONT_DIMS>& rawVec) const {
        RLKnobGenome g{};
        std::normal_distribution<float> norm(0.0f, 1.0f);
        std::uniform_real_distribution<float> unif(0.0f, 1.0f);

        for (size_t d = 0; d < NUM_CONT_DIMS; ++d) {
            rawVec[d] = mean_[d] + std_[d] * norm(rng);
        }

        for (size_t b = 0; b < NUM_BUCKETS; ++b) {
            float lr  = std::clamp(rawVec[b], 4.0f, 28.0f);
            float apm = std::clamp(rawVec[NUM_BUCKETS + b], 16.0f, 112.0f);
            g.buckets[b].stage1LR      = static_cast<uint8_t>(std::lround(lr));
            g.buckets[b].apmBlendAlpha = static_cast<uint8_t>(std::lround(apm));

            uint64_t mask = 0ULL;
            for (size_t e = 0; e < NUM_EXPERTS; ++e) {
                if (unif(rng) < gateProb_[b][e]) {
                    mask |= (1ULL << e);
                }
            }
            // Guarantee Team A Order0..4 stay active so probabilities never degenerate
            mask |= (expertBit(E00_Order0) | expertBit(E01_Order1) | expertBit(E02_Order2) |
                     expertBit(E03_Order3) | expertBit(E04_Order4));
            g.bucketMasks[b] = mask;
        }

        for (size_t e = 0; e < NUM_EXPERTS; ++e) {
            g.expertGain[e] = std::clamp(rawVec[NUM_BUCKETS * 2 + e], 0.25f, 1.75f);
        }
        return g;
    }

private:
    std::array<float, NUM_CONT_DIMS> mean_{};
    std::array<float, NUM_CONT_DIMS> std_{};
    std::array<std::array<float, NUM_EXPERTS>, NUM_BUCKETS> gateProb_{};
};

// ============================================================================
// BLOCK 5 OF 6: CROSS-ENTROPY RL TRAINING LOOP (Importance-Weighted Elite Update)
// Evaluates candidate genomes against baseline DEFAULT_BUCKET_KNOBS +
// DEFAULT_EXPERT_GAINS on the stratified trace, selects top-K elites, and
// updates Gaussian + Bernoulli policies.
// ============================================================================
// ============================================================================
// BLOCK 6 OF 6: EMIT & ATOMICALLY SAVE DISCOVERED RL KNOBS TO HEADER FILE
// ============================================================================
inline void printDiscoveredKnobsCpp(
    const RLKnobGenome& best, std::ostream& out = std::cout, bool standaloneHeader = false)
{
    if (standaloneHeader) {
        out << "#pragma once\n#include \"CoreTypes.hpp\"\n\nnamespace v9plus {\n";
    }
    out << "\n// ============================================================================\n";
    out << "// RL-OPTIMIZED KNOB SETTINGS (Paste into CoreTypes.hpp)\n";
    out << "// ============================================================================\n";
    out << "inline constexpr std::array<BucketTuningKnob, NUM_BUCKETS> RL_BUCKET_KNOBS = {{\n";
    for (size_t b = 0; b < NUM_BUCKETS; ++b) {
        const auto& k = best.buckets[b];
        out << "    { " << static_cast<int>(k.stage1LR)
            << ", " << static_cast<int>(k.stage2LR)
            << ", " << static_cast<int>(k.apmBlendAlpha)
            << ", " << (k.useQuatBoundary ? "true" : "false")
            << " }, // B" << b << ": " << bucketName(static_cast<Bucket>(b)) << "\n";
    }
    out << "}};\n\n";

    out << "inline constexpr std::array<float, NUM_EXPERTS> RL_EXPERT_GAINS = {{\n    ";
    for (size_t e = 0; e < NUM_EXPERTS; ++e) {
        out << best.expertGain[e] << "f";
        if (e + 1 < NUM_EXPERTS) out << ", ";
        if ((e + 1) % 8 == 0 && e + 1 < NUM_EXPERTS) out << "\n    ";
    }
    out << "\n}};\n\n";

    out << "inline constexpr std::array<uint64_t, NUM_BUCKETS> RL_BUCKET_ACTIVE_MASK = {{\n";
    for (size_t b = 0; b < NUM_BUCKETS; ++b) {
        out << "    0x" << std::hex << best.bucketMasks[b] << std::dec
            << "ULL, // B" << b << ": " << bucketName(static_cast<Bucket>(b)) << "\n";
    }
    out << "}};\n";
    out << "// ============================================================================\n";
    if (standaloneHeader) {
        out << "\n} // namespace v9plus\n";
    }
    out.flush();
}

inline bool saveDiscoveredKnobsFile(const RLKnobGenome& best, const std::string& outPath) {
    if (outPath.empty()) return false;
    std::ofstream ofs(outPath, std::ios::binary | std::ios::trunc);
    if (!ofs) return false;
    printDiscoveredKnobsCpp(best, ofs, true);
    ofs.flush();
    return static_cast<bool>(ofs);
}

// ============================================================================
// BLOCK 5 OF 6: CROSS-ENTROPY RL TRAINING LOOP (Zero-Alloc Mixer + Live Save)
// ============================================================================
inline RLKnobGenome runCrossEntropyRLSearch(
    const TraceStore& store,
    const CrossEntropyRLTuner::Config& cfg = CrossEntropyRLTuner::Config{},
    std::ostream& out = std::cout,
    const std::string& autoSavePath = "rl_knobs.hpp")
{
    const auto& trace   = store.records();
    const auto& weights = store.bucketWeights();

    // Single reusable CoachMixer eliminates 12,800 x 3.3MB heap allocations (prevents Gen-60 freeze)
    CoachMixer sharedMixer;

    RLKnobGenome baseline{};
    double bestBpb = evaluateGenomeBpb(trace, baseline, weights, &sharedMixer);
    RLKnobGenome bestGenome = baseline;
    saveDiscoveredKnobsFile(bestGenome, autoSavePath);

    out << "\n================================================================================\n";
    out << "  v9 CROSS-ENTROPY RL KNOB OPTIMIZER (" << cfg.generations << " Gens x "
        << cfg.population << " Candidates)\n";
    out << "================================================================================\n";
    out << "  Trace Size    : " << trace.size() << " bits (" << (trace.size() / 8) << " bytes)\n";
    out << "  Auto-Save     : " << (autoSavePath.empty() ? "disabled" : autoSavePath) << "\n";
    out << "  Baseline BPB  : " << bestBpb << " bpb (importance-weighted)\n\n";
    out.flush();

    std::array<float, CrossEntropyRLTuner::NUM_CONT_DIMS> mean{};
    std::array<float, CrossEntropyRLTuner::NUM_CONT_DIMS> stdDev{};
    std::array<std::array<float, NUM_EXPERTS>, NUM_BUCKETS> gateProb{};

    for (size_t b = 0; b < NUM_BUCKETS; ++b) {
        mean[b]               = static_cast<float>(DEFAULT_BUCKET_KNOBS[b].stage1LR);
        stdDev[b]             = 3.5f;
        mean[NUM_BUCKETS + b] = static_cast<float>(DEFAULT_BUCKET_KNOBS[b].apmBlendAlpha);
        stdDev[NUM_BUCKETS + b] = 12.0f;
        for (size_t e = 0; e < NUM_EXPERTS; ++e) {
            bool on = ((BUCKET_ACTIVE_MASK[b] >> e) & 1ULL) != 0ULL;
            gateProb[b][e] = on ? 0.94f : 0.06f;
        }
    }
    for (size_t e = 0; e < NUM_EXPERTS; ++e) {
        mean[NUM_BUCKETS * 2 + e]   = DEFAULT_EXPERT_GAINS[e];
        stdDev[NUM_BUCKETS * 2 + e] = 0.18f;
    }

    std::mt19937 rng(cfg.seed);
    std::normal_distribution<float> norm(0.0f, 1.0f);
    std::uniform_real_distribution<float> unif(0.0f, 1.0f);

    struct EvalSample {
        double       bpb = 8.0;
        RLKnobGenome genome{};
        std::array<float, CrossEntropyRLTuner::NUM_CONT_DIMS> vec{};
    };

    std::vector<EvalSample> pop(cfg.population);

    for (size_t gen = 0; gen < cfg.generations; ++gen) {
        for (size_t k = 0; k < cfg.population; ++k) {
            if (k == 0) {
                pop[k].genome = bestGenome;
                pop[k].bpb    = bestBpb;
                for (size_t b = 0; b < NUM_BUCKETS; ++b) {
                    pop[k].vec[b]               = static_cast<float>(bestGenome.buckets[b].stage1LR);
                    pop[k].vec[NUM_BUCKETS + b] = static_cast<float>(bestGenome.buckets[b].apmBlendAlpha);
                }
                for (size_t e = 0; e < NUM_EXPERTS; ++e) {
                    pop[k].vec[NUM_BUCKETS * 2 + e] = bestGenome.expertGain[e];
                }
                continue;
            }

            RLKnobGenome g{};
            for (size_t d = 0; d < CrossEntropyRLTuner::NUM_CONT_DIMS; ++d) {
                pop[k].vec[d] = mean[d] + stdDev[d] * norm(rng);
            }
            for (size_t b = 0; b < NUM_BUCKETS; ++b) {
                float lr  = std::clamp(pop[k].vec[b], 4.0f, 28.0f);
                float apm = std::clamp(pop[k].vec[NUM_BUCKETS + b], 16.0f, 112.0f);
                g.buckets[b].stage1LR      = static_cast<uint8_t>(std::lround(lr));
                g.buckets[b].apmBlendAlpha = static_cast<uint8_t>(std::lround(apm));

                uint64_t mask = 0ULL;
                for (size_t e = 0; e < NUM_EXPERTS; ++e) {
                    if (unif(rng) < gateProb[b][e]) mask |= (1ULL << e);
                }
                mask |= (expertBit(E00_Order0) | expertBit(E01_Order1) | expertBit(E02_Order2) |
                         expertBit(E03_Order3) | expertBit(E04_Order4));
                g.bucketMasks[b] = mask;
            }
            for (size_t e = 0; e < NUM_EXPERTS; ++e) {
                g.expertGain[e] = std::clamp(pop[k].vec[NUM_BUCKETS * 2 + e], 0.25f, 1.75f);
            }

            pop[k].genome = g;
            pop[k].bpb    = evaluateGenomeBpb(trace, g, weights, &sharedMixer);
        }

        std::sort(pop.begin(), pop.end(), [](const EvalSample& a, const EvalSample& b) {
            return a.bpb < b.bpb;
        });

        bool improved = false;
        if (pop[0].bpb < bestBpb) {
            bestBpb    = pop[0].bpb;
            bestGenome = pop[0].genome;
            saveDiscoveredKnobsFile(bestGenome, autoSavePath);
            improved   = true;
        }

        const size_t E = std::min<size_t>(cfg.eliteCount, cfg.population);
        for (size_t d = 0; d < CrossEntropyRLTuner::NUM_CONT_DIMS; ++d) {
            float sum = 0.0f;
            for (size_t i = 0; i < E; ++i) sum += pop[i].vec[d];
            float eliteMean = sum / static_cast<float>(E);

            float var = 0.0f;
            for (size_t i = 0; i < E; ++i) {
                float diff = pop[i].vec[d] - eliteMean;
                var += diff * diff;
            }
            float eliteStd = std::sqrt(var / static_cast<float>(E)) + 0.12f;

            mean[d]   = cfg.momentum * eliteMean + (1.0f - cfg.momentum) * mean[d];
            stdDev[d] = cfg.momentum * eliteStd  + (1.0f - cfg.momentum) * stdDev[d];
        }

        for (size_t b = 0; b < NUM_BUCKETS; ++b) {
            for (size_t e = 0; e < NUM_EXPERTS; ++e) {
                float hits = 0.0f;
                for (size_t i = 0; i < E; ++i) {
                    if (((pop[i].genome.bucketMasks[b] >> e) & 1ULL) != 0ULL) hits += 1.0f;
                }
                float targetP = std::clamp(hits / static_cast<float>(E), 0.05f, 0.95f);
                gateProb[b][e] = cfg.momentum * targetP + (1.0f - cfg.momentum) * gateProb[b][e];
            }
        }

        out << "  Gen " << (gen + 1) << "/" << cfg.generations
            << " | GenBest: " << pop[0].bpb << " bpb | GlobalBest: " << bestBpb << " bpb"
            << (improved ? " [SAVED]" : "") << "\n";
        out.flush();
    }

    return bestGenome;
}

} // namespace v9plus
