#include "cs1x/swp00_mixer_calibration.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <string>

int main() {
    using namespace cs1x;

    Swp00MultiPartMixerCalibration calibration;
    std::array<std::uint8_t, Swp00MultiPartMixerCalibration::valueCount> curve{};
    for (std::size_t i = 0; i < curve.size(); ++i)
        curve[i] = static_cast<std::uint8_t>((i * 3U + 11U) & 0xffU);

    std::string error;
    assert(!calibration.setCurve(
        Swp00MixerParameter::Volume, curve,
        WaveMapEvidence::Hypothesis, "hypothesis only", &error));
    assert(!error.empty());
    assert(!calibration.hasCurve(Swp00MixerParameter::Volume));

    assert(!calibration.setCurve(
        Swp00MixerParameter::Volume, curve,
        WaveMapEvidence::SchematicVerified, "schematic confirms register address", &error));
    assert(!calibration.hasCurve(Swp00MixerParameter::Volume));

    assert(!calibration.setCurve(
        Swp00MixerParameter::Volume, curve,
        WaveMapEvidence::DumpVerified, "   ", &error));
    assert(!calibration.hasCurve(Swp00MixerParameter::Volume));

    assert(calibration.setCurve(
        Swp00MixerParameter::Volume, curve,
        WaveMapEvidence::DumpVerified,
        "synthetic unit-test register capture fixture", &error));
    assert(calibration.hasCurve(Swp00MixerParameter::Volume));
    assert(calibration.calibratedParameterCount() == 1);
    assert(calibration.map(Swp00MixerParameter::Volume, 0) == curve[0]);
    assert(calibration.map(Swp00MixerParameter::Volume, 64) == curve[64]);
    assert(calibration.map(Swp00MixerParameter::Volume, 127) == curve[127]);
    assert(calibration.map(Swp00MixerParameter::Pan, 64) == std::nullopt);
    assert(calibration.sourceNote(Swp00MixerParameter::Volume) ==
           "synthetic unit-test register capture fixture");

    calibration.clearCurve(Swp00MixerParameter::Volume);
    assert(!calibration.hasCurve(Swp00MixerParameter::Volume));
    assert(calibration.calibratedParameterCount() == 0);

    assert(calibration.setCurve(
        Swp00MixerParameter::Pan, curve, WaveMapEvidence::DumpVerified,
        "packed left/right PAN capture fixture", &error));
    assert(calibration.map(Swp00MixerParameter::Pan, 64) == curve[64]);
    calibration.clear();
    assert(calibration.calibratedParameterCount() == 0);
    assert(!calibration.map(Swp00MixerParameter::Pan, 64));

    std::cout << "SWP00 mixer calibration tests passed.\n";
    return 0;
}
