#include "cs1x/swp00.hpp"
#include "cs1x/awm2_voice_map.hpp"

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

    const auto verify_pair = [&swp, channel](std::uint8_t even_reg, std::uint8_t odd_reg,
                                             std::uint8_t even_value, std::uint8_t odd_value) {
        swp.write_register(channel_reg(even_reg, channel), even_value);
        swp.write_register(channel_reg(odd_reg, channel), odd_value);
        assert(swp.read_register(channel_reg(even_reg, channel)) == even_value);
        assert(swp.read_register(channel_reg(odd_reg, channel)) == odd_value);
    };
    verify_pair(0x22, 0x23, 0x12, 0x34); // LPF speed / LFO amplitude
    verify_pair(0x24, 0x25, 0x23, 0x45); // LFO speed / pitch modulation
    verify_pair(0x26, 0x27, 0x34, 0x56); // attack speed / level
    verify_pair(0x28, 0x29, 0x45, 0x67); // decay speed / level
    verify_pair(0x2a, 0x2b, 0x56, 0x78); // reverb / dry
    verify_pair(0x2c, 0x2d, 0x67, 0x89); // chorus / variation
    verify_pair(0x2e, 0x2f, 0x78, 0x9a); // global level / pan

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

    // Exercise a synthetic PCM voice through the full sample-to-stereo path.
    // These invented bytes test the renderer only; they are not Yamaha ROM data.
    cs1x::Swp00 voice;
    std::vector<std::uint8_t> synthetic_rom(256);
    for (std::size_t i = 0; i < 128; ++i) {
        const std::int16_t sample = (i & 8U) ? 12000 : -12000;
        synthetic_rom[i * 2] = static_cast<std::uint8_t>(sample & 0xff);
        synthetic_rom[i * 2 + 1] = static_cast<std::uint8_t>((static_cast<std::uint16_t>(sample) >> 8) & 0xff);
    }
    voice.set_wave_rom(synthetic_rom);

    // Start is a pre-roll count; address is the end of that pre-roll.
    voice.write_register(channel_reg(0x30, 0), 0x00); // 16-bit PCM
    voice.write_register(channel_reg(0x31, 0), 0x00);
    voice.write_register(channel_reg(0x32, 0), 0x00);
    voice.write_register(channel_reg(0x33, 0), 0x80); // byte address 128
    voice.write_register(channel_reg(0x0a, 0), 0x00); // start high
    voice.write_register(channel_reg(0x0b, 0), 0x40); // start low: 64 samples
    voice.write_register(channel_reg(0x34, 0), 0x0f); // pitch high
    voice.write_register(channel_reg(0x35, 0), 0x00);
    voice.write_register(channel_reg(0x36, 0), 0x00);
    voice.write_register(channel_reg(0x37, 0), 0x00); // forward one-shot
    voice.write_register(channel_reg(0x26, 0), 0xff); // fast normal attack
    voice.write_register(channel_reg(0x27, 0), 0x00); // no initial attenuation
    voice.write_register(channel_reg(0x28, 0), 0x00);
    voice.write_register(channel_reg(0x29, 0), 0x00); // full-level sustain
    voice.write_register(channel_reg(0x2a, 0), 0xff); // no reverb send
    voice.write_register(channel_reg(0x2b, 0), 0x00); // full dry
    voice.write_register(channel_reg(0x2c, 0), 0xff); // no chorus send
    voice.write_register(channel_reg(0x2d, 0), 0xff); // no variation send
    voice.write_register(channel_reg(0x2e, 0), 0x00); // full global level
    voice.write_register(channel_reg(0x2f, 0), 0x00); // both pan outputs on

    // MEG dry-path unity coefficients: left 0xbe and right 0x01.
    voice.write_register(0x200 + 0xbe * 2, 0x00);
    voice.write_register(0x200 + 0xbe * 2 + 1, 0x80);
    voice.write_register(0x200 + 0x01 * 2, 0x00);
    voice.write_register(0x200 + 0x01 * 2 + 1, 0x80);

    assert(cs1x::triggerSwp00VoiceKeyOn(voice, 0)); // key on voice 0 via the channel mapper
    std::array<float, 128> voice_left{};
    std::array<float, 128> voice_right{};
    voice.render(voice_left.data(), voice_right.data(), voice_left.size());
    bool audible_left = false;
    bool audible_right = false;
    for (std::size_t i = 0; i < voice_left.size(); ++i) {
        audible_left = audible_left || voice_left[i] > 0.001f || voice_left[i] < -0.001f;
        audible_right = audible_right || voice_right[i] > 0.001f || voice_right[i] < -0.001f;
    }
    assert(audible_left && audible_right);

    std::cout << "SWP00 portable core tests passed.\n";
    return 0;
}
