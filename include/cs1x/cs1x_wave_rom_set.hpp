#pragma once

#include "cs1x/rom_image.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace cs1x {

enum class WaveRomChip : std::uint8_t {
    WaveRom1_32Mbit = 0,
    WaveRom2_4Mbit = 1
};

struct WaveRomChipSpec {
    WaveRomChip chip{};
    std::string_view logicalName{};
    std::string_view boardReferenceDesignator{};
    std::string_view partMarking{};
    std::string_view yamahaPartNumber{};
    std::uint32_t capacityBits{};
    std::size_t capacityBytes{};
    std::uint8_t addressBitsIn8BitOrganization{};
    std::uint8_t dataBits{};
};

struct WaveRomChipAudit {
    WaveRomChipSpec spec{};
    bool loaded{};
    std::size_t actualBytes{};
    std::uint32_t crc32{};
    std::string sha256;
};

class Cs1xWaveRomSet {
public:
    static constexpr std::size_t waveRom1Bytes = 0x400000; // 32 Mbit = 4 MiB
    static constexpr std::size_t waveRom2Bytes = 0x080000; // 4 Mbit = 512 KiB
    // Yamaha CS1x Service Manual LSI pin description (printed page 15)
    // explicitly labels MA0..MA23 as the Wave memory address bus and
    // MD0..MD7 as the Wave memory data bus. This records bus width only;
    // physical ROM chip-select and address wiring remain separately unverified.
    static constexpr unsigned swp00WaveAddressBits = 24;
    static constexpr unsigned swp00WaveDataBits = 8;
    static constexpr std::size_t swp00WaveAddressSpaceBytes = 0x1000000;

    static const WaveRomChipSpec& spec(WaveRomChip chip);

    void loadWaveRom1(const std::string& path);
    void loadWaveRom2(const std::string& path);
    void setWaveRom1(RomImage image);
    void setWaveRom2(RomImage image);
    void clear() noexcept;

    bool hasWaveRom1() const noexcept { return waveRom1_.has_value(); }
    bool hasWaveRom2() const noexcept { return waveRom2_.has_value(); }
    bool complete() const noexcept { return hasWaveRom1() && hasWaveRom2(); }

    // Reads only within the selected physical chip's address space.
    // Returns false for an unloaded chip or an out-of-range address.
    bool readByte(WaveRomChip chip, std::uint32_t address,
                  std::uint8_t& value) const noexcept;

    // Digests are byte-integrity identifiers only. They do not prove a ROM
    // dump is genuine Yamaha data or establish its SWP00 bus address window.
    WaveRomChipAudit audit(WaveRomChip chip) const;
    std::array<WaveRomChipAudit, 2> auditAll() const;

private:
    void setChip(WaveRomChip chip, RomImage image);

    std::optional<RomImage> waveRom1_;
    std::optional<RomImage> waveRom2_;
};

} // namespace cs1x
