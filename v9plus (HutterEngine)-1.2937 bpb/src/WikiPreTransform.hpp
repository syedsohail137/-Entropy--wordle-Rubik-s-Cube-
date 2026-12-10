// ============================================================================
// BLOCK 1 OF 4: HEADER, CONSTANTS & 96 HIGH-LEVERAGE XML/WIKI STRUCTURAL TAGS
// ============================================================================
#pragma once

#include <vector>
#include <array>
#include <string_view>
#include <cstdint>
#include <cstring>

namespace v9plus {

// ============================================================================
// v9 DETERMINISTIC STRUCTURAL-ONLY WIKI PRE-TRANSFORM (96 Structural Tags)
//   - Folds 96 high-leverage XML, double-entity & MediaWiki tags (0xFE 0x01..0x60)
//   - Escapes literal 0xFE bytes as (0xFE 0x00)
//     for all 33 specialists while eliminating pure XML/MediaWiki boilerplate!
// ============================================================================
class WikiPreTransform {
public:
	static constexpr uint8_t ESC_BYTE        = 0xFEu;
	static constexpr uint8_t OP_LITERAL_ESC  = 0x00u;
	static constexpr uint8_t OP_TAG_BASE     = 0x01u; // 0x01..0x60 -> 96 XML/Wiki structural tags
	static constexpr size_t  NUM_STRUCT_TAGS = 96u;

	static constexpr std::array<std::string_view, NUM_STRUCT_TAGS> STRUCT_TAGS = {{
			// 0..63: Core v9 Wikipedia Dump XML, Entities & MediaWiki Tags
			"<page>\n    <title>",                                    // 0
			"</title>\n    <id>",                                     // 1
			"</id>\n    <revision>\n      <id>",                      // 2
			"</id>\n      <timestamp>",                               // 3
			"</timestamp>\n      <contributor>\n        <username>",  // 4
			"</username>\n        <id>",                              // 5
			"</id>\n      </contributor>\n      <comment>",           // 6
			"</comment>\n      <text xml:space=\"preserve\">",        // 7
			"</text>\n    </revision>\n  </page>\n",                  // 8
			"      <minor />\n",                                      // 9
			"<redirect title=\"",                                     // 10
			"\" />\n",                                                // 11
			"[[Category:",                                            // 12
			"]]\n[[Category:",                                        // 13
			"{{cite web|",                                            // 14
			"{{cite book|",                                           // 15
			"{{cite journal|",                                        // 16
			"{{cite news|",                                           // 17
			"{{Infobox ",                                             // 18
			"| title = ",                                             // 19
			"| url = ",                                               // 20
			"| accessdate = ",                                        // 21
			"| date = ",                                              // 22
			"| publisher = ",                                         // 23
			"| author = ",                                            // 24
			"\x26" "amp;quot;",                                       // 25
			"\x26" "amp;ndash;",                                      // 26
			"\x26" "amp;mdash;",                                      // 27
			"<ref name=\"",                                           // 28
			"</ref>",                                                 // 29
			"<ref>",                                                  // 30
			"<br />",                                                 // 31
			"\x26" "quot;",                                           // 32
			"\x26" "amp;",                                            // 33
			"\x26" "lt;",                                             // 34
			"\x26" "gt;",                                             // 35
			"\x26" "ndash;",                                          // 36
			"\x26" "mdash;",                                          // 37
			"#REDIRECT [[",                                           // 38
			"== External links ==",                                   // 39
			"== References ==",                                       // 40
			"== See also ==",                                         // 41
			"== History ==",                                          // 42
			"== Geography ==",                                        // 43
			"== Demographics ==",                                     // 44
			"{{reflist}}",                                            // 45
			"http://www.",                                            // 46
			"https://www.",                                           // 47
			"<ns>0</ns>\n    <id>",                                   // 48
			"      <parentid>",                                       // 49
			"</parentid>\n      <timestamp>",                         // 50
			"      <sha1>",                                           // 51
			"</sha1>\n",                                              // 52
			"[[File:",                                                // 53
			"[[Image:",                                               // 54
			"{{coord|",                                               // 55
			"{{DEFAULTSORT:",                                         // 56
			"\x26" "amp;nbsp;",                                       // 57
			"\x26" "amp;lt;",                                         // 58
			"\x26" "amp;gt;",                                         // 59
			"\x26" "amp;amp;",                                        // 60
			"[[Wikipedia:",                                           // 61
			"{{cite ",                                                // 62
			"</page>\n  <page>\n    <title>",                         // 63

			// 64..95: High-Leverage Long (>= 13B) XML Schema, Escaped <ref> & Citation Tags
			"      <model>wikitext</model>\n",                                  // 64
			"      <format>text/x-wiki</format>\n",                             // 65
			"</timestamp>\n      <contributor>\n        <ip>",                  // 66
			"</ip>\n      </contributor>\n",                                    // 67
			"</id>\n      </contributor>\n      <minor />\n",                   // 68
			"</id>\n      </contributor>\n      <text xml:space=\"preserve\">", // 69
			"      <comment />\n",                                              // 70
			"<text bytes=\"",                                                   // 71
			"\" xml:space=\"preserve\">",                                       // 72
			"      <restrictions>",                                             // 73
			"</restrictions>\n",                                                // 74
			"</text>\n  </revision>\n</page>\n",                                // 75
			"\x26" "lt;ref name=\x26" "quot;",                                  // 76
			"\x26" "quot;\x26" "gt;",                                           // 77
			"\x26" "quot; /\x26" "gt;",                                         // 78
			"\x26" "lt;/ref\x26" "gt;",                                         // 79
			"\x26" "lt;ref\x26" "gt;",                                          // 80
			"\x26" "lt;br /\x26" "gt;",                                         // 81
			"| access-date = ",                                                 // 82
			"| archive-url = ",                                                 // 83
			"| archive-date = ",                                                // 84
			"| url-status = ",                                                  // 85
			"| birth_date = ",                                                  // 86
			"| death_date = ",                                                  // 87
			"| birth_place = ",                                                 // 88
			"| death_place = ",                                                 // 89
			"{{cite encyclopedia|",                                             // 90
			"{{cite press release|",                                            // 91
			"[[Category:Living people]]",                                       // 92
			"[[Category:Articles ",                                             // 93
			"en.wikipedia.org/wiki/",                                           // 94
			"\x26" "amp;hellip;"                                                // 95
		}
	};

