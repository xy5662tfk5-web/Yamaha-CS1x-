#include "cs1x/swp00.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>

namespace {
std::uint16_t channel_reg(std::uint8_t reg, unsigned channel)
{
    return static_cast<std::uint16_t>(((reg & 0x3eU) << 5) | (reg & 1U) | ((channel & 0x1fU) << 1));
}
}

int main()
{
    cs1x::Swp00 swp;
    assert(!swp.has_wave_rom());
    assert(swp.wave_rom_size() == 0);

    constexpr unsigned channel = 7;
    swp.write_register(channel_reg(0x08, channel), 0x12);
    swp.write_register(channel_reg(0x09, channel), 0x34);
    assert(swp.read_register(channel_reg(0x08, channel)) == 0x12);
    assert(swp.read_register(channel_reg(0x09, channel)) == 0x34);

    swp.write_register(channel_reg(0x26, channel), 0x56);
    assert(swp.read_register(channel_reg(0x26, channel)) == 0x56);

    swp.write_register(0x18a, 0xab);
    swp.write_register(0x18b, 0xcd);
    assert(swp.read_register(0x18a) == 0xab);
    assert(swp.read_register(0x18b) == 0xcd);
    swp.write_register(0x20a, 0x45);
    swp.write_register(0x20b, 0x67);
    assert(swp.read_register(0x20a) == 0x45);
    assert(swp.read_register(0x20b) == 0x67);

    const std::vector<std::uint8_t> rom = {0x13, 0x37, 0xa5, 0x5a, 0x80, 0x7f};
    swp.set_wave_rom(rom);
    assert(swp.has_wave_rom());
    assert(swp.wave_rom_size() == rom.size());
    swp.write_register(channel_reg(0x31, 31), 0x00);
    swp.write_register(channel_reg(0x32, 31), 0x00);
    swp.write_register(channel_reg(0x33, 31), 0x00);
    assert(swp.read_register(0x03) == 0x13);
    assert(swp.read_register(0x03) == 0x37);

    swp.reset();
    assert(swp.has_wave_rom());
    assert(swp.read_register(channel_reg(0x08, channel)) == 0x80);
    assert(swp.read_register(channel_reg(0x09, channel)) == 0x00);
    std::array<float, 32> left{};
    std::array<float, 32> right{};
    left.fill(1.0f);
    right.fill(-1.0f);
    swp.render(left.data(), right.data(), left.size());
    for (std::size_t i = 0; i < left.size(); ++i) {
        assert(left[i] == 0.0f);
        assert(right[i] == 0.0f);
    }

    swp.write_register(channel_reg(0x31, 31), 0xff);
    swp.write_register(channel_reg(0x32, 31), 0xff);
    swp.write_register(channel_reg(0x33, 31), 0xff);
    (void)swp.read_register(0x03);
    (void)swp.read_register(0x03);

    std::cout << "SWP00 portable core tests passed.\n";
    return 0;
}
