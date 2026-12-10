# v9plus (HutterEngine)

**Experimental bit-level, context-mixing lossless compression engine** written in C++20. The project combines a deterministic pre-transform, byte- and word-context models, specialist predictors, probability mixing, and arithmetic coding. The implementation uses AVX2 when available in the target build.

> [!NOTE]
> The benchmark below is the result reported by this project for the stated input and machine. Compression ratio and throughput depend on the corpus, compiler, build flags, and hardware. Re-run the benchmark to verify results in your environment.

## Reported benchmark

**Corpus:** enwik9 — 1,000,000,000 bytes  
**Machine:** Intel Core i5-6300U @ 2.40 GHz, 8 GB RAM

| Metric | Reported result |
|---|---:|
| Raw input | 1,000,000,000 bytes (953.67 MB) |
| Pre-transformed input | 911,213,660 bytes (8.87863% structural fold) |
| Compressed payload | 161,715,391 bytes |
| Compression rate | **1.2937 bits per byte (bpb)**; 6.18× ratio |
| Encode throughput | 25.82 KB/s (37,827.34 s total; 23.53 KB/s post-transform) |
| Decode throughput | 26.71 KB/s (36,556.33 s total; 24.34 KB/s post-transform) |
| Online lexicon | 4,500,000 trie nodes; 127,855,161 words tracked |
| Round-trip verification | PASS — reported bit-exact lossless round-trip |

## Processing pipeline

The encoder and decoder process each transformed byte as eight sequential bit decisions, from most-significant to least-significant bit.

```text
Input corpus
  → WikiPreTransform and byte-boundary preparation
  → ParserFSM, discourse grammar, and specialist predictors
  → CoachMixer probability mixing
  → APM calibration
  → language-mask guardrails
  → 32-bit arithmetic coding
```

### Main components

- **Pre-transform:** folds selected XML, HTML-entity, citation-template, and MediaWiki markup patterns into escape sequences.
- **Parser and specialists:** track document structure and provide byte, word, morphology, syntax, numeric, Unicode, and local-match predictions.
- **CoachMixer:** combines active specialist predictions in logit space and arbitrates between word- and sentence-oriented groups.
- **APM calibration:** applies word-onset and chained probability maps.
- **Language guardrails and arithmetic coder:** applies bit-level constraints before coding with a 32-bit renormalized arithmetic coder.
- **Telemetry and tuning:** records model statistics and supports trace-based parameter tuning.

The implementation describes five linguistic/structural regimes: sentence grammar, noun/entity, verb morphology, particle/glue, and numeric/structural/UTF-8. Its specialist roster is identified in the source as E00–E32.

## Build

From this directory, compile with a C++20 compiler and AVX2 support (GCC, Clang, or MSVC):

```bash
g++ -O3 -std=c++20 -march=native -DNDEBUG main.cpp -o v9plus
```

`-march=native` enables instruction-set features supported by the build machine. For a portable binary, use compiler flags appropriate to the target system and verify AVX2 requirements before distributing it.

## Command-line usage

```text
./v9plus bench <input_file> [output.v9p]
./v9plus -c <input_file> <archive.v9p>
./v9plus -d <archive.v9p> <restored_file>
./v9plus --record-trace <input_file> <trace.v10t>
./v9plus --rl-tune <trace.v10t> [--gens N] [--pop M]
```

Examples:

```bash
# Run a benchmark and round-trip verification
./v9plus bench 1Gbor1000mb.txt benchmark.v9p

# Compress and decompress a file
./v9plus -c input.txt archive.v9p
./v9plus -d archive.v9p restored.txt

# Record a trace, then tune against it
./v9plus --record-trace 1Gbor1000mb.txt trace.v10t
./v9plus --rl-tune trace.v10t --gens 25 --pop 24
```

Use `./v9plus --help` for the options supported by the built version. The benchmark input filename must match the file available in your checkout; provide another corpus path if needed.

## Benchmarking and validation

The `bench` mode is intended to run the transform/compress/decompress/inverse-transform path and check that the restored data matches the original. For reproducible comparisons, record:

- the exact input corpus and its byte size,
- compiler and version, build flags, and CPU model,
- compressed payload size and whether headers are included,
- elapsed encode/decode time, and
- whether byte-for-byte round-trip verification passed.

Do not treat a single corpus result as a general compression guarantee. Test with your own inputs and build configuration.
