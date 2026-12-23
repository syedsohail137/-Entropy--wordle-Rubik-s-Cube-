// ============================================================================
// BLOCK 1 OF 6: INCLUDES, v9 ARCHIVE HEADER & CLI OPTIONS
// ============================================================================
#include "HutterEngine.hpp"
#include "WikiPreTransform.hpp"
#include "Telemetry.hpp"
#include "TraceRLOptimizer.hpp"

#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <array>
#include <chrono>
#include <cstring>
#include <cstdlib>

using namespace v9plus;

#pragma pack(push, 1)
struct V10ArchiveHeader {
    std::array<char, 4> magic = {{ 'V', '1', '0', 'W' }};
    uint32_t            version         = 11;
    uint64_t            originalSize    = 0;
    uint64_t            transformedSize = 0;
};
#pragma pack(pop)

enum class RunMode {
    BENCHMARK,
    COMPRESS,
    DECOMPRESS,
    RECORD_TRACE,
    RL_TUNE
};

struct CliOptions {
    RunMode     mode            = RunMode::BENCHMARK;
    std::string inputPath;
    std::string outputPath;
    uint8_t     order1FastShift = 5;
    uint8_t     minBurstHits    = 2;
    uint8_t     minMultiMatch   = 4;
    bool        enableLangMask  = true;
    size_t      rlGens          = 25;
    size_t      rlPop           = 24;
};

// ============================================================================
// BLOCK 2 OF 6: USAGE BANNER & CLI ARGUMENT PARSER
// ============================================================================
inline void printUsage(const char* progName) {
    std::cout
        << "v9 Championship Squad Lossless Compressor (33 Specialists / 7 Regimes)\n"
        << "Usage:\n"
        << "  " << progName << " bench <input_file> [output.v9p] [options]\n"
        << "  " << progName << " -c <input_file> <output.v9p> [options]\n"
        << "  " << progName << " -d <input.v9p> <restored_file>\n"
        << "  " << progName << " --record-trace <input_file> <trace.v10t> [options]\n"
        << "  " << progName << " --rl-tune <trace.v10t> [rl_knobs.hpp] [--gens N] [--pop M]\n\n"
        << "  --order1-shift <2..8>   Stabilization fast-shift for E01_Order1 (default: 5)\n"
        << "  --min-burst <1..8>      Minimum 64KB bigram hits before E27 fires (default: 2)\n"
        << "  --min-match <3..12>     Minimum MID_WRD match length for E24 (default: 4)\n"
        << "  --no-lang-mask          Disable hard bit-level UTF-8/ISO-8601 language mask\n"
        << "  --gens <N>              RL Cross-Entropy generations (default: 25)\n"
        << "  --pop <M>               RL candidates per generation (default: 24)\n";
}

inline bool parseArgs(int argc, char** argv, CliOptions& opts) {
    if (argc < 2) return false;

    std::vector<std::string> positional;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "-h" || arg == "--help") {
            return false;
        } else if (arg == "bench" || arg == "--bench") {
            opts.mode = RunMode::BENCHMARK;
        } else if (arg == "-c" || arg == "--compress") {
            opts.mode = RunMode::COMPRESS;
        } else if (arg == "-d" || arg == "--decompress") {
            opts.mode = RunMode::DECOMPRESS;
        } else if (arg == "--record-trace") {
            opts.mode = RunMode::RECORD_TRACE;
        } else if (arg == "--rl-tune") {
            opts.mode = RunMode::RL_TUNE;
        } else if (arg == "--no-lang-mask") {
            opts.enableLangMask = false;
        } else if (arg == "--order1-shift" && i + 1 < argc) {
            opts.order1FastShift = static_cast<uint8_t>(std::atoi(argv[++i]));
        } else if (arg == "--min-burst" && i + 1 < argc) {
            opts.minBurstHits = static_cast<uint8_t>(std::atoi(argv[++i]));
        } else if (arg == "--min-match" && i + 1 < argc) {
            opts.minMultiMatch = static_cast<uint8_t>(std::atoi(argv[++i]));
        } else if (arg == "--gens" && i + 1 < argc) {
            opts.rlGens = static_cast<size_t>(std::max(1, std::atoi(argv[++i])));
        } else if (arg == "--pop" && i + 1 < argc) {
            opts.rlPop = static_cast<size_t>(std::max(4, std::atoi(argv[++i])));
        } else if (!arg.empty() && arg.front() == '-') {
            std::cerr << "Unknown option: " << arg << "\n";
            return false;
        } else {
            positional.push_back(arg);
        }
    }

    if (positional.empty()) return false;
    opts.inputPath = positional.front();
    if (positional.size() >= 2) {
        opts.outputPath = positional[1];
    } else if (opts.mode == RunMode::COMPRESS) {
        opts.outputPath = opts.inputPath + ".v9p";
    } else if (opts.mode == RunMode::DECOMPRESS) {
        opts.outputPath = opts.inputPath + ".out";
    } else if (opts.mode == RunMode::RECORD_TRACE) {
        opts.outputPath = opts.inputPath + ".v10t";
    } else if (opts.mode == RunMode::RL_TUNE) {
        opts.outputPath = "rl_knobs.hpp";
    }
    return true;

}
// ============================================================================
// BLOCK 3 OF 6: BINARY FILE I/O HELPERS
// ============================================================================
inline bool readFileBytes(const std::string& path, std::vector<uint8_t>& out) {
    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    if (!ifs) return false;

    std::streamsize fileSize = ifs.tellg();
    if (fileSize < 0) return false;

    out.resize(static_cast<size_t>(fileSize));
    ifs.seekg(0, std::ios::beg);
    if (fileSize > 0) {
        ifs.read(reinterpret_cast<char*>(out.data()), fileSize);
    }
    return static_cast<bool>(ifs);
}

