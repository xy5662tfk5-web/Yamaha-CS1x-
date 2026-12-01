#include "cs1x/swp00_mixer_calibration.hpp"

#include <algorithm>
#include <utility>

namespace cs1x {

std::optional<std::size_t> Swp00MultiPartMixerCalibration::indexOf(
    Swp00MixerParameter parameter) noexcept {
    const auto value = static_cast<std::size_t>(parameter);
    if (value >= parameterCount)
        return std::nullopt;
    return value;
}

bool Swp00MultiPartMixerCalibration::setCurve(
    Swp00MixerParameter parameter,
    const std::array<std::uint8_t, valueCount>& rawRegisterValues,
    WaveMapEvidence evidence,
    std::string sourceNote,
    std::string* error) {
    if (error)
        error->clear();

    const auto index = indexOf(parameter);
    if (!index) {
        if (error) *error = "Invalid SWP00 mixer parameter";
        return false;
    }
    if (evidence != WaveMapEvidence::DumpVerified) {
        if (error) *error = "XG-to-SWP00 mixer curves require dump/firmware-verified evidence";
        return false;
    }
    if (sourceNote.find_first_not_of(" \t\r\n") == std::string::npos) {
        if (error) *error = "Mixer calibration requires a non-empty provenance note";
        return false;
    }

    auto& curve = curves_[*index];
    curve.values = rawRegisterValues;
    curve.evidence = evidence;
    curve.source = std::move(sourceNote);
    curve.configured = true;
    return true;
}

void Swp00MultiPartMixerCalibration::clearCurve(
    Swp00MixerParameter parameter) noexcept {
    const auto index = indexOf(parameter);
    if (!index)
        return;
    curves_[*index] = Curve{};
}

void Swp00MultiPartMixerCalibration::clear() noexcept {
    for (auto& curve : curves_)
        curve = Curve{};
}

std::optional<std::uint8_t> Swp00MultiPartMixerCalibration::map(
    Swp00MixerParameter parameter, std::uint8_t xgValue) const noexcept {
    const auto index = indexOf(parameter);
    if (!index || xgValue > 127)
        return std::nullopt;

    const auto& curve = curves_[*index];
    if (!curve.configured || curve.evidence != WaveMapEvidence::DumpVerified)
        return std::nullopt;

    return curve.values[xgValue];
}

bool Swp00MultiPartMixerCalibration::hasCurve(
    Swp00MixerParameter parameter) const noexcept {
    const auto index = indexOf(parameter);
    return index && curves_[*index].configured &&
           curves_[*index].evidence == WaveMapEvidence::DumpVerified;
}

std::size_t Swp00MultiPartMixerCalibration::calibratedParameterCount() const noexcept {
    return static_cast<std::size_t>(std::count_if(
        curves_.begin(), curves_.end(),
        [](const Curve& curve) {
            return curve.configured && curve.evidence == WaveMapEvidence::DumpVerified;
        }));
}

std::string_view Swp00MultiPartMixerCalibration::sourceNote(
    Swp00MixerParameter parameter) const noexcept {
    const auto index = indexOf(parameter);
    if (!index)
        return {};
    const auto& curve = curves_[*index];
    return curve.configured ? std::string_view(curve.source) : std::string_view{};
}

} // namespace cs1x
