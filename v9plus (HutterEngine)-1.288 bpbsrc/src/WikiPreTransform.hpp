// ============================================================================
// BLOCK 1 OF 10: HEADER GUARD & STANDARD LIBRARY INCLUDES
// ============================================================================
#pragma once

#include <vector>
#include <array>
#include <string_view>
#include <cstdint>
#include <cstring>

// ============================================================================
// BLOCK 2 OF 10: NAMESPACE & ZERO-FOLD PASS-THROUGH CLASS DECLARATION
// ============================================================================
namespace v9plus {

class WikiPreTransform {
public:
	static constexpr uint8_t ESC_BYTE        = 0xFEu;
	static constexpr uint8_t OP_LITERAL_ESC  = 0x00u;
	static constexpr uint8_t OP_TAG_BASE     = 0x01u;
	static constexpr size_t  NUM_STRUCT_TAGS = 0u;

// ============================================================================
// BLOCK 3 OF 10: EMPTY TAG TABLE & PUBLIC METHOD SIGNATURES
// ============================================================================
	static constexpr std::array<std::string_view, NUM_STRUCT_TAGS> STRUCT_TAGS = {};

	static std::vector<uint8_t> forward(const uint8_t* data, size_t size);
	static std::vector<uint8_t> inverse(const uint8_t* encoded, size_t encSize);
};

// ============================================================================
// BLOCK 4 OF 10: FORWARD PASS-THROUGH BUFFER ALLOCATION
// ============================================================================
inline std::vector<uint8_t> WikiPreTransform::forward(const uint8_t* data, size_t size) {
	std::vector<uint8_t> out;
	if (size == 0 || data == nullptr) {
		return out;
	}
	out.reserve(size);

// ============================================================================
// BLOCK 5 OF 10: FORWARD ZERO-FOLD BYTE COPY LOOP (0% FOLD)
// ============================================================================
	for (size_t i = 0; i < size; ++i) {
		const uint8_t c = data[i];
		if (c == ESC_BYTE) {
			out.push_back(ESC_BYTE);
			out.push_back(OP_LITERAL_ESC);
		} else {
			out.push_back(c);
		}
	}
	return out;
}

// ============================================================================
// BLOCK 6 OF 10: INVERSE PASS-THROUGH BUFFER ALLOCATION
// ============================================================================
inline std::vector<uint8_t> WikiPreTransform::inverse(const uint8_t* encoded, size_t encSize) {
	std::vector<uint8_t> out;
	if (encSize == 0 || encoded == nullptr) {
		return out;
	}
	out.reserve(encSize);

// ============================================================================
// BLOCK 7 OF 10: INVERSE ZERO-FOLD BYTE RECONSTRUCTION LOOP
// ============================================================================
	size_t offset = 0;
	while (offset < encSize) {
		const uint8_t b = encoded[offset++];
		if (b != ESC_BYTE) {
			out.push_back(b);
			continue;
		}
		if (offset >= encSize) {
			break;
		}
		const uint8_t op = encoded[offset++];
		if (op == OP_LITERAL_ESC) {
			out.push_back(ESC_BYTE);
		}
	}

// ============================================================================
// BLOCK 8 OF 10: INVERSE RETURN & ROUND-TRIP VERIFIER SIGNATURE
// ============================================================================
	return out;
}

inline bool verifyWikiPreTransformRoundTrip(const uint8_t* data, size_t size) {
	if (size == 0) {
		return true;
	}

// ============================================================================
// BLOCK 9 OF 10: ROUND-TRIP EXECUTION & BIT-EXACT COMPARISON
// ============================================================================
	std::vector<uint8_t> enc = WikiPreTransform::forward(data, size);
	std::vector<uint8_t> dec = WikiPreTransform::inverse(enc.data(), enc.size());
	return (dec.size() == size) && (std::memcmp(dec.data(), data, size) == 0);
}

// ============================================================================
// BLOCK 10 OF 10: NAMESPACE CLOSURE
// ============================================================================
} // namespace v9plus
