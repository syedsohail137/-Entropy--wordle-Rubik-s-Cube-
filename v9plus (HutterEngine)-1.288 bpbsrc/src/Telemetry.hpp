#pragma once

#include "CoreTypes.hpp"
#include <iostream>
#include <iomanip>
#include <vector>
#include <array>
#include <algorithm>
#include <numeric>
#include <cstdio>
#include <cstdint>

namespace v9plus {

// ============================================================================
// v9 EXPERT & TEAM METADATA REGISTRIES (33 Specialists: E00..E32)
// ============================================================================
inline const char* expertName(int id) noexcept {
    switch (id) {
        case E00_Order0:          return "E00_Order0";
        case E01_Order1:          return "E01_Order1";
        case E02_Order2:          return "E02_Order2";
        case E03_Order3:          return "E03_Order3";
        case E04_Order4:          return "E04_Order4";
        case E05_Order5:          return "E05_Order5";
        case E06_Order6:          return "E06_Order6";
        case E07_Order7:          return "E07_Order7";
        case E08_Order8:          return "E08_Order8";
        case E09_Order9:          return "E09_Order9";
        case E10_Gap13:           return "E10_Gap13";
        case E11_Gap14:           return "E11_Gap14";
        case E12_Gap25:           return "E12_Gap25";
        case E13_Indir1:          return "E13_Indir1";
        case E14_Indir2:          return "E14_Indir2";
        case E15_Word1_Prefix:    return "E15_Word1_Prefix";
        case E16_Word2_Bigram:    return "E16_Word2_Bigram";
        case E17_POS_Tag:         return "E17_POS_Tag";
        case E18_WordShape:       return "E18_WordShape";
        case E19_SyntaxFSM:       return "E19_SyntaxFSM";
        case E20_BuckwStem1:      return "E20_BuckwStem1";
        case E21_BuckwStem2:      return "E21_BuckwStem2";
        case E22_MorphAffixRole:  return "E22_MorphAffixRole";
        case E23_Phonotactic:     return "E23_Phonotactic";
        case E24_MultiMatch:      return "E24_MultiMatch";
        case E25_ColStruct:       return "E25_ColStruct";
        case E26_NumChrono:       return "E26_NumChrono";
        case E27_LocalBurst:      return "E27_LocalBurst";
        case E28_PPMD:            return "E28_PPMD";
        case E29_OnlineLexicon:   return "E29_OnlineLexicon";
        case E30_Utf8Codepoint:   return "E30_Utf8Codepoint";
        case E31_WpmeMorph:       return "E31_WpmeMorph";
        case E32_WordBigramCache: return "E32_WordBigramCache";
        default:                  return "UNKNOWN_EXPERT";
    }
}

inline const char* expertTeamName(int id) noexcept {
    if (id <= E12_Gap25)                          return "TeamA_NGram";
    if (id == E13_Indir1 || id == E14_Indir2 ||
        id == E24_MultiMatch)                     return "TeamB_DeepMatch";
    if ((id >= E15_Word1_Prefix &&
         id <= E19_SyntaxFSM) ||
        id == E32_WordBigramCache)                return "TeamC_Syntax";
    if ((id >= E20_BuckwStem1 &&
         id <= E23_Phonotactic) ||
        id == E29_OnlineLexicon ||
        id == E30_Utf8Codepoint ||
        id == E31_WpmeMorph)                      return "TeamD_LexMorph";
    return "TeamE_StructFeed";
}
// ============================================================================
// RUN BENCHMARK SUMMARY & v9 TELEMETRY REPORTER
// ============================================================================
struct RunMetrics {
    size_t   rawBytes        = 0;
    size_t   compressedBytes = 0;
    double   encodeSec       = 0.0;
    double   decodeSec       = 0.0;
    bool     roundTripExact  = false;
    uint32_t trieNodes       = 0;
    uint64_t trieWords       = 0;

    double overallBpb() const noexcept {
        return (rawBytes > 0)
            ? (static_cast<double>(compressedBytes) * 8.0) / static_cast<double>(rawBytes)
            : 0.0;
    }

    double compressionRatio() const noexcept {
        return (compressedBytes > 0)
            ? static_cast<double>(rawBytes) / static_cast<double>(compressedBytes)
            : 0.0;
    }

    double encodeKBps() const noexcept {
        return (encodeSec > 0.0) ? (static_cast<double>(rawBytes) / 1024.0) / encodeSec : 0.0;
    }

