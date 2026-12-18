#pragma once

#include <cstdint>

namespace cs1x {

// SWP00 host-side Wave ROM read aperture as exposed by the MAME SWP00
// register map. These are offsets inside the 0x800-byte SWP00 host window;
// the CPU base address is specific to the host instrument (MU50/QS300/CS1x).
//
// MAME maps:
//   control 0x02: waverom_access_r/w
//   control 0x03: waverom_val_r
//   channel registers 0x31/0x32/0x33: 24-bit sample address bytes
//
// The sample-address read helper in SWP00 increments the address after each
// value-port read. The real-chip busy/access command semantics are not fully
// modelled by MAME and are intentionally left unspecified here.
struct Swp00WaveRomReadPort {
    static constexpr std::uint8_t addressChannel = 0x1f;
    static constexpr std::uint16_t accessControlOffset = 0x002;
    static constexpr std::uint16_t dataValueOffset = 0x003;
    static constexpr std::uint8_t addressHighRegister = 0x31;
    static constexpr std::uint8_t addressMiddleRegister = 0x32;
    static constexpr std::uint8_t addressLowRegister = 0x33;
    static constexpr std::uint32_t addressSpaceBytes = 0x1000000;

    // Mirrors the rchan() mapping in MAME's swp00.h:
    // slot = ((registerIndex & 0x3e) << 5) | (registerIndex & 1)
    // with the channel number selected in bits 1..5 (2-byte stride).
    static constexpr std::uint16_t channelRegisterOffset(
        std::uint8_t registerIndex, std::uint8_t channel) noexcept {
        const auto slot = static_cast<std::uint16_t>(
            ((registerIndex & 0x3eU) << 5U) | (registerIndex & 1U));
        return static_cast<std::uint16_t>(slot + 2U * channel);
    }

    static constexpr std::uint16_t addressHighOffset() noexcept {
        return channelRegisterOffset(addressHighRegister, addressChannel);
    }
    static constexpr std::uint16_t addressMiddleOffset() noexcept {
        return channelRegisterOffset(addressMiddleRegister, addressChannel);
    }
    static constexpr std::uint16_t addressLowOffset() noexcept {
        return channelRegisterOffset(addressLowRegister, addressChannel);
    }

    struct AddressBytes {
        std::uint8_t high{};
        std::uint8_t middle{};
        std::uint8_t low{};
    };

    static constexpr AddressBytes encodeAddress(std::uint32_t address) noexcept {
        return {
            static_cast<std::uint8_t>((address >> 16U) & 0xffU),
            static_cast<std::uint8_t>((address >> 8U) & 0xffU),
            static_cast<std::uint8_t>(address & 0xffU)
        };
    }

    static constexpr bool validAddress(std::uint32_t address) noexcept {
        return address < addressSpaceBytes;
    }

    static constexpr bool dataPortReadAdvancesAddress = true;
    static constexpr bool busyHandshakeFullyModelled = false;
};

static_assert(Swp00WaveRomReadPort::addressHighOffset() == 0x63f);
static_assert(Swp00WaveRomReadPort::addressMiddleOffset() == 0x67e);
static_assert(Swp00WaveRomReadPort::addressLowOffset() == 0x67f);

} // namespace cs1x
