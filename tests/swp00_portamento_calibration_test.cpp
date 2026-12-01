#include "cs1x/swp00_portamento_calibration.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <string>

int main() {
    using namespace cs1x;

    Swp00PortamentoCalibration calibration;
    assert(!calibration.configured());
    assert(!calibration.framesForTime(64));

    std::array<std::uint32_t, Swp00PortamentoCalibration::valueCount> curve{};
    for (std::size_t i = 0; i < curve.size(); ++i)
        curve[i] = static_cast<std::uint32_t>(i * 441U);

    std::string error;
    assert(!calibration.setFrameCurve(
        curve, WaveMapEvidence::Hypothesis,
        "schematic-only time guess", &error));
    assert(!calibration.configured());

    auto invalid = curve;
    invalid[70] = invalid[69] - 1;
    assert(!calibration.setFrameCurve(
        invalid, WaveMapEvidence::DumpVerified,
        "measured CS1x Portamento time capture", &error));
    assert(!calibration.configured());

    invalid = curve;
    invalid[0] = 1;
    assert(!calibration.setFrameCurve(
        invalid, WaveMapEvidence::DumpVerified,
        "measured CS1x Portamento time capture", &error));
    assert(!calibration.configured());

    assert(!calibration.setFrameCurve(
        curve, WaveMapEvidence::DumpVerified, "  \t", &error));
    assert(!calibration.configured());

    assert(calibration.setFrameCurve(
        curve, WaveMapEvidence::DumpVerified,
        "measured CS1x Portamento time -> SWP00 output-frame transfer", &error));
    assert(calibration.configured());
    assert(calibration.framesForTime(0) == 0);
    assert(calibration.framesForTime(1) == 441);
    assert(calibration.framesForTime(64) == 28224);
    assert(calibration.framesForTime(127) == 56007);
    assert(calibration.sourceNote().find("measured CS1x") != std::string_view::npos);

    calibration.clear();
    assert(!calibration.configured());
    assert(!calibration.framesForTime(64));
    std::cout << "SWP00 Portamento calibration tests passed.\n";
}
