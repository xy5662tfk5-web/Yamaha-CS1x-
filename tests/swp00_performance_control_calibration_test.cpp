#include "cs1x/swp00_performance_control_calibration.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <string>

int main() {
    using namespace cs1x;

    Swp00PerformanceControlCalibration calibration;
    std::string error;
    std::array<std::uint8_t, 128> attackCurve{};
    for (std::size_t i = 0; i < attackCurve.size(); ++i)
        attackCurve[i] = static_cast<std::uint8_t>((i * 3U + 7U) & 0xffU);
    attackCurve[0x40] = 0xa5;

    assert(!calibration.setCurve(19, 6, attackCurve,
                                 WaveMapEvidence::Hypothesis,
                                 "hypothesis-only test curve", &error));
    assert(!error.empty());
    assert(!calibration.hasCurve(19));
    assert(calibration.calibratedParameterCount() == 0);

    assert(!calibration.setCurve(0x29, 6, attackCurve,
                                 WaveMapEvidence::DumpVerified,
                                 "invalid parameter offset", &error));
    assert(!calibration.setCurve(19, 16, attackCurve,
                                 WaveMapEvidence::DumpVerified,
                                 "invalid SWP00 register", &error));
    assert(!calibration.setCurve(19, 6, attackCurve,
                                 WaveMapEvidence::DumpVerified,
                                 "   \t ", &error));
    std::array<std::uint8_t, 128> invalidDecaySpeed{};
    invalidDecaySpeed.fill(0x80);
    assert(!calibration.setCurve(21, 8, invalidDecaySpeed,
                                 WaveMapEvidence::DumpVerified,
                                 "would set the Key On release-trigger bit", &error));

    assert(calibration.setCurve(19, 6, attackCurve,
                                WaveMapEvidence::DumpVerified,
                                "fixture table: verified LUT behavior only", &error));
    assert(calibration.hasCurve(19));
    assert(calibration.targetRegister(19) == 6);
    assert(calibration.sourceNote(19) ==
           "fixture table: verified LUT behavior only");
    assert(calibration.calibratedParameterCount() == 1);

    std::array<std::uint8_t, 128> releaseCurve{};
    releaseCurve.fill(0x5c);
    assert(!calibration.setCurve(21, 6, releaseCurve,
                                 WaveMapEvidence::DumpVerified,
                                 "conflicting destination", &error));
    assert(calibration.calibratedParameterCount() == 1);

    std::array<std::uint8_t, 0x29> effective{};
    effective[19] = 0x40;
    effective[21] = 0x20;
    std::array<std::uint8_t, 16> controls{};
    controls.fill(0x11);
    const auto applied = calibration.apply(effective, controls);
    assert(applied == 1);
    assert(controls[6] == 0xa5);
    assert(controls[8] == 0x11); // no curve: profile value is retained
    assert(controls[15] == 0x11);

    calibration.clearCurve(19);
    assert(!calibration.hasCurve(19));
    assert(calibration.calibratedParameterCount() == 0);
    controls.fill(0x22);
    assert(calibration.apply(effective, controls) == 0);
    assert(controls[6] == 0x22);

    calibration.clear();
    assert(calibration.calibratedParameterCount() == 0);
    assert(!calibration.setCurve(0xff, 0xff, attackCurve,
                                 WaveMapEvidence::DumpVerified,
                                 "out-of-range values", &error));

    std::cout << "SWP00 Performance control calibration tests passed.\n";
    return 0;
}
