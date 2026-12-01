#pragma once

#include "cs1x/cs1x_wave_rom_set.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace cs1x {

class Swp00;

enum class WaveMapEvidence : std::uint8_t {
    Hypothesis,
    SchematicVerified,
    DumpVerified
};

enum class WaveBusReadStatus : std::uint8_t {
    Read,
    InvalidAddress,
    Unmapped,
    EvidenceNotVerified,
    PhysicalRomNotLoaded
};

struct WaveRomWindow {
    WaveRomChip chip{WaveRomChip::WaveRom1_32Mbit};
    std::uint32_t busBase{};
    std::uint32_t chipOffset{};
    std::uint32_t length{};
    WaveMapEvidence evidence{WaveMapEvidence::Hypothesis};
    std::string sourceNote;
};

class Swp00WaveBusMap {
public:
    static constexpr std::uint32_t addressSpaceBytes =
        static_cast<std::uint32_t>(Cs1xWaveRomSet::swp00WaveAddressSpaceBytes);

    // The map starts empty. No CS1x chip-select window is assumed by default.
    bool addWindow(const WaveRomWindow& window, std::string* error = nullptr);
    void clear() noexcept;

    const std::vector<WaveRomWindow>& windows() const noexcept { return windows_; }
    bool empty() const noexcept { return windows_.empty(); }

    WaveBusReadStatus readByte(const Cs1xWaveRomSet& roms,
                               std::uint32_t busAddress,
                               std::uint8_t& value,
                               bool allowHypothesis = false) const noexcept;

    // Checks that every bus byte in [address, address + length) is covered
    // by eligible windows. Adjacent windows may form a contiguous range.
    bool covers(std::uint32_t address,
                std::size_t length,
                bool allowHypothesis = false) const noexcept;

    // Materializes the verified physical windows into SWP00's 16 MiB logical
    // address space. Unmapped gaps are filled with 0xff. Output is unchanged
    // if any window is unverified or its physical chip is not loaded.
    bool materializeAddressSpace(const Cs1xWaveRomSet& roms,
                                 std::vector<std::uint8_t>& output,
                                 bool allowHypothesis = false,
                                 std::string* error = nullptr) const;

    // Builds the address space once and transfers ownership into SWP00
    // without a second 16 MiB copy.
    bool bindToSwp00(Swp00& swp,
                     const Cs1xWaveRomSet& roms,
                     bool allowHypothesis = false,
                     std::string* error = nullptr) const;

private:
    std::vector<WaveRomWindow> windows_;
};

} // namespace cs1x
