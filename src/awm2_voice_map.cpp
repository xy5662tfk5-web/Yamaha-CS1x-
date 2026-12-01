#include "cs1x/awm2_voice_map.hpp"

#include <algorithm>
#include <utility>

namespace cs1x {
namespace {

Awm2VoiceMapStatus fail(std::string* error,
                        Awm2VoiceMapStatus status,
                        const char* message) {
    if (error) *error = message;
    return status;
}

bool rangesOverlap(std::uint8_t aLow, std::uint8_t aHigh,
                   std::uint8_t bLow, std::uint8_t bHigh) noexcept {
    return aLow <= bHigh && bLow <= aHigh;
}

Awm2VoiceMapResult result(Awm2VoiceMapStatus status, std::string message) {
    Awm2VoiceMapResult out;
    out.status = status;
    out.message = std::move(message);
    return out;
}

} // namespace

Awm2VoiceMapStatus Awm2VoiceMap::addZone(const Awm2VoiceZone& zone,
                                         std::string* error) {
    if (error) error->clear();
    if (zone.id.empty() || zone.sampleId.empty() || zone.sourceNote.empty() ||
        zone.programNumber < 1 || zone.programNumber > 128 ||
        zone.keyLow > zone.keyHigh || zone.velocityLow > zone.velocityHigh ||
        zone.rootKey > 127 || zone.bankMsb > 127 || zone.bankLsb > 127) {
        return fail(error, Awm2VoiceMapStatus::InvalidZone,
                    "Voice zone has an invalid ID, source, selector or key/velocity range");
    }

    for (const auto& existing : zones_) {
        if (existing.id == zone.id)
            return fail(error, Awm2VoiceMapStatus::DuplicateZoneId,
                        "Voice zone ID already exists");
        const bool sameProgram =
            existing.bankMsb == zone.bankMsb &&
            existing.bankLsb == zone.bankLsb &&
            existing.programNumber == zone.programNumber;
        const bool keyOverlap =
            rangesOverlap(existing.keyLow, existing.keyHigh, zone.keyLow, zone.keyHigh);
        const bool velocityOverlap =
            rangesOverlap(existing.velocityLow, existing.velocityHigh,
                          zone.velocityLow, zone.velocityHigh);
        if (sameProgram && keyOverlap && velocityOverlap)
            return fail(error, Awm2VoiceMapStatus::OverlappingZones,
                        "Voice zones overlap in both key and velocity ranges");
    }

    zones_.push_back(zone);
    return Awm2VoiceMapStatus::Prepared;
}

Awm2VoiceMapResult Awm2VoiceMap::prepareLayerNote(
    const LayerNoteRequest& request,
    std::uint8_t channel,
    const Awm2SampleMap& samples,
    const Swp00WaveBusMap& busMap,
    bool allowHypothesis) const {
    if (channel >= 32 || request.voiceNumber < 1 || request.voiceNumber > 128 ||
        request.inputNote > 127 || request.outputNote > 127 ||
        request.inputVelocity == 0 || request.inputVelocity > 127 ||
        request.voiceBankMsb > 127 || request.voiceBankLsb > 127) {
        return result(Awm2VoiceMapStatus::InvalidRequest,
                      "Layer note contains an invalid channel, bank, program, note or velocity");
    }

    const Awm2VoiceZone* selected = nullptr;
    for (const auto& zone : zones_) {
        if (zone.bankMsb != request.voiceBankMsb ||
            zone.bankLsb != request.voiceBankLsb ||
            zone.programNumber != request.voiceNumber)
            continue;
        if (request.outputNote < zone.keyLow || request.outputNote > zone.keyHigh ||
            request.inputVelocity < zone.velocityLow ||
            request.inputVelocity > zone.velocityHigh)
            continue;
        selected = &zone;
        break;
    }

    if (!selected)
        return result(Awm2VoiceMapStatus::NoMatchingZone,
                      "No voice zone matches this bank/program/key/velocity combination");

    if (selected->evidence == WaveMapEvidence::Hypothesis && !allowHypothesis)
        return result(Awm2VoiceMapStatus::EvidenceNotVerified,
                      "Selected voice zone is hypothesis-only");

    const auto* sample = samples.find(selected->sampleId);
    if (!sample)
        return result(Awm2VoiceMapStatus::MissingSample,
                      "Selected voice zone references a missing AWM2 sample record");

    Awm2SampleMap validator;
    const auto validation = validator.validate(*sample, busMap, allowHypothesis);
    if (!validation.valid()) {
        const auto status = validation.status == SampleMapStatus::EvidenceNotVerified
            ? Awm2VoiceMapStatus::EvidenceNotVerified
            : Awm2VoiceMapStatus::InvalidSample;
        return result(status, validation.message);
    }

    Awm2VoicePlaybackPlan plan;
    plan.zoneId = selected->id;
    plan.sampleId = selected->sampleId;
    plan.channel = channel;
    plan.layerIndex = request.layerIndex;
    plan.bankMsb = request.voiceBankMsb;
    plan.bankLsb = request.voiceBankLsb;
    plan.programNumber = request.voiceNumber;
    plan.inputNote = request.inputNote;
    plan.outputNote = request.outputNote;
    plan.velocity = request.inputVelocity;
    plan.rootKey = selected->rootKey;
    plan.semitoneOffset =
        static_cast<std::int16_t>(static_cast<int>(request.outputNote) -
                                  static_cast<int>(selected->rootKey));
    plan.fineTuneCents = selected->fineTuneCents;
    plan.volume = request.volume;
    plan.panRaw = request.panRaw;
    plan.chorusSend = request.chorusSend;
    plan.reverbSend = request.reverbSend;
    plan.variationSend = request.variationSend;
    plan.detuneRaw = request.detuneRaw;

    std::string error;
    if (!encodeSwp00SampleRegisterWrites(*sample, channel, busMap,
                                         plan.sampleRegisterWrites,
                                         allowHypothesis, &error))
        return result(Awm2VoiceMapStatus::InvalidSample, error);

    Awm2VoiceMapResult out;
    out.status = Awm2VoiceMapStatus::Prepared;
    out.plan = std::move(plan);
    return out;
}

std::string_view awm2VoiceMapStatusName(Awm2VoiceMapStatus status) noexcept {
    switch (status) {
    case Awm2VoiceMapStatus::Prepared: return "prepared";
    case Awm2VoiceMapStatus::InvalidRequest: return "invalid-request";
    case Awm2VoiceMapStatus::InvalidZone: return "invalid-zone";
    case Awm2VoiceMapStatus::DuplicateZoneId: return "duplicate-zone-id";
    case Awm2VoiceMapStatus::OverlappingZones: return "overlapping-zones";
    case Awm2VoiceMapStatus::NoMatchingZone: return "no-matching-zone";
    case Awm2VoiceMapStatus::MissingSample: return "missing-sample";
    case Awm2VoiceMapStatus::InvalidSample: return "invalid-sample";
    case Awm2VoiceMapStatus::EvidenceNotVerified: return "evidence-not-verified";
    }
    return "unknown";
}

} // namespace cs1x
