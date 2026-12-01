#include "cs1x/swp00_portamento_calibration.hpp"

#include <utility>

namespace cs1x {

bool Swp00PortamentoCalibration::setFrameCurve(
    const std::array<std::uint32_t, valueCount>& outputFrames,
    WaveMapEvidence evidence,
    std::string sourceNote,
    std::string* error) {
    if (error)
        error->clear();
    if (evidence != WaveMapEvidence::DumpVerified) {
        if (error) *error = "Portamento time curves require dump/firmware-verified evidence";
        return false;
    }
    if (sourceNote.find_first_not_of(" \t\r\n") == std::string::npos) {
        if (error) *error = "Portamento calibration requires a non-empty provenance note";
        return false;
    }
    if (outputFrames[0] != 0) {
        if (error) *error = "Portamento Time 0 must map to an immediate (zero-frame) transition";
        return false;
    }
    for (std::size_t i = 1; i < outputFrames.size(); ++i) {
        if (outputFrames[i] < outputFrames[i - 1]) {
            if (error) *error = "Portamento frame curve must be monotonically non-decreasing";
            return false;
        }
    }

    outputFrames_ = outputFrames;
    evidence_ = evidence;
    sourceNote_ = std::move(sourceNote);
    configured_ = true;
    return true;
}

void Swp00PortamentoCalibration::clear() noexcept {
    outputFrames_.fill(0);
    evidence_ = WaveMapEvidence::Hypothesis;
    sourceNote_.clear();
    configured_ = false;
}

std::optional<std::uint32_t> Swp00PortamentoCalibration::framesForTime(
    std::uint8_t portamentoTime) const noexcept {
    if (!configured_ || evidence_ != WaveMapEvidence::DumpVerified)
        return std::nullopt;
    return outputFrames_[portamentoTime];
}

} // namespace cs1x
