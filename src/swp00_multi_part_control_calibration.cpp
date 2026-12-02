#include "cs1x/swp00_multi_part_control_calibration.hpp"

#include <algorithm>
#include <utility>

namespace cs1x {

bool Swp00MultiPartControlCalibration::setCurve(
    std::uint8_t partParameterOffset,
    std::uint8_t swp00ControlRegisterIndex,
    const std::array<std::uint8_t, valueCount>& rawRegisterValues,
    WaveMapEvidence evidence,
    std::string sourceNote,
    std::string* error) {
    if (error) error->clear();
    if (partParameterOffset >= parameterCount) {
        if (error) *error = "XG Multi Part parameter offset must be in 0x00..0x28";
        return false;
    }
    if (swp00ControlRegisterIndex >= controlRegisterCount) {
        if (error) *error = "SWP00 per-voice control register index must be in 0..15";
        return false;
    }
    if (evidence != WaveMapEvidence::DumpVerified) {
        if (error) *error = "XG Multi Part control curves require dump/firmware-verified evidence";
        return false;
    }
    if (sourceNote.find_first_not_of(" \t\r\n") == std::string::npos) {
        if (error) *error = "Multi Part control calibration requires a non-empty provenance note";
        return false;
    }
    // SWP00 register 0x28 bit 7 triggers release; it is not a normal control value.
    if (swp00ControlRegisterIndex == 8 &&
        std::any_of(rawRegisterValues.begin(), rawRegisterValues.end(),
                    [](std::uint8_t value) { return (value & 0x80U) != 0; })) {
        if (error) *error = "SWP00 Decay Speed curve cannot set the release-trigger bit";
        return false;
    }
    for (std::size_t i = 0; i < curves_.size(); ++i) {
        if (i != partParameterOffset && curves_[i].configured &&
            curves_[i].targetRegister == swp00ControlRegisterIndex) {
            if (error) *error = "A SWP00 control register can have only one calibrated Multi Part source parameter";
            return false;
        }
    }

    auto& curve = curves_[partParameterOffset];
    curve.values = rawRegisterValues;
    curve.targetRegister = swp00ControlRegisterIndex;
    curve.evidence = evidence;
    curve.source = std::move(sourceNote);
    curve.configured = true;
    return true;
}

void Swp00MultiPartControlCalibration::clearCurve(
    std::uint8_t partParameterOffset) noexcept {
    if (partParameterOffset < curves_.size())
        curves_[partParameterOffset] = Curve{};
}

void Swp00MultiPartControlCalibration::clear() noexcept {
    for (auto& curve : curves_)
        curve = Curve{};
}

std::size_t Swp00MultiPartControlCalibration::apply(
    const std::array<std::uint8_t, parameterCount>& effectivePartParameters,
    std::array<std::uint8_t, controlRegisterCount>& controlRegisters) const noexcept {
    std::size_t applied = 0;
    for (std::size_t parameter = 0; parameter < curves_.size(); ++parameter) {
        const auto& curve = curves_[parameter];
        if (!curve.configured || curve.evidence != WaveMapEvidence::DumpVerified ||
            curve.targetRegister >= controlRegisters.size())
            continue;
        const auto value = effectivePartParameters[parameter];
        if (value >= valueCount)
            continue;
        controlRegisters[curve.targetRegister] = curve.values[value];
        ++applied;
    }
    return applied;
}

bool Swp00MultiPartControlCalibration::hasCurve(
    std::uint8_t partParameterOffset) const noexcept {
    return partParameterOffset < curves_.size() &&
           curves_[partParameterOffset].configured &&
           curves_[partParameterOffset].evidence == WaveMapEvidence::DumpVerified;
}

std::size_t Swp00MultiPartControlCalibration::calibratedParameterCount() const noexcept {
    return static_cast<std::size_t>(std::count_if(
        curves_.begin(), curves_.end(), [](const Curve& curve) {
            return curve.configured && curve.evidence == WaveMapEvidence::DumpVerified;
        }));
}

std::string_view Swp00MultiPartControlCalibration::sourceNote(
    std::uint8_t partParameterOffset) const noexcept {
    if (partParameterOffset >= curves_.size())
        return {};
    const auto& curve = curves_[partParameterOffset];
    return curve.configured ? std::string_view(curve.source) : std::string_view{};
}

std::uint8_t Swp00MultiPartControlCalibration::targetRegister(
    std::uint8_t partParameterOffset) const noexcept {
    if (partParameterOffset >= curves_.size() ||
        !curves_[partParameterOffset].configured)
        return 0xff;
    return curves_[partParameterOffset].targetRegister;
}

} // namespace cs1x
