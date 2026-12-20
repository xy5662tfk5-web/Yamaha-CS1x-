#include "cs1x/swp00.hpp"
#include "cs1x/awm2_voice_map.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <cmath>
#include <utility>
#include <vector>

namespace {
std::uint16_t channel_reg(std::uint8_t reg, unsigned channel)
{
    return static_cast<std::uint16_t>(((reg & 0x3eU) << 5) | (reg & 1U) | ((channel & 0x1fU) << 1));
}

struct StereoRms {
    double left{};
    double right{};
};

StereoRms render_synthetic_mixer_voice(
    std::uint8_t glo, std::uint8_t pan,
    std::uint8_t dry, std::uint8_t reverb,
    std::uint8_t chorus, std::uint8_t variation)
{
    cs1x::Swp00 voice;
    std::vector<std::uint8_t> rom(256);
    for (std::size_t i = 0; i < 128; ++i) {
        const std::int16_t sample = (i & 8U) ? 12000 : -12000;
        rom[i * 2] = static_cast<std::uint8_t>(sample & 0xff);
        rom[i * 2 + 1] = static_cast<std::uint8_t>(
            (static_cast<std::uint16_t>(sample) >> 8) & 0xff);
    }
    voice.set_wave_rom(std::move(rom));

    constexpr unsigned channel = 0;
    voice.write_register(channel_reg(0x30, channel), 0x00);
    voice.write_register(channel_reg(0x31, channel), 0x00);
    voice.write_register(channel_reg(0x32, channel), 0x00);
    voice.write_register(channel_reg(0x33, channel), 0x80);
    voice.write_register(channel_reg(0x0a, channel), 0x00);
    voice.write_register(channel_reg(0x0b, channel), 0x40);
    voice.write_register(channel_reg(0x34, channel), 0x0f);
    voice.write_register(channel_reg(0x35, channel), 0x00);
    voice.write_register(channel_reg(0x36, channel), 0x00);
    voice.write_register(channel_reg(0x37, channel), 0x00);
    voice.write_register(channel_reg(0x26, channel), 0xff);
    voice.write_register(channel_reg(0x27, channel), 0x00);
    voice.write_register(channel_reg(0x28, channel), 0x00);
    voice.write_register(channel_reg(0x29, channel), 0x00);
    voice.write_register(channel_reg(0x2a, channel), reverb);
    voice.write_register(channel_reg(0x2b, channel), dry);
    voice.write_register(channel_reg(0x2c, channel), chorus);
    voice.write_register(channel_reg(0x2d, channel), variation);
    voice.write_register(channel_reg(0x2e, channel), glo);
    voice.write_register(channel_reg(0x2f, channel), pan);

    // MEG dry-path unity coefficients, matching the established smoke fixture.
    voice.write_register(0x200 + 0xbe * 2, 0x00);
    voice.write_register(0x200 + 0xbe * 2 + 1, 0x80);
    voice.write_register(0x200 + 0x01 * 2, 0x00);
    voice.write_register(0x200 + 0x01 * 2 + 1, 0x80);
    assert(cs1x::triggerSwp00VoiceKeyOn(voice, channel));

    std::array<float, 128> left{};
    std::array<float, 128> right{};
    voice.render(left.data(), right.data(), left.size());

    StereoRms result;
    for (std::size_t i = 8; i < left.size(); ++i) {
        result.left += static_cast<double>(left[i]) * left[i];
        result.right += static_cast<double>(right[i]) * right[i];
    }
    const auto count = static_cast<double>(left.size() - 8);
    result.left = std::sqrt(result.left / count);
    result.right = std::sqrt(result.right / count);
    return result;
}

double render_synthetic_streaming_format(std::uint8_t formatControl) {
    cs1x::Swp00 voice;
    std::vector<std::uint8_t> rom(4096);
    for (std::size_t i = 0; i < rom.size(); ++i) {
        // Deterministic non-periodic fixture exercises packed-byte and DPCM
        // reads without claiming to reproduce any Yamaha ROM contents.
        rom[i] = static_cast<std::uint8_t>((i * 73u + (i >> 2u) * 19u + 0x35u) & 0xffu);
    }
    voice.set_wave_rom(std::move(rom));

    constexpr unsigned channel = 0;
    voice.write_register(channel_reg(0x30, channel), formatControl);
    voice.write_register(channel_reg(0x31, channel), 0x00);
    voice.write_register(channel_reg(0x32, channel), 0x01);
    voice.write_register(channel_reg(0x33, channel), 0x00); // loop anchor 0x000100
    voice.write_register(channel_reg(0x0a, channel), 0x00);
    voice.write_register(channel_reg(0x0b, channel), 0x20); // 32 samples before anchor
    voice.write_register(channel_reg(0x34, channel), 0x0f);
    voice.write_register(channel_reg(0x35, channel), 0x00);
    voice.write_register(channel_reg(0x36, channel), 0x00);
    voice.write_register(channel_reg(0x37, channel), 0x00); // one-shot
    voice.write_register(channel_reg(0x26, channel), 0xff);
    voice.write_register(channel_reg(0x27, channel), 0x00);
    voice.write_register(channel_reg(0x28, channel), 0x00);
    voice.write_register(channel_reg(0x29, channel), 0x00);
    voice.write_register(channel_reg(0x2a, channel), 0xff);
    voice.write_register(channel_reg(0x2b, channel), 0x00);
    voice.write_register(channel_reg(0x2c, channel), 0xff);
    voice.write_register(channel_reg(0x2d, channel), 0xff);
    voice.write_register(channel_reg(0x2e, channel), 0x00);
    voice.write_register(channel_reg(0x2f, channel), 0x00);
    voice.write_register(0x200 + 0xbe * 2, 0x00);
    voice.write_register(0x200 + 0xbe * 2 + 1, 0x80);
    voice.write_register(0x200 + 0x01 * 2, 0x00);
    voice.write_register(0x200 + 0x01 * 2 + 1, 0x80);
    assert(cs1x::triggerSwp00VoiceKeyOn(voice, channel));

    std::array<float, 256> left{};
    std::array<float, 256> right{};
    voice.render(left.data(), right.data(), left.size());
    double energy = 0.0;
    for (std::size_t i = 8; i < left.size(); ++i) {
        energy += static_cast<double>(left[i]) * left[i];
        energy += static_cast<double>(right[i]) * right[i];
    }
    return std::sqrt(energy / static_cast<double>((left.size() - 8) * 2));
}


std::array<float, 256> render_synthetic_dpcm_smoothing(std::uint8_t mode) {
    cs1x::Swp00 voice;
    std::vector<std::uint8_t> rom(4096);
    for (std::size_t i = 0; i < rom.size(); ++i) {
        // Same deterministic source bytes are used for every smoothing mode.
        rom[i] = static_cast<std::uint8_t>((i * 73u + (i >> 2u) * 19u + 0x35u) & 0xffu);
    }
    voice.set_wave_rom(std::move(rom));

    constexpr unsigned channel = 0;
    voice.write_register(channel_reg(0x30, channel),
                         static_cast<std::uint8_t>(0xc0u | 0x04u | (mode & 0x03u)));
    voice.write_register(channel_reg(0x31, channel), 0x00);
    voice.write_register(channel_reg(0x32, channel), 0x01);
    voice.write_register(channel_reg(0x33, channel), 0x00);
    voice.write_register(channel_reg(0x0a, channel), 0x00);
    voice.write_register(channel_reg(0x0b, channel), 0x20);
    voice.write_register(channel_reg(0x34, channel), 0x0f);
    voice.write_register(channel_reg(0x35, channel), 0x00);
    voice.write_register(channel_reg(0x36, channel), 0x00);
    voice.write_register(channel_reg(0x37, channel), 0x00);
    voice.write_register(channel_reg(0x26, channel), 0xff);
    voice.write_register(channel_reg(0x27, channel), 0x00);
    voice.write_register(channel_reg(0x28, channel), 0x00);
    voice.write_register(channel_reg(0x29, channel), 0x00);
    voice.write_register(channel_reg(0x2a, channel), 0xff);
    voice.write_register(channel_reg(0x2b, channel), 0x00);
    voice.write_register(channel_reg(0x2c, channel), 0xff);
    voice.write_register(channel_reg(0x2d, channel), 0xff);
    voice.write_register(channel_reg(0x2e, channel), 0x00);
    voice.write_register(channel_reg(0x2f, channel), 0x00);
    voice.write_register(0x200 + 0xbe * 2, 0x00);
    voice.write_register(0x200 + 0xbe * 2 + 1, 0x80);
    voice.write_register(0x200 + 0x01 * 2, 0x00);
    voice.write_register(0x200 + 0x01 * 2 + 1, 0x80);
    assert(cs1x::triggerSwp00VoiceKeyOn(voice, channel));

    std::array<float, 256> left{};
    std::array<float, 256> right{};
    voice.render(left.data(), right.data(), left.size());
    return left;
}


std::array<float, 256> render_synthetic_pcm_loop(std::uint8_t formatControl) {
    cs1x::Swp00 voice;
    std::vector<std::uint8_t> rom(4096, 0);
    for (std::size_t i = 0; i < rom.size() / 2; ++i) {
        const auto sample = static_cast<std::int16_t>(
            static_cast<int>((i * 1103u + 733u) % 26000u) - 13000);
        rom[i * 2] = static_cast<std::uint8_t>(sample & 0xff);
        rom[i * 2 + 1] = static_cast<std::uint8_t>(
            (static_cast<std::uint16_t>(sample) >> 8) & 0xff);
    }
    voice.set_wave_rom(std::move(rom));

    constexpr unsigned channel = 0;
    voice.write_register(channel_reg(0x30, channel), formatControl);
    voice.write_register(channel_reg(0x31, channel), 0x00);
    voice.write_register(channel_reg(0x32, channel), 0x01);
    voice.write_register(channel_reg(0x33, channel), 0x00); // loop anchor 0x100
    voice.write_register(channel_reg(0x0a, channel), 0x00);
    voice.write_register(channel_reg(0x0b, channel), 0x00); // no pre-loop
    voice.write_register(channel_reg(0x34, channel), 0x0f);
    voice.write_register(channel_reg(0x35, channel), 0x00);
    voice.write_register(channel_reg(0x36, channel), 0x00);
    voice.write_register(channel_reg(0x37, channel), 0x10); // 16-sample loop
    voice.write_register(channel_reg(0x26, channel), 0xff);
    voice.write_register(channel_reg(0x27, channel), 0x00);
    voice.write_register(channel_reg(0x28, channel), 0x00);
    voice.write_register(channel_reg(0x29, channel), 0x00);
    voice.write_register(channel_reg(0x2a, channel), 0xff);
    voice.write_register(channel_reg(0x2b, channel), 0x00);
    voice.write_register(channel_reg(0x2c, channel), 0xff);
    voice.write_register(channel_reg(0x2d, channel), 0xff);
    voice.write_register(channel_reg(0x2e, channel), 0x00);
    voice.write_register(channel_reg(0x2f, channel), 0x00);
    voice.write_register(0x200 + 0xbe * 2, 0x00);
    voice.write_register(0x200 + 0xbe * 2 + 1, 0x80);
    voice.write_register(0x200 + 0x01 * 2, 0x00);
    voice.write_register(0x200 + 0x01 * 2 + 1, 0x80);
    assert(cs1x::triggerSwp00VoiceKeyOn(voice, channel));

    std::array<float, 256> left{};
    std::array<float, 256> right{};
    voice.render(left.data(), right.data(), left.size());
    return left;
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


    // Verify all four hardware streaming formats reach the stereo renderer.
    // This catches regressions where PCM16 works but packed PCM12, PCM8 or
    // compressed DPCM silently decodes to zero or stops at the wrong offset.
    const auto pcm16Rms = render_synthetic_streaming_format(0x00);
    const auto pcm12Rms = render_synthetic_streaming_format(0x40);
    const auto pcm8Rms = render_synthetic_streaming_format(0x80);
    const auto dpcmRms = render_synthetic_streaming_format(0xc4); // scale=1, codec mode=0
    assert(pcm16Rms > 0.00001);
    assert(pcm12Rms > 0.00001);
    assert(pcm8Rms > 0.00001);
    assert(dpcmRms > 0.00001);



    // SWP00 DPCM low-bit modes are predictor smoothing selectors, not sample
    // offsets: 0=7/8, 1=3/4, 2=1/2, 3=0. With identical encoded bytes each
    // mode must render a distinct sequence.
    const std::array<std::array<float, 256>, 4> dpcmModes = {{
        render_synthetic_dpcm_smoothing(0),
        render_synthetic_dpcm_smoothing(1),
        render_synthetic_dpcm_smoothing(2),
        render_synthetic_dpcm_smoothing(3)
    }};
    for (std::size_t a = 0; a < dpcmModes.size(); ++a) {
        for (std::size_t b = a + 1; b < dpcmModes.size(); ++b) {
            bool differs = false;
            for (std::size_t i = 8; i < dpcmModes[a].size(); ++i) {
                if (std::abs(dpcmModes[a][i] - dpcmModes[b][i]) > 1.0e-7f) {
                    differs = true;
                    break;
                }
            }
            assert(differs);
        }
    }

    // The low six format bits are PCM loop-phase adjustment. A maximum
    // adjustment must change the rendered sequence once the 16-sample loop
    // wraps for all three PCM formats; DPCM reserves the low bits for codec
    // smoothing/scale controls instead.
    const auto verify_loop_fraction = [](std::uint8_t base, std::uint8_t adjusted) {
        const auto noFraction = render_synthetic_pcm_loop(base);
        const auto maxFraction = render_synthetic_pcm_loop(adjusted);
        bool changed = false;
        for (std::size_t i = 0; i < noFraction.size(); ++i) {
            if (std::abs(noFraction[i] - maxFraction[i]) > 1.0e-7f) {
                changed = true;
                break;
            }
        }
        assert(changed);
    };
    verify_loop_fraction(0x00, 0x3f); // PCM16
    verify_loop_fraction(0x40, 0x7f); // packed PCM12
    verify_loop_fraction(0x80, 0xbf); // PCM8

    // Measure the native SWP00 mixer transfer independently of any Yamaha
    // XG-to-register conversion. These tests characterize register semantics,
    // not CS1x firmware's mapping from XG Part values.
    const auto unityMixer = render_synthetic_mixer_voice(
        0x00, 0x00, 0x00, 0xff, 0xff, 0xff);
    const auto attenuatedMixer = render_synthetic_mixer_voice(
        0x40, 0x00, 0x00, 0xff, 0xff, 0xff);
    const auto minimumMixer = render_synthetic_mixer_voice(
        0xff, 0x00, 0x00, 0xff, 0xff, 0xff);
    assert(unityMixer.left > attenuatedMixer.left);
    assert(attenuatedMixer.left > minimumMixer.left);
    assert(unityMixer.right > attenuatedMixer.right);
    assert(attenuatedMixer.right > minimumMixer.right);

    // Native packed PAN uses the high nibble for left attenuation and the
    // low nibble for right attenuation. 0x0F / 0xF0 are hard L/R; 0x00
    // applies equal full-level attenuation to both outputs (centre).
    const auto hardLeftMixer = render_synthetic_mixer_voice(
        0x00, 0x0f, 0x00, 0xff, 0xff, 0xff);
    const auto hardRightMixer = render_synthetic_mixer_voice(
        0x00, 0xf0, 0x00, 0xff, 0xff, 0xff);
    const auto centreMixer = render_synthetic_mixer_voice(
        0x00, 0x00, 0x00, 0xff, 0xff, 0xff);
    assert(hardLeftMixer.left > 0.001);
    assert(hardLeftMixer.right < hardLeftMixer.left * 0.001);
    assert(hardRightMixer.right > 0.001);
    assert(hardRightMixer.left < hardRightMixer.right * 0.001);
    assert(centreMixer.left > 0.000001 && centreMixer.right > 0.000001);
    const auto centreDelta = std::abs(centreMixer.left - centreMixer.right);
    assert(centreDelta < std::max(centreMixer.left, centreMixer.right) * 0.001);

    // Dry attenuation is on the dry path; the send controls are separate
    // attenuation inputs and must not be mistaken for the Part PAN/GLO bytes.
    const auto dryMutedMixer = render_synthetic_mixer_voice(
        0x00, 0x00, 0xff, 0xff, 0xff, 0xff);
    assert(dryMutedMixer.left < unityMixer.left);
    assert(dryMutedMixer.right < unityMixer.right);

    std::cout << "SWP00 portable core tests passed.\n";
    return 0;
}
