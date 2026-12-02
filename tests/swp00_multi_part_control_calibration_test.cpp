#include "cs1x/swp00_multi_part_control_calibration.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <string>

int main() {
    using namespace cs1x;

    Swp00MultiPartControlCalibration calibration;
    std::string error;
    std::array<std::uint8_t, 128> attackCurve{};
    attackCurve.fill(0x31);
    attackCurve[0x40] = 0x5a;
    attackCurve[0x50] = 0x66;

    assert(!calibration.setCurve(0x1a, 6, attackCurve,
                                 WaveMapEvidence::Hypothesis,
                                 "not verified", &error));
    assert(!calibration.hasCurve(0x1a));
    assert(!calibration.setCurve(0x29, 6, attackCurve,
                                 WaveMapEvidence::DumpVerified,
                                 "invalid Part offset", &error));
    assert(!calibration.setCurve(0x1a, 16, attackCurve,
                                 WaveMapEvidence::DumpVerified,
                                 "invalid SWP00 destination", &error));
    assert(!calibration.setCurve(0x1a, 6, attackCurve,
                                 WaveMapEvidence::DumpVerified,
                                 "  ", &error));

    assert(calibration.setCurve(
        0x1a, 6, attackCurve, WaveMapEvidence::DumpVerified,
        "fixture table: verifies Multi Part routing only", &error));
    assert(calibration.hasCurve(0x1a));
    assert(calibration.targetRegister(0x1a) == 6);
    assert(calibration.calibratedParameterCount() == 1);

    std::array<std::uint8_t, 128> releaseCurve{};
    releaseCurve.fill(0x80);
    assert(!calibration.setCurve(
        0x1c, 8, releaseCurve, WaveMapEvidence::DumpVerified,
        "must not set SWP00 release trigger", &error));

    std::array<std::uint8_t, 128> conflictingCurve{};
    assert(!calibration.setCurve(
        0x1c, 6, conflictingCurve, WaveMapEvidence::DumpVerified,
        "conflicting target", &error));

    std::array<std::uint8_t, 0x29> partParameters{};
    partParameters[0x1a] = 0x40;
    std::array<std::uint8_t, 16> controlRegisters{};
    controlRegisters.fill(0x11);
    assert(calibration.apply(partParameters, controlRegisters) == 1);
    assert(controlRegisters[6] == 0x5a);
    assert(controlRegisters[7] == 0x11);
    assert(controlRegisters[8] == 0x11);

    partParameters[0x1a] = 0x50;
    controlRegisters.fill(0x22);
    assert(calibration.apply(partParameters, controlRegisters) == 1);
    assert(controlRegisters[6] == 0x66);
    assert(controlRegisters[5] == 0x22);

    calibration.clearCurve(0x1a);
    assert(!calibration.hasCurve(0x1a));
    assert(calibration.calibratedParameterCount() == 0);
    controlRegisters.fill(0x33);
    assert(calibration.apply(partParameters, controlRegisters) == 0);
    assert(controlRegisters[6] == 0x33);

    calibration.clear();
    assert(calibration.calibratedParameterCount() == 0);
    std::cout << "SWP00 Multi Part control calibration tests passed.\n";
    return 0;
}
