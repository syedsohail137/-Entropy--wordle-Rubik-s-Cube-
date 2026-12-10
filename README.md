# Entropy: Wordle × Rubik's Cube

A C++ research repository combining:

- a symbolic Brent crude oil / XBRUSD prototype,
- an experimental Hutter-style lossless compression engine, and
- visual entropy and Rubik-style toy experiments.

> [!WARNING]
> This repository is for research and education. The market prototype uses generated data and is **not** a validated trading strategy or investment advice.

## Repository overview

| Component | Purpose |
|---|---|
| [`main.cpp`](main.cpp) | Generates synthetic OHLC data, applies an GARCH-inspired volatility model, discretizes candles into symbolic tokens, and produces `output.csv` |
| [`output.csv`](output.csv) | Example output from the market prototype |
| [`v9plus (HutterEngine)-1.2937 bpb/`](v9plus%20%28HutterEngine%29-1.2937%20bpb/) | V9+ lossless compression engine, pre-transform, experts, telemetry, trace recording, and RL tuning |
| [`Entrophy toys/`](Entrophy%20toys/) | Images and C++/text prototypes for visual entropy and Rubik-style experiments |
| [`readme.pdf`](readme.pdf) | Supplemental PDF documentation |
| [`LICENSE`](LICENSE) | MIT License |

## Project contents

```text
.
├── main.cpp
├── output.csv
├── readme.pdf
├── LICENSE
├── README.md
├── Entrophy toys/
│   ├── *.jpg, *.jpeg
│   ├── V4_main.cpp
│   └── V4_output.txt
└── v9plus (HutterEngine)-1.2937 bpb/
    └── src/
        ├── main.cpp
        ├── HutterEngine.hpp
        ├── WikiPreTransform.hpp
        ├── ArithmeticCoder.hpp
        ├── ContextExperts.hpp
        ├── Telemetry.hpp
        ├── TraceRLOptimizer.hpp
        ├── 1Gbor1000mb.txt
        └── readme.txt
```

## 1. Brent crude symbolic market prototype

The root [`main.cpp`](main.cpp) is a standalone C++ demonstration of a linguistic market-analysis pipeline.

### What it does

1. Generates 200 synthetic Brent-like OHLC rows.
2. Writes them to `input_XBRUSD.csv` in the current working directory.
3. Reads the generated CSV with `<fstream>` and `<sstream>`.
4. Calculates candle return, body ratio, and wick ratios.
5. Computes a GARCH-inspired rolling volatility series.
6. Converts candles into A–J symbolic tokens.
7. Searches for repeated three-candle motifs.
8. Calculates next-token frequency and Shannon entropy.
9. Emits an heuristic directional signal to `output.csv`.

### Symbol alphabet

| Range | Meaning |
|---|---|
| `A`–`D` | Bearish candle states |
| `E`–`F` | Exhaustion / special candle states |
| `G`–`J` | Bullish candle states |

The exact mapping depends on:

- whether close is above or below open,
- return magnitude relative to current GARCH volatility,
- lower-wick exhaustion, and
- upper-wick exhaustion.

### GARCH-inspired model

The implementation uses a fixed recurrence:

```text
variance[t] = omega + alpha × return[t-1]² + beta × variance[t-1]
volatility[t] = sqrt(variance[t])
```

The configured parameters are:

```cpp
omega = 0.000009
alpha = 0.115
beta  = 0.865
```

These are example values embedded in the source, not fitted Brent parameters.

### Build

A C++11-or-newer compiler is sufficient:

```bash
g++ -std=c++11 -O2 main.cpp -o entropy_market
```

### Run

```bash
./entropy_market
```

Running the program creates:

- `input_XBRUSD.csv` — 200 generated synthetic candles,
- `output.csv` — the computed volatility, token, entropy, and signal results.

### Output columns

| Column | Description |
|---|---|
| `Date` | Synthetic date |
| `Open` | Opening price |
| `High` | Highest price |
| `Low` | Lowest price |
| `Close` | Closing price |
| `GARCH_Vol` | GARCH-inspired volatility estimate |
| `Token` | Candle token used in the output |
| `t_plus_1_Entropy` | Shannon entropy of matched next-candle transitions |
| `t_plus_1_PredictedToken` | Most frequent observed following token |
| `TradingSignal` | `EXECUTE_LONG`, `EXECUTE_SHORT`, or `HOLD_NEUTRAL` |
| `SignalConfidence` | Bullish or bearish probability, as a percentage |

### Signal rules

A signal is considered only when:

```text
transition entropy <= 2.30
```

and one of these aggregate probabilities is at least `53%`:

- bullish probability: tokens `G` through `J`,
- bearish probability: tokens `A` through `D`.

