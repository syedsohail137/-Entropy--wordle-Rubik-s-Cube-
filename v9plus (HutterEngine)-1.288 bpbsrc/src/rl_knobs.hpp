#pragma once
#include "CoreTypes.hpp"

namespace v9plus {

// ============================================================================
// RL-OPTIMIZED KNOB SETTINGS (Paste into CoreTypes.hpp)
// ============================================================================
inline constexpr std::array<BucketTuningKnob, NUM_BUCKETS> RL_BUCKET_KNOBS = {{
    { 8, 12, 28, true }, // B0: B0_SENTENCE_GRAM
    { 10, 12, 25, true }, // B1: B1_NOUN_ENTITY
    { 14, 12, 29, true }, // B2: B2_VERB_MORPH
    { 13, 12, 27, true }, // B3: B3_PARTICLE_GLUE
    { 16, 12, 31, true }, // B4: B4_NUM_STRUCT_UTF8
}};

inline constexpr std::array<float, NUM_EXPERTS> RL_EXPERT_GAINS = {{
    0.25f, 0.25f, 0.25f, 0.25f, 0.25f, 0.25f, 0.25f, 0.25f, 
    0.25f, 0.25f, 0.25f, 0.25f, 0.25f, 0.25f, 0.25f, 0.25f, 
    0.25f, 0.25f, 0.25f, 1.19414f, 0.25f, 0.25f, 0.25f, 0.25f, 
    1.40003f, 1.75f, 0.766619f, 1.02531f, 0.25f, 1.17655f, 0.25f, 0.25f, 
    1.75f
}};

inline constexpr std::array<uint64_t, NUM_BUCKETS> RL_BUCKET_ACTIVE_MASK = {{
    0x1cfbe5fbfULL, // B0: B0_SENTENCE_GRAM
    0x1effd87ffULL, // B1: B1_NOUN_ENTITY
    0x1f53d975fULL, // B2: B2_VERB_MORPH
    0x1bf7ffbffULL, // B3: B3_PARTICLE_GLUE
    0x17fabbf9fULL, // B4: B4_NUM_STRUCT_UTF8
}};
// ============================================================================

} // namespace v9plus