inline bool writeFileBytes(const std::string& path, const uint8_t* data, size_t size) {
    std::ofstream ofs(path, std::ios::binary);
    if (!ofs) return false;
    if (size > 0) {
        ofs.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(size));
    }
    return static_cast<bool>(ofs);
}

// ============================================================================
// BLOCK 4 OF 6: STANDALONE COMPRESS & DECOMPRESS MODES
// ============================================================================
inline int runCompressMode(const CliOptions& opts, const SquadTuningKnobs& knobs) {
    std::vector<uint8_t> rawData;
    if (!readFileBytes(opts.inputPath, rawData)) {
        std::cerr << "Error: Cannot read input file: " << opts.inputPath << "\n";
        return 1;
    }

    HutterEngine engine(knobs);
    auto t0 = std::chrono::steady_clock::now();
    std::vector<uint8_t> transformed = WikiPreTransform::forward(rawData.data(), rawData.size());
    std::vector<uint8_t> payload     = engine.compress(transformed.data(), transformed.size());
    auto t1 = std::chrono::steady_clock::now();

    V10ArchiveHeader hdr{};
    hdr.originalSize    = static_cast<uint64_t>(rawData.size());
    hdr.transformedSize = static_cast<uint64_t>(transformed.size());

    std::vector<uint8_t> archive(sizeof(V10ArchiveHeader) + payload.size());
    std::memcpy(archive.data(), &hdr, sizeof(V10ArchiveHeader));
    if (!payload.empty()) {
        std::memcpy(archive.data() + sizeof(V10ArchiveHeader), payload.data(), payload.size());
    }

    if (!writeFileBytes(opts.outputPath, archive.data(), archive.size())) {
        std::cerr << "Error: Cannot write archive file: " << opts.outputPath << "\n";
        return 1;
    }

    double sec = std::chrono::duration<double>(t1 - t0).count();
    double bpb = (rawData.empty()) ? 0.0
        : (static_cast<double>(archive.size()) * 8.0) / static_cast<double>(rawData.size());

    std::cout << "[v9 Compress] " << rawData.size() << " B -> " << archive.size()
              << " B (" << bpb << " bpb) in " << sec << "s\n";
    return 0;
}