The output is therefore heuristic and should not be interpreted as statistical evidence of predictability.

## 2. V9+ Hutter compression engine

The [`v9plus (HutterEngine)-1.2937 bpb/src/`](v9plus%20%28HutterEngine%29-1.2937%20bpb/src/) directory contains an experimental lossless compression implementation.

The source includes:

- 32-bit arithmetic/range coding components,
- context and bigram experts,
- Wikipedia/XML pre-transforms,
- UTF-8 and language-mask handling,
- expert telemetry,
- trace recording,
- and cross-entropy reinforcement-learning tuning.

The repository's name and source currently indicate benchmark/configuration experiments around the `1.2937 bpb` result. Treat benchmark results as environment- and input-dependent rather than universal guarantees.

### Build

From the source directory:

```bash
cd "v9plus (HutterEngine)-1.2937 bpb/src"
g++ -O3 -std=c++17 main.cpp -o v9plus
```

Depending on which files are included in future refactors, additional translation units or headers may be required. The source headers are designed around the included C++ implementation.

### CLI modes

Run the executable with no arguments to print usage:

```bash
./v9plus --help
```

The implemented modes are:

```text
./v9plus bench <input_file> [output.v9p] [options]
./v9plus -c <input_file> <output.v9p> [options]
./v9plus -d <input.v9p> <restored_file>
./v9plus --record-trace <input_file> <trace.v10t> [options]
./v9plus --rl-tune <trace.v10t> [--gens N] [--pop M]
```

### Options

| Option | Description | Default |
|---|---|---:|
| `--order1-shift <2..8>` | Stabilization fast-shift for the order-1 expert | `5` |
| `--min-burst <1..8>` | Minimum bigram hits before burst expert activation | `2` |
| `--min-match <3..12>` | Minimum match length for the multi-match expert | `4` |
| `--no-lang-mask` | Disable UTF-8/ISO-8601 language masking | enabled |
| `--gens <N>` | Cross-entropy RL generations | `25` |
| `--pop <M>` | Candidates per RL generation | `24` |

### Benchmark example

```bash
cd "v9plus (HutterEngine)-1.2937 bpb/src"
./v9plus bench 1Gbor1000mb.txt benchmark.v9p
```

The benchmark mode:

1. reads the input,
2. applies the Wikipedia pre-transform,
3. compresses it,
4. optionally writes an archive,
5. decompresses the payload,
6. inverse-transforms the result, and
7. verifies the restored bytes are exactly identical.

For standalone compression:

```bash
./v9plus -c input.txt input.v9p
```

For standalone decompression:

```bash
./v9plus -d input.v9p restored.txt
```

### Archive format

The compressor writes a `V10ArchiveHeader` followed by the encoded payload:

- four-byte magic: `V10W`,
- archive version,
- original size,
- transformed size.

The header currently assumes a specific binary layout and the decompressor rejects unsupported magic or versions.

## 3. Entropy toys

[`Entrophy toys/`](Entrophy%20toys/) contains visual experiments and prototypes:

- `01.jpg` through `04.jpg`
- `rub00.jpeg` through `rub02.jpeg`
- `V4_main.cpp`
- `V4_output.txt`

These files explore token sequences and Rubik-style/visual structures. They are exploratory and do not provide a public application API.

## Repository data

- Primary language: C++
- Build ecosystem: direct `g++` invocation; no CMake project is currently present.
- License: MIT
- The repository has no automated CI configuration or test suite in the visible tree.

## Known limitations

### Market prototype

- data is generated inside `main.cpp` rather than downloaded or supplied externally,
- GARCH parameters and thresholds are constants,
- no train/test split or walk-forward validation is implemented,
- repeated motifs can be sparse,
- the prototype does not account for fees, spread, slippage, or risk controls,
- the emitted CSV is synthetic sample output, not a real Brent trading record.

### Compression engine

- compression rates depend strongly on input and build environment,
- the codebase is an experimental research implementation,
- large models or files may require substantial memory,
- correctness should be verified with round-trip tests on every target format,
- benchmark claims should include input size and compiler/platform details.

## Suggested improvements

- accept real OHLC CSV paths through command-line arguments,
- fit or tune GARCH parameters,
- add modular market, volatility, and motif components,
- add rolling backtests and probability calibration,
- add CMake or a portable Makefile,
- add unit and round-trip tests,
- publish reproducible compression benchmarks,
- document binary archive compatibility and versioning,
- make visual toy sources independent and separately buildable.

## Contributing

1. Fork the repository.
2. Create a focused branch.
3. Keep changes small and document limitations.
4. Add tests or reproducible examples where possible.
5. Open a pull request describing the behavior and validation performed.

## License

Licensed under the [MIT License](LICENSE).