    double decodeKBps() const noexcept {
        return (decodeSec > 0.0) ? (static_cast<double>(rawBytes) / 1024.0) / decodeSec : 0.0;
    }
};

class TelemetryReporter {
public:
    // Prints complete v9 benchmark report: Summary, 7-Bucket Table, Team Rollup & Ranked Leaderboard
    static void printFullReport(
        const SquadTelemetrySnapshot& snap,
        const RunMetrics& metrics,
        std::ostream& out = std::cout);

private:
    static void printSummaryHeader(const RunMetrics& m, std::ostream& out);
    static void printBucketBreakdown(const SquadTelemetrySnapshot& snap, std::ostream& out);
    static void printTeamRollup(const SquadTelemetrySnapshot& snap, std::ostream& out);
    static void printExpertLeaderboard(const SquadTelemetrySnapshot& snap, std::ostream& out);
};
// ============================================================================
// SUB-FUNCTION: RUN SUMMARY BANNER & THROUGHPUT METRICS
// ============================================================================
inline void TelemetryReporter::printSummaryHeader(const RunMetrics& m, std::ostream& out) {
    out << "\n================================================================================\n";
    out << "  v9 RE-WEIGHTED CHAMPIONSHIP SQUAD BENCHMARK REPORT (33 Specialists / 7 Regimes)\n";
    out << "================================================================================\n";

    char buf[1024];
    std::snprintf(buf, sizeof(buf),
        "  Raw Size        : %zu bytes (%.2f MB)\n"
        "  Compressed Size : %zu bytes\n"
        "  Compression     : %.4f bpb  (%.2fx ratio)\n"
        "  Throughput      : Encode %.2f KB/s (%.2fs) | Decode %.2f KB/s (%.2fs)\n"
        "  Online Lexicon  : %u trie nodes | %llu words tracked\n"
        "  Verification    : %s\n",
        m.rawBytes, static_cast<double>(m.rawBytes) / (1024.0 * 1024.0),
        m.compressedBytes,
        m.overallBpb(), m.compressionRatio(),
        m.encodeKBps(), m.encodeSec, m.decodeKBps(), m.decodeSec,
        m.trieNodes, static_cast<unsigned long long>(m.trieWords),
        m.roundTripExact ? "PASS (100% Bit-Exact Lossless)" : "FAIL (Mismatch Detected)");
    out << buf;
}
// ============================================================================
// SUB-FUNCTION: 5-BUCKET REGIME SHARE & SHANNON BPB BREAKDOWN
// ============================================================================
inline void TelemetryReporter::printBucketBreakdown(
    const SquadTelemetrySnapshot& snap, std::ostream& out)
{
    uint64_t totalBits = 0;
    double   totalCost = 0.0;
    for (int b = 0; b < NUM_BUCKETS; ++b) {
        totalBits += snap.buckets[b].bitsProcessed;
        totalCost += snap.buckets[b].totalBitsCost;
    }

    out << "\n--------------------------------------------------------------------------------\n";
    out << "  5-REGIME BUCKET BREAKDOWN\n";
    out << "--------------------------------------------------------------------------------\n";
    out << "  ID  Bucket        Share (%)     Bytes        Avg BPB     Total Bits Cost\n";
    out << "  ------------------------------------------------------------------------------\n";

    char row[256];
    for (int b = 0; b < NUM_BUCKETS; ++b) {
        const auto& bt = snap.buckets[b];
        double sharePct = (totalBits > 0)
            ? (100.0 * static_cast<double>(bt.bitsProcessed) / static_cast<double>(totalBits))
            : 0.0;
        uint64_t approxBytes = bt.bitsProcessed / 8u;

        std::snprintf(row, sizeof(row),
            "  B%-2d %-12s  %7.2f%%   %9llu     %7.4f     %12.1f\n",
            b, bucketName(static_cast<Bucket>(b)),
            sharePct,
            static_cast<unsigned long long>(approxBytes),
            bt.avgBpb(),
            bt.totalBitsCost);
        out << row;
    }

    double estOverallBpb = (totalBits > 0)
        ? (totalCost / (static_cast<double>(totalBits) / 8.0))
        : 0.0;
    std::snprintf(row, sizeof(row),
        "  ------------------------------------------------------------------------------\n"
        "  TOTAL             100.00%%   %9llu     %7.4f     %12.1f\n",
        static_cast<unsigned long long>(totalBits / 8u),
        estOverallBpb,
        totalCost);
    out << row;
}
// ============================================================================
// SUB-FUNCTION: 5-TEAM FUNCTIONAL SQUAD ROLLUP (33 Specialists)
// ============================================================================
inline void TelemetryReporter::printTeamRollup(
    const SquadTelemetrySnapshot& snap, std::ostream& out)
{
    struct TeamAgg {
        const char* name       = "";
        uint64_t    activeBits = 0;
        uint64_t    firedBits  = 0;
        double      netLogit   = 0.0;
    };

    std::array<TeamAgg, NUM_TEAMS> teams = {{
        { "TeamA_NGram (E00..E12)",          0, 0, 0.0 },
        { "TeamB_DeepMatch (E13..14,24)",    0, 0, 0.0 },
        { "TeamC_Syntax (E15..19,32)",       0, 0, 0.0 },
        { "TeamD_LexMorph (E20..23,29..31)", 0, 0, 0.0 },
        { "TeamE_StructFeed (E25..E28)",     0, 0, 0.0 }
    }};

    for (int e = 0; e < NUM_EXPERTS; ++e) {
        int tIdx = 4;
        if (e <= E12_Gap25)                                                tIdx = 0;
        else if (e == E13_Indir1 || e == E14_Indir2 || e == E24_MultiMatch)tIdx = 1;
        else if ((e >= E15_Word1_Prefix && e <= E19_SyntaxFSM) ||
                 e == E32_WordBigramCache)                                 tIdx = 2;
        else if ((e >= E20_BuckwStem1 && e <= E23_Phonotactic) ||
                 e == E29_OnlineLexicon || e == E30_Utf8Codepoint ||
                 e == E31_WpmeMorph)                                       tIdx = 3;

        teams[tIdx].activeBits += snap.experts[e].activeBits;
        teams[tIdx].firedBits  += snap.experts[e].nonNeutralBits;
        teams[tIdx].netLogit   += snap.experts[e].netLogitGain;
    }

    out << "\n--------------------------------------------------------------------------------\n";
    out << "  5-TEAM FUNCTIONAL SQUAD CONTRIBUTION\n";
    out << "--------------------------------------------------------------------------------\n";
    out << "  Functional Team                 Fire Rate (%)   Avg Net Logit/Bit\n";
    out << "  ------------------------------------------------------------------------------\n";

    char row[256];
    for (int t = 0; t < NUM_TEAMS; ++t) {
        double firePct = (teams[t].activeBits > 0)
            ? (100.0 * static_cast<double>(teams[t].firedBits) / static_cast<double>(teams[t].activeBits))
            : 0.0;
        double avgNet = (teams[t].activeBits > 0)
            ? (teams[t].netLogit / static_cast<double>(teams[t].activeBits))
            : 0.0;

        std::snprintf(row, sizeof(row),
            "  %-32s %10.2f%%     %+12.5f\n",
            teams[t].name, firePct, avgNet);
        out << row;
    }
}
// ============================================================================
// SUB-FUNCTIONS: RANKED 33-SPECIALIST LEADERBOARD & MASTER REPORT DISPATCHER
// ============================================================================
inline void TelemetryReporter::printExpertLeaderboard(
    const SquadTelemetrySnapshot& snap, std::ostream& out)
{
    std::array<int, NUM_EXPERTS> order{};
    std::iota(order.begin(), order.end(), 0);

    std::sort(order.begin(), order.end(), [&](int a, int b) {
        double ga = (snap.experts[a].activeBits > 0)
            ? (snap.experts[a].netLogitGain / static_cast<double>(snap.experts[a].activeBits))
            : -1e9;
        double gb = (snap.experts[b].activeBits > 0)
            ? (snap.experts[b].netLogitGain / static_cast<double>(snap.experts[b].activeBits))
            : -1e9;
        return ga > gb;
    });

    out << "\n--------------------------------------------------------------------------------\n";
    out << "  33-SPECIALIST NET LOGIT/BIT LEADERBOARD (Ranked Highest -> Lowest)\n";
    out << "--------------------------------------------------------------------------------\n";
    out << "  Rank  Expert               Team              Active (%)  Fire (%)   Net Logit/Bit\n";
    out << "  ------------------------------------------------------------------------------\n";

    uint64_t totalStreamBits = 0;
    for (int b = 0; b < NUM_BUCKETS; ++b) {
        totalStreamBits += snap.buckets[b].bitsProcessed;
    }

    char row[256];
    for (int rank = 0; rank < NUM_EXPERTS; ++rank) {
        int e = order[rank];
        const auto& ex = snap.experts[e];

        double activePct = (totalStreamBits > 0)
            ? (100.0 * static_cast<double>(ex.activeBits) / static_cast<double>(totalStreamBits))
            : 0.0;
        double firePct = (ex.activeBits > 0)
            ? (100.0 * static_cast<double>(ex.nonNeutralBits) / static_cast<double>(ex.activeBits))
            : 0.0;
        double netPerBit = (ex.activeBits > 0)
            ? (ex.netLogitGain / static_cast<double>(ex.activeBits))
            : 0.0;

        std::snprintf(row, sizeof(row),
            "  #%-3d  %-19s  %-16s  %8.2f%%  %7.2f%%     %+11.5f\n",
            rank + 1,
            expertName(e),
            expertTeamName(e),
            activePct,
            firePct,
            netPerBit);
        out << row;
    }
    out << "================================================================================\n\n";
}

inline void TelemetryReporter::printFullReport(
    const SquadTelemetrySnapshot& snap,
    const RunMetrics& metrics,
    std::ostream& out)
{
    printSummaryHeader(metrics, out);
    printBucketBreakdown(snap, out);
    printTeamRollup(snap, out);
    printExpertLeaderboard(snap, out);
}

} // namespace v9plus