inline int runDecompressMode(const CliOptions& opts) {
    std::vector<uint8_t> archive;
    if (!readFileBytes(opts.inputPath, archive) || archive.size() < sizeof(V10ArchiveHeader)) {
        std::cerr << "Error: Invalid or unreadable archive: " << opts.inputPath << "\n";
        return 1;
    }

    V10ArchiveHeader hdr{};
    std::memcpy(&hdr, archive.data(), sizeof(V10ArchiveHeader));
    if (std::memcmp(hdr.magic.data(), "V10W", 4) != 0 || hdr.version != 11) {
        std::cerr << "Error: Unsupported archive magic/version.\n";
        return 1;
    }

    const uint8_t* payloadPtr  = archive.data() + sizeof(V10ArchiveHeader);
    const size_t   payloadSize = archive.size() - sizeof(V10ArchiveHeader);

    HutterEngine engine;
    engine.setTelemetryEnabled(false);

    auto t0 = std::chrono::steady_clock::now();
    std::vector<uint8_t> decTrans = engine.decompress(
        payloadPtr, payloadSize, static_cast<size_t>(hdr.transformedSize));
    std::vector<uint8_t> restored = WikiPreTransform::inverse(decTrans.data(), decTrans.size());
    auto t1 = std::chrono::steady_clock::now();

    if (restored.size() != static_cast<size_t>(hdr.originalSize)) {
        std::cerr << "Error: PreTransform inverse size mismatch.\n";
        return 2;
    }

    if (!writeFileBytes(opts.outputPath, restored.data(), restored.size())) {
        std::cerr << "Error: Cannot write restored file: " << opts.outputPath << "\n";
        return 1;
    }

    double sec = std::chrono::duration<double>(t1 - t0).count();
    std::cout << "[v9 Decompress] Restored " << restored.size()
              << " B in " << sec << "s\n";
    return 0;
}
// ============================================================================
// BLOCK 5 OF 6: FULL ROUND-TRIP BENCHMARK & STRATIFIED TRACE RECORDING MODES
// ============================================================================
inline int runBenchmarkMode(const CliOptions& opts, const SquadTuningKnobs& knobs) {
    std::vector<uint8_t> rawData;
    if (!readFileBytes(opts.inputPath, rawData)) {
        std::cerr << "Error: Cannot read benchmark file: " << opts.inputPath << "\n";
        return 1;
    }

    HutterEngine engine(knobs);

    // 1. Pre-transform & compress
    auto tEnc0 = std::chrono::steady_clock::now();
    std::vector<uint8_t> transformed = WikiPreTransform::forward(rawData.data(), rawData.size());
    std::vector<uint8_t> payload     = engine.compress(transformed.data(), transformed.size());
    auto tEnc1 = std::chrono::steady_clock::now();

    SquadTelemetrySnapshot encTelemetry = engine.telemetry();
    uint32_t nodes = engine.trieNodes();
    uint64_t words = engine.trieWords();

    const double foldPct = rawData.empty() ? 0.0
        : 100.0 * (1.0 - static_cast<double>(transformed.size()) / static_cast<double>(rawData.size()));
    std::cout << "[WikiPreTransform] " << rawData.size() << " B -> "
              << transformed.size() << " B (" << foldPct << "% fold)\n";

    if (!opts.outputPath.empty()) {
        V10ArchiveHeader hdr{};
        hdr.originalSize    = static_cast<uint64_t>(rawData.size());
        hdr.transformedSize = static_cast<uint64_t>(transformed.size());
        std::vector<uint8_t> archive(sizeof(V10ArchiveHeader) + payload.size());
        std::memcpy(archive.data(), &hdr, sizeof(V10ArchiveHeader));
        if (!payload.empty()) {
            std::memcpy(archive.data() + sizeof(V10ArchiveHeader), payload.data(), payload.size());
        }
        writeFileBytes(opts.outputPath, archive.data(), archive.size());
    }

    // 2. Decompress & inverse pre-transform for 100% bit-exact lossless check
    engine.setTelemetryEnabled(false);
    auto tDec0 = std::chrono::steady_clock::now();
    std::vector<uint8_t> decTrans = engine.decompress(
        payload.data(), payload.size(), transformed.size());
    std::vector<uint8_t> restored = WikiPreTransform::inverse(decTrans.data(), decTrans.size());
    auto tDec1 = std::chrono::steady_clock::now();

    bool exact = (restored.size() == rawData.size()) &&
                 (rawData.empty() || std::memcmp(restored.data(), rawData.data(), rawData.size()) == 0);

    RunMetrics metrics{};
    metrics.rawBytes        = rawData.size();
    metrics.compressedBytes = payload.size();
    metrics.encodeSec       = std::chrono::duration<double>(tEnc1 - tEnc0).count();
    metrics.decodeSec       = std::chrono::duration<double>(tDec1 - tDec0).count();
    metrics.roundTripExact  = exact;
    metrics.trieNodes       = nodes;
    metrics.trieWords       = words;

    std::cout << "[v9] Running benchmark on " << opts.inputPath
              << " (" << rawData.size() << " bytes)...\n";
    TelemetryReporter::printFullReport(encTelemetry, metrics, std::cout);

    return exact ? 0 : 2;
}

