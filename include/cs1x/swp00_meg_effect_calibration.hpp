#pragma once

#include "cs1x/multi.hpp"
#include "cs1x/swp00.hpp"
#include "cs1x/fixed_string.hpp"
#include "cs1x/swp00_wave_bus_map.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace cs1x {

// Complete native SWP00 MEG register image captured for one exact CS1x/XG
// Effect1 state. Offset and constant banks are kept as bytes so the hardware
// MSB/LSB write order is preserved exactly.
struct Swp00MegEffectImage {
    static constexpr std::size_t offsetByteCount = 0x80;    // 64 x 16-bit
    static constexpr std::size_t constantByteCount = 0x180; // 192 x 16-bit

    std::uint8_t control{};
    std::array<std::uint8_t, offsetByteCount> offsetBytes{};
    std::array<std::uint8_t, constantByteCount> constantBytes{};
};

class Swp00MegEffectCalibration {
public:
    static constexpr std::size_t profileCapacity = 8;
    using EffectBytes = std::array<std::uint8_t, XgEffect1State::rawSize>;
    using PresenceMask = std::array<bool, XgEffect1State::rawSize>;

    // A profile is keyed by the complete Effect1 parameter snapshot (including
    // which values are actually present). Only hardware/firmware dump evidence
    // may authorize writing its native MEG register image.
    bool addProfile(
        const XgEffect1State& effect1,
        const Swp00MegEffectImage& image,
        WaveMapEvidence evidence,
        std::string sourceNote,
        std::string* error = nullptr);

    void clear() noexcept;
    std::size_t profileCount() const noexcept { return profileCount_; }

    const Swp00MegEffectImage* find(
        const XgEffect1State& effect1) const noexcept;
    std::string_view sourceNote(
        const XgEffect1State& effect1) const noexcept;

    // Writes the full MEG image only on exact Effect1 snapshot match.
    // MEG control is written last, after both parameter banks are loaded.
    bool apply(
        const XgEffect1State& effect1,
        Swp00& swp,
        std::string* error = nullptr) const;
    bool apply(
        const XgEffect1State& effect1,
        Swp00& swp,
        FixedString<255>* error) const;

private:
    struct Profile {
        EffectBytes effectBytes{};
        PresenceMask present{};
        Swp00MegEffectImage image{};
        WaveMapEvidence evidence{WaveMapEvidence::Hypothesis};
        std::string source;
        bool configured{};
    };

    static Profile makeProfile(
        const XgEffect1State& effect1,
        const Swp00MegEffectImage& image,
        WaveMapEvidence evidence,
        std::string sourceNote);

    static bool matches(
        const Profile& profile,
        const XgEffect1State& effect1) noexcept;

    std::array<Profile, profileCapacity> profiles_{};
    std::size_t profileCount_{};
};

} // namespace cs1x
