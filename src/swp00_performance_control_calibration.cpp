#include "cs1x/swp00_performance_control_calibration.hpp"

#include <algorithm>
#include <utility>

namespace cs1x {

bool Swp00PerformanceControlCalibration::setCurve(
    std::uint8_t layerParameterOffset,
    std::uint8_t swp00ControlRegisterIndex,
    const std::array<std::uint8_t, valueCount>& rawRegisterValues,
    WaveMapEvidence evidence,
    std::string sourceNote,
    std::string* error) {
    if (error) error->clear();
    if (layerParameterOffset >= parameterCount) {
        if (error) *error = "CS1x Layer parameter offset must be in 0x00..0x28";
        return false;
    }
    if (swp00ControlRegisterIndex >= controlRegisterCount) {
        if (error) *error = "SWP00 per-voice control register index must be in 0..15";
        return false;
    }
    if (evidence != WaveMapEvidence::DumpVerified) {
        if (error) *error = "CS1x-to-SWP00 Performance curves require dump/firmware-verified evidence";
        return false;
    }
    // SWP00 register 0x28 uses bit 7 as the envelope-release trigger. It
    // cannot be installed as a normal Key On control-profile value.
    if (swp00ControlRegisterIndex == 8 &&
        std::any_of(rawRegisterValues.begin(), rawRegisterValues.end(),
                    [](std::uint8_t value) { return (value & 0x80U) != 0; })) {
        if (error) *error = "SWP00 Decay Speed calibration cannot set the release-trigger bit";
        return false;
    }
    if (sourceNote.find_first_not_of(" \t\r\n") == std::string::npos) {
        if (error) *error = "Performance-control calibration requires a non-empty provenance note";
        return false;
    }

    for (std::size_t i = 0; i < curves_.size(); ++i) {
        if (i != layerParameterOffset && curves_[i].configured &&
            curves_[i].targetRegister == swp00ControlRegisterIndex) {
            if (error) *error = "A SWP00 control register can have only one calibrated CS1x source parameter";
            return false;
        }
    }

    auto& curve = curves_[layerParameterOffset];
    curve.values = rawRegisterValues;
    curve.targetRegister = swp00ControlRegisterIndex;
    curve.evidence = evidence;
    curve.source = std::move(sourceNote);
    curve.configured = true;
    return true;
}

void Swp00PerformanceControlCalibration::clearCurve(
    std::uint8_t layerParameterOffset) noexcept {
    if (layerParameterOffset < parameterCount)
        curves_[layerParameterOffset] = Curve{};
}

void Swp00PerformanceControlCalibration::clear() noexcept {
    for (auto& curve : curves_)
        curve = Curve{};
}

std::size_t Swp00PerformanceControlCalibration::apply(
    const std::array<std::uint8_t, parameterCount>& effectiveLayerParameters,
    std::array<std::uint8_t, controlRegisterCount>& controlRegisters) const noexcept {
    std::size_t applied = 0;
    for (std::size_t parameter = 0; parameter < curves_.size(); ++parameter) {
        const auto& curve = curves_[parameter];
        if (!curve.configured || curve.evidence != WaveMapEvidence::DumpVerified ||
            curve.targetRegister >= controlRegisters.size())
            continue;
        const auto value = effectiveLayerParameters[parameter];
        if (value >= valueCount)
            continue;
        controlRegisters[curve.targetRegister] = curve.values[value];
        ++applied;
    }
    return applied;
}

bool Swp00PerformanceControlCalibration::hasCurve(
    std::uint8_t layerParameterOffset) const noexcept {
    return layerParameterOffset < curves_.size() &&
           curves_[layerParameterOffset].configured &&
           curves_[layerParameterOffset].evidence == WaveMapEvidence::DumpVerified;
}

std::size_t Swp00PerformanceControlCalibration::calibratedParameterCount() const noexcept {
    return static_cast<std::size_t>(std::count_if(
        curves_.begin(), curves_.end(), [](const Curve& curve) {
            return curve.configured && curve.evidence == WaveMapEvidence::DumpVerified;
        }));
}

std::string_view Swp00PerformanceControlCalibration::sourceNote(
    std::uint8_t layerParameterOffset) const noexcept {
    if (layerParameterOffset >= curves_.size())
        return {};
    const auto& curve = curves_[layerParameterOffset];
    return curve.configured ? std::string_view(curve.source) : std::string_view{};
}

std::uint8_t Swp00PerformanceControlCalibration::targetRegister(
    std::uint8_t layerParameterOffset) const noexcept {
    if (layerParameterOffset >= curves_.size() ||
        !curves_[layerParameterOffset].configured)
        return 0xff;
    return curves_[layerParameterOffset].targetRegister;
}

} // namespace cs1x
