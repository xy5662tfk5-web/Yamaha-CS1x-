#pragma once

#include <cstdint>
#include <optional>

namespace cs1x {

// SWP00 pitch word = signed 4-bit exponent + 12-bit mantissa.
// The decoder mirrors MAME's streaming_block::step() calculation:
// ((word & 0x0fff) << (8 + sign_extend(word >> 12))) >> 4.
std::uint32_t decodeSwp00PitchStep(std::uint16_t pitchWord) noexcept;

// Encode a positive SWP00 phase step with the nearest representable word.
// Ties prefer the normalized mantissa form when possible.
std::optional<std::uint16_t> encodeSwp00PitchStep(std::uint32_t step) noexcept;

// Apply note-relative semitone offset plus fine tuning in cents to a
// calibrated root-key SWP00 pitch word.
std::optional<std::uint16_t> transposeSwp00PitchWord(
    std::uint16_t rootPitchWord,
    std::int16_t semitoneOffset,
    std::int16_t fineTuneCents) noexcept;

} // namespace cs1x
