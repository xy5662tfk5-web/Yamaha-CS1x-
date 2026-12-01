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

// Interpolate SWP00 pitch in logarithmic frequency space. elapsedFrames is
// clamped to totalFrames; zero duration returns the target immediately.
std::optional<std::uint16_t> interpolateSwp00PitchWord(
    std::uint16_t startPitchWord,
    std::uint16_t targetPitchWord,
    std::uint32_t elapsedFrames,
    std::uint32_t totalFrames) noexcept;

// Apply note-relative semitone offset plus fine tuning in cents to a
// calibrated root-key SWP00 pitch word.
std::optional<std::uint16_t> transposeSwp00PitchWord(
    std::uint16_t rootPitchWord,
    std::int16_t semitoneOffset,
    std::int16_t fineTuneCents) noexcept;

// Apply CS1x RPN Master Coarse Tune (semitones), 14-bit Master Fine Tune
// delta (MSB:LSB packed minus 0x2000; each step is 100/8192 cent), and
// existing live Part modulation without quantizing fine tuning to whole cents.
std::optional<std::uint16_t> transposeSwp00PitchWordWithRpnTuning(
    std::uint16_t rootPitchWord,
    std::int16_t coarseTuneSemitones,
    std::int32_t fineTuneRpnDelta,
    std::int16_t modulationCents) noexcept;

// Apply an additive CS1x Detune offset (tenths of Hz) to a calibrated
// pitch word. The conversion uses the MIDI note's equal-tempered frequency
// plus the supplied fine-tune cents to obtain a physically equivalent ratio.
std::optional<std::uint16_t> offsetSwp00PitchWordByDetuneTenthsHz(
    std::uint16_t basePitchWord,
    std::uint8_t midiNote,
    std::int16_t fineTuneCents,
    std::int16_t detuneTenthsHz) noexcept;

} // namespace cs1x