	static std::vector<uint8_t> forward(const uint8_t* data, size_t size);
	static std::vector<uint8_t> inverse(const uint8_t* encoded, size_t encSize);
};

// ============================================================================
// BLOCK 2 OF 4: FORWARD 1-PASS 96-TAG STRUCTURAL FOLDER (0xFE 0x01..0x60)
// ============================================================================
inline std::vector<uint8_t> WikiPreTransform::forward(const uint8_t* data, size_t size) {
	std::array<std::vector<uint8_t>, 256> tagBuckets{};
	for (uint8_t t = 0; static_cast<uint8_t>(NUM_STRUCT_TAGS) > t; ++t) {
		uint8_t first = static_cast<uint8_t>(STRUCT_TAGS[t].front());
		tagBuckets[first].push_back(t);
	}
	for (size_t b = 0; 256u > b; ++b) {
		auto& vec = tagBuckets[b];
		for (size_t i = 0; vec.size() > i; ++i) {
			for (size_t j = i + 1; vec.size() > j; ++j) {
				if (STRUCT_TAGS[vec[j]].size() > STRUCT_TAGS[vec[i]].size()) {
					uint8_t tmp = vec[i];
					vec[i] = vec[j];
					vec[j] = tmp;
				}
			}
		}
	}

	std::vector<uint8_t> out;
	out.reserve(size + 16);

	size_t i = 0;
	while (size > i) {
		const uint8_t c = data[i];

		// A. Escape any literal 0xFE sentinel byte in raw input
		if (c == ESC_BYTE) {
			out.push_back(ESC_BYTE);
			out.push_back(OP_LITERAL_ESC);
			++i;
			continue;
		}

		// B. Fold 96 deterministic XML, double-entity & MediaWiki tags into 2-byte tokens
		bool matchedTag = false;
		const auto& candidates = tagBuckets[c];
		if (!candidates.empty() && (i + 1u) < size) {
			const uint8_t c2 = data[i + 1u];
			for (uint8_t tagIdx : candidates) {
				const std::string_view sv = STRUCT_TAGS[tagIdx];
				if (static_cast<uint8_t>(sv[1]) == c2 &&
				        (size - i) >= sv.size() &&
				        std::memcmp(data + i, sv.data(), sv.size()) == 0) {
					out.push_back(ESC_BYTE);
					out.push_back(static_cast<uint8_t>(OP_TAG_BASE + tagIdx));
					i += sv.size();
					matchedTag = true;
					break;
				}
			}
		}
		if (matchedTag) continue;
		// C. Copy all natural language & text bytes unchanged
		out.push_back(c);
		++i;
	}
	return out;
}
// ============================================================================
// BLOCK 3 OF 4: INVERSE 1-PASS 96-TAG STRUCTURAL UNFOLDER (EXACT RECONSTRUCTION)
// ============================================================================
inline std::vector<uint8_t> WikiPreTransform::inverse(const uint8_t* encoded, size_t encSize) {
	std::vector<uint8_t> out;
	out.reserve((encSize * 3) / 2 + 64);
	size_t offset = 0;
	while (encSize > offset) {
		const uint8_t b = encoded[offset++];
		if (b != ESC_BYTE) {
			out.push_back(b);
			continue;
		}
		if (offset >= encSize) break;
		const uint8_t op = encoded[offset++];
		if (op == OP_LITERAL_ESC) {
			out.push_back(ESC_BYTE);
			continue;
		}
		if (op >= OP_TAG_BASE && (OP_TAG_BASE + NUM_STRUCT_TAGS) > op) {
			const std::string_view sv = STRUCT_TAGS[op - OP_TAG_BASE];
			out.insert(out.end(),
			           reinterpret_cast<const uint8_t*>(sv.data()),
			           reinterpret_cast<const uint8_t*>(sv.data()) + sv.size());
			continue;
		}
	}
	return out;
}
// ============================================================================
// BLOCK 4 OF 4: STARTUP BIT-EXACT ROUND-TRIP VERIFICATION HELPER
// ============================================================================
inline bool verifyWikiPreTransformRoundTrip(const uint8_t* data, size_t size) {
	std::vector<uint8_t> enc = WikiPreTransform::forward(data, size);
	std::vector<uint8_t> dec = WikiPreTransform::inverse(enc.data(), enc.size());
	return (dec.size() == size) && (size == 0 || std::memcmp(dec.data(), data, size) == 0);
}
} // namespace v9plus