inline int runRecordTraceMode(const CliOptions& opts, const SquadTuningKnobs& knobs) {
    std::vector<uint8_t> rawData;
    if (!readFileBytes(opts.inputPath, rawData)) {
        std::cerr << "Error: Cannot read trace input file: " << opts.inputPath << "\n";
        return 1;
    }

    std::vector<uint8_t> transformed = WikiPreTransform::forward(rawData.data(), rawData.size());
    std::cout << "[v9 Trace] Recording stratified multi-offset 33-specialist trace on "
              << opts.inputPath << " (" << rawData.size() << " B raw -> "
              << transformed.size() << " B transformed)...\n";

    HutterEngine engine(knobs);
    engine.setTelemetryEnabled(false);

    TraceStore store;
    StratifiedTraceConfig traceCfg{};
    if (!store.openForWriteStratified(opts.outputPath, transformed.size(), traceCfg)) {
        std::cerr << "Error: Cannot open trace file for writing: " << opts.outputPath << "\n";
        return 1;
    }
    engine.setTraceRecorder(&store);

    auto t0 = std::chrono::steady_clock::now();
    std::vector<uint8_t> payload = engine.compress(transformed.data(), transformed.size());
    auto t1 = std::chrono::steady_clock::now();

    if (!store.finalizeWrite()) {
        std::cerr << "Error: Failed to finalize trace file: " << opts.outputPath << "\n";
        return 1;
    }

    double sec = std::chrono::duration<double>(t1 - t0).count();
    std::cout << "[v9 Trace] Saved " << store.size() << " stratified bit records ("
              << (store.size() * sizeof(TraceBitRecord)) / (1024 * 1024)
              << " MB) to " << opts.outputPath << " in " << sec << "s\n";
    (void)payload;
    return 0;
}

// ============================================================================
// BLOCK 6 OF 6: OFFLINE CROSS-ENTROPY RL KNOB OPTIMIZER & MAIN ENTRY POINT
// ============================================================================
inline int runRLTuneMode(const CliOptions& opts) {
    TraceStore store;
    std::cout << "[v9 RL] Loading stratified trace file: " << opts.inputPath << "...\n";
    std::cout.flush();
    if (!store.loadFromFile(opts.inputPath)) {
        std::cerr << "Error: Invalid or unreadable trace file: " << opts.inputPath << "\n";
        return 1;
    }

    CrossEntropyRLTuner::Config cfg{};
    cfg.generations = opts.rlGens;
    cfg.population  = opts.rlPop;
    cfg.eliteCount  = std::max<size_t>(2, opts.rlPop / 4);

    const std::string outHeader = opts.outputPath.empty() ? "rl_knobs.hpp" : opts.outputPath;
    RLKnobGenome best = runCrossEntropyRLSearch(store, cfg, std::cout, outHeader);
    saveDiscoveredKnobsFile(best, outHeader);
    printDiscoveredKnobsCpp(best, std::cout, false);
    std::cout << "[v9 RL] Finalized RL header saved to: " << outHeader << "\n";
    std::cout.flush();
    return 0;
}


int main(int argc, char** argv) {
    std::ios::sync_with_stdio(false);

    if (!verifyArithmeticCoderRoundTrip()) {
        std::cerr << "FATAL: ArithmeticCoder startup self-test failed!\n";
        return 99;
    }
    const char* sampleWiki = "<page>\n    <title>Test\xFE</title>\n    <text xml:space=\"preserve\">The history of the United States</text>\n  </page>\n";
    if (!verifyWikiPreTransformRoundTrip(reinterpret_cast<const uint8_t*>(sampleWiki), std::strlen(sampleWiki))) {
        std::cerr << "FATAL: WikiPreTransform startup self-test failed!\n";
        return 98;
    }

    CliOptions opts{};
    if (!parseArgs(argc, argv, opts)) {
        const size_t progIdx = 0;
        printUsage((argc > 0 && argv[progIdx]) ? argv[progIdx] : "v9plus");
        return 1;
    }

    SquadTuningKnobs knobs{};
    knobs.order1FastShift = opts.order1FastShift;
    knobs.minBurstHits    = opts.minBurstHits;
    knobs.minMultiMatch   = opts.minMultiMatch;
    knobs.enableLangMask  = opts.enableLangMask;

    switch (opts.mode) {
        case RunMode::BENCHMARK:
            return runBenchmarkMode(opts, knobs);
        case RunMode::COMPRESS:
            return runCompressMode(opts, knobs);
        case RunMode::DECOMPRESS:
            return runDecompressMode(opts);
        case RunMode::RECORD_TRACE:
            return runRecordTraceMode(opts, knobs);
        case RunMode::RL_TUNE:
            return runRLTuneMode(opts);
    }
    return 0;
}
