#include "cs1x/dsp_preview_processor.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <iostream>

int main() {
    using namespace cs1x;

    assert(parseDspPreviewPreset("off") == DspPreviewPreset::Off);
    assert(parseDspPreviewPreset("room") == DspPreviewPreset::Room);
    assert(parseDspPreviewPreset("hall") == DspPreviewPreset::Hall);
    assert(parseDspPreviewPreset("hall_chorus") == DspPreviewPreset::HallChorus);
    assert(parseDspPreviewPreset("chorus") == DspPreviewPreset::Chorus);
    assert(parseDspPreviewPreset("unknown") == DspPreviewPreset::Off);
    assert(dspPreviewPresetName(DspPreviewPreset::HallChorus) == "Hall + Chorus");

    constexpr std::size_t frames = 44100;
    std::array<float, frames * 2> audio{};
    audio[0] = 0.35f;
    audio[1] = 0.35f;

    DspPreviewProcessor fx;
    fx.configure(DspPreviewPreset::HallChorus, 28);
    fx.processInterleaved(audio.data(), frames);

    float peak = 0.0f;
    double tailEnergy = 0.0;
    double stereoDifference = 0.0;
    for (std::size_t i = 0; i < frames; ++i) {
        const float l = audio[i * 2];
        const float r = audio[i * 2 + 1];
        assert(std::isfinite(l) && std::isfinite(r));
        peak = std::max(peak, std::max(std::abs(l), std::abs(r)));
        if (i > 2500) tailEnergy += static_cast<double>(l) * l +
                                    static_cast<double>(r) * r;
        stereoDifference += std::abs(static_cast<double>(l) - r);
    }
    assert(peak < 0.95f);
    assert(tailEnergy > 0.001);
    assert(stereoDifference > 0.01);

    std::array<float, 16> untouched{};
    untouched[0] = 0.2f;
    fx.configure(DspPreviewPreset::Off, 28);
    fx.processInterleaved(untouched.data(), 8);
    assert(std::abs(untouched[0] - 0.2f) < 1.0e-7f);

    fx.configure(DspPreviewPreset::Room, 100);
    std::array<float, 1024> impulse{};
    impulse[0] = 0.2f;
    fx.processInterleaved(impulse.data(), 512);
    for (float value : impulse) assert(std::isfinite(value));

    std::cout << "DSP preview tests passed; peak=" << peak
              << " tailEnergy=" << tailEnergy
              << " stereoDifference=" << stereoDifference << "\n";
    return 0;
}
