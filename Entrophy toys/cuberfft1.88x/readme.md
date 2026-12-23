
PureCubeImage

A standalone, zero-LZ77 lossless image codec in C++20 that combines 2D spatial prediction, rational/integer spectral routing, 48-bit Rubik's Cube Half-Turn Metric (HTM) permutations, and an adaptive binary range coder.

Architecture

• src/PureCubeImage.cpp: Main codec and benchmark CLI.
	• Spatial Predictor: Parses BMP headers (8/24/32-bit) to apply channel-aligned 2D Paeth prediction on pixel data (falling back to 1D delta on raw/header bytes).
	• Dual-Mode Cube Packing:
		• Bit-Plane Mode (8 bytes/cube): ZigZag-encodes signed residuals into 8 bit-planes, packing the 6 MSB planes onto the 48 edge/corner stickers of a 3×3×3 cube and entropy-coding the 2 LSB planes directly.
		• Direct Mode (6 bytes/cube): Maps 6 residual bytes directly onto the 6 cube faces (8 bits per face).
	• 48-Bit Kociemba HTM Search: Searches 0-, 1-, and non-commutative 2-move sequences across the 18 HTM generators (U, D, R, L, F, B × {CW, CCW, 180°}) to maximize zeroed faces (0x00) and bit sparsity.
	• Entropy Coding: Context-adaptive binary range coder modeling move lengths, move sequences, 6-bit active face masks, and active face byte trees.
• src/fft.h: Header-only Q32 fixed-point FFT (rfft) using rational π (103993/33102) and Pythagorean-triple twiddle factors. Runs symmetrically on decoded windows (256 bytes) in encoder and decoder to toggle Bit-Plane mode and Depth-2 HTM search.
• src/haar_mra.h: Header-only integer multi-resolution transforms (3-level 8-point Haar S-transform, Le Gall 5/3 lifting wavelet, and an optional O(N) HaarMraRouter).

Build & Run

Requires a C++20 compiler (GCC 10+, Clang 11+, or MSVC 2019+) with zero external dependencies.
bash
g++ -std=c++20 -O3 -march=native -DNDEBUG src/PureCubeImage.cpp -o purecube
./purecube your_test_file.bmp