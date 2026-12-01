#include "cs1x/swp00_voice_dispatcher.hpp"
#include "cs1x/swp00.hpp"

#include <algorithm>
#include <utility>

namespace cs1x {
namespace {
std::uint16_t channelRegister(std::uint8_t reg, std::uint8_t channel) noexcept {
    return static_cast<std::uint16_t>(
        ((reg & 0x3eU) << 5U) | (reg & 1U) | ((channel & 0x1fU) << 1U));
}
} // namespace

Swp00VoiceDispatcher::Swp00VoiceDispatcher(
    Swp00& swp,
    const Awm2VoiceMap& voices,
    const Awm2SampleMap& samples,
    const Swp00WaveBusMap& busMap) noexcept
    : swp_(swp), voices_(voices), samples_(samples), busMap_(busMap) {}

Swp00NoteOnResult Swp00VoiceDispatcher::noteOn(
    const DecodedPerformance& performance,
    std::uint8_t midiChannel,
    std::uint8_t note,
    std::uint8_t velocity,
    bool allowHypothesis) {
    Swp00NoteOnResult result;
    result.midiChannel = midiChannel;
    result.note = note;
    result.velocity = velocity;

    if (midiChannel > 15) {
        result.status = Swp00NoteOnStatus::InvalidMidiChannel;
        return result;
    }
    if (note > 127) {
        result.status = Swp00NoteOnStatus::InvalidNote;
        return result;
    }
    if (velocity == 0 || velocity > 127) {
        result.status = Swp00NoteOnStatus::InvalidVelocity;
        return result;
    }

    const auto requests = routePerformanceNoteOn(performance, note, velocity);
    if (requests.empty()) {
        result.status = Swp00NoteOnStatus::NoMatchingLayers;
        return result;
    }

    HeldNote held;
    held.midiChannel = midiChannel;
    held.note = note;
    result.layers.reserve(requests.size());
    held.voices.reserve(requests.size());

    for (const auto& request : requests) {
        Swp00LayerDispatchResult layerResult;
        layerResult.layerIndex = request.layerIndex;

        std::string error;
        const auto channel = findFirstInactiveSwp00Voice(swp_, &error);
        if (!channel) {
            if (!error.empty()) {
                layerResult.status = Swp00LayerDispatchStatus::RegisterWriteFailed;
                layerResult.message = std::move(error);
            } else {
                layerResult.status = Swp00LayerDispatchStatus::NoIdleVoice;
                layerResult.message = "All 32 SWP00 envelope channels are active";
            }
            result.layers.push_back(std::move(layerResult));
            continue;
        }

        // This channel is envelope-inactive and is about to be reassigned.
        // Detach any older held-note record (for example, a one-shot that
        // ended naturally while its MIDI key was still physically held), so
        // its later Note Off cannot release the new sound on this channel.
        for (auto& previousNote : heldNotes_) {
            auto& leases = previousNote.voices;
            leases.erase(
                std::remove_if(leases.begin(), leases.end(),
                               [channel](const VoiceLease& lease) {
                                   return lease.channel == *channel;
                               }),
                leases.end());
        }

        // A prior Note Off overwrites Decay Speed with bit 7 set and the
        // maximum Decay Level. Restore the pre-release pair before this
        // channel is keyed again, otherwise SWP00 keyon() treats it as an
        // immediate-release voice.
        auto& baseline = envelopeBaselines_[*channel];
        if (baseline.valid) {
            swp_.write_register(channelRegister(0x29, *channel), baseline.decayLevel);
            swp_.write_register(channelRegister(0x28, *channel), baseline.decaySpeed);
            baseline.valid = false;
        }

        const auto prepared = voices_.prepareLayerNote(
            request, *channel, samples_, busMap_, allowHypothesis);
        layerResult.voiceMapStatus = prepared.status;
        if (!prepared.prepared()) {
            layerResult.status = Swp00LayerDispatchStatus::VoiceMapRejected;
            layerResult.message = prepared.message;
            result.layers.push_back(std::move(layerResult));
            continue;
        }

        if (!prepared.plan.swp00Controls) {
            layerResult.status = Swp00LayerDispatchStatus::MissingVoiceControlProfile;
            layerResult.message = "The selected AWM2 zone has no explicit SWP00 0x20..0x2F control-register profile";
            result.layers.push_back(std::move(layerResult));
            continue;
        }

        if (!applySwp00CompletePlaybackAndKeyOn(
                swp_, prepared.plan, allowHypothesis, &error)) {
            layerResult.status = Swp00LayerDispatchStatus::RegisterWriteFailed;
            layerResult.message = std::move(error);
            result.layers.push_back(std::move(layerResult));
            continue;
        }

        layerResult.status = Swp00LayerDispatchStatus::Started;
        layerResult.channel = *channel;
        result.layers.push_back(std::move(layerResult));
        held.voices.push_back({request.layerIndex, *channel});
        ++result.startedVoiceCount;
    }

    if (held.voices.empty()) {
        result.status = Swp00NoteOnStatus::NoVoiceStarted;
        return result;
    }

    heldNotes_.push_back(std::move(held));
    result.status = result.startedVoiceCount == requests.size()
        ? Swp00NoteOnStatus::Started
        : Swp00NoteOnStatus::PartiallyStarted;
    return result;
}

Swp00NoteOffResult Swp00VoiceDispatcher::releaseHeldNote(
    std::vector<HeldNote>::iterator held,
    const std::array<std::uint8_t, 4>& releaseSpeedByLayer) {
    Swp00NoteOffResult result;
    result.midiChannel = held->midiChannel;
    result.note = held->note;
    for (const auto& lease : held->voices) {
        Swp00LayerReleaseResult layerResult;
        layerResult.layerIndex = lease.layerIndex;
        layerResult.channel = lease.channel;

        Swp00EnvelopeStatus envelope{};
        std::string error;
        if (!readSwp00VoiceEnvelopeStatus(swp_, lease.channel, envelope, &error)) {
            layerResult.status = Swp00LayerReleaseStatus::Failed;
            layerResult.message = std::move(error);
        } else if (!envelope.active) {
            layerResult.status = Swp00LayerReleaseStatus::AlreadyInactive;
            ++result.alreadyInactiveVoiceCount;
        } else {
            const auto decaySpeedAddress = channelRegister(0x28, lease.channel);
            const auto decayLevelAddress = channelRegister(0x29, lease.channel);
            const auto priorDecaySpeed = swp_.read_register(decaySpeedAddress);
            const auto priorDecayLevel = swp_.read_register(decayLevelAddress);
            if (!triggerSwp00VoiceRelease(
                    swp_, lease.channel, releaseSpeedByLayer[lease.layerIndex], &error)) {
                layerResult.status = Swp00LayerReleaseStatus::Failed;
                layerResult.message = std::move(error);
            } else {
                envelopeBaselines_[lease.channel] = {
                    priorDecaySpeed, priorDecayLevel, true
                };
                layerResult.status = Swp00LayerReleaseStatus::Released;
                ++result.releasedVoiceCount;
            }
        }
        result.layers.push_back(std::move(layerResult));
    }

    // The key has been released at the MIDI level. SWP00 retains its channels
    // until their release envelopes become inactive.
    heldNotes_.erase(held);
    result.status = Swp00NoteOffStatus::Released;
    return result;
}

Swp00NoteOffResult Swp00VoiceDispatcher::noteOff(
    std::uint8_t midiChannel,
    std::uint8_t note,
    const std::array<std::uint8_t, 4>& releaseSpeedByLayer) {
    Swp00NoteOffResult result;
    result.midiChannel = midiChannel;
    result.note = note;

    if (midiChannel > 15) {
        result.status = Swp00NoteOffStatus::InvalidMidiChannel;
        return result;
    }
    if (note > 127) {
        result.status = Swp00NoteOffStatus::NoMatchingHeldNote;
        return result;
    }
    if (std::any_of(releaseSpeedByLayer.begin(), releaseSpeedByLayer.end(),
                    [](std::uint8_t speed) { return speed > 0x7f; })) {
        result.status = Swp00NoteOffStatus::InvalidReleaseSpeed;
        return result;
    }

    const auto held = std::find_if(
        heldNotes_.begin(), heldNotes_.end(),
        [midiChannel, note](const HeldNote& candidate) {
            return candidate.midiChannel == midiChannel && candidate.note == note && !candidate.pendingRelease;
        });
    if (held == heldNotes_.end()) {
        result.status = Swp00NoteOffStatus::NoMatchingHeldNote;
        return result;
    }

    if (sustainPedalDown_[midiChannel]) {
        held->pendingRelease = true;
        held->releaseSpeedByLayer = releaseSpeedByLayer;
        result.status = Swp00NoteOffStatus::DeferredBySustain;
        return result;
    }
    return releaseHeldNote(held, releaseSpeedByLayer);
}


Swp00MidiNoteDispatchResult Swp00VoiceDispatcher::dispatchMidiNoteOn(
    const DecodedPerformance& performance,
    std::uint8_t midiChannel,
    std::uint8_t note,
    std::uint8_t velocity,
    const std::array<std::uint8_t, 4>& releaseSpeedByLayer,
    bool allowHypothesis) {
    Swp00MidiNoteDispatchResult result;
    if (velocity == 0) {
        result.interpretedAsNoteOff = true;
        result.noteOff = noteOff(midiChannel, note, releaseSpeedByLayer);
    } else {
        result.noteOn = noteOn(performance, midiChannel, note, velocity, allowHypothesis);
    }
    return result;
}

Swp00AllNotesOffResult Swp00VoiceDispatcher::allNotesOff(
    std::uint8_t midiChannel,
    const std::array<std::uint8_t, 4>& releaseSpeedByLayer) {
    Swp00AllNotesOffResult result;
    result.midiChannel = midiChannel;
    if (midiChannel > 15) {
        result.status = Swp00AllNotesOffStatus::InvalidMidiChannel;
        return result;
    }
    if (std::any_of(releaseSpeedByLayer.begin(), releaseSpeedByLayer.end(),
                    [](std::uint8_t speed) { return speed > 0x7f; })) {
        result.status = Swp00AllNotesOffStatus::InvalidReleaseSpeed;
        return result;
    }

    // Repeated notes are removed FIFO by noteOff(); loop until no held group
    // remains on this MIDI channel.
    while (true) {
        const auto held = std::find_if(
            heldNotes_.begin(), heldNotes_.end(),
            [midiChannel](const HeldNote& candidate) {
                return candidate.midiChannel == midiChannel && !candidate.pendingRelease;
            });
        if (held == heldNotes_.end())
            break;

        const auto note = held->note;
        auto released = noteOff(midiChannel, note, releaseSpeedByLayer);
        if (released.status != Swp00NoteOffStatus::Released &&
            released.status != Swp00NoteOffStatus::DeferredBySustain)
            break;
        result.releasedVoiceCount += released.releasedVoiceCount;
        ++result.noteGroupsReleased;
        result.notes.push_back(std::move(released));
    }
    result.status = Swp00AllNotesOffStatus::Completed;
    return result;
}

Swp00SustainResult Swp00VoiceDispatcher::setSustainPedal(
    std::uint8_t midiChannel, std::uint8_t value) {
    Swp00SustainResult result;
    result.midiChannel = midiChannel;
    if (midiChannel > 15) {
        result.status = Swp00SustainStatus::InvalidMidiChannel;
        return result;
    }

    const bool down = value >= 64;
    result.pedalDown = down;
    if (sustainPedalDown_[midiChannel] == down) {
        result.status = Swp00SustainStatus::Unchanged;
        return result;
    }

    sustainPedalDown_[midiChannel] = down;
    result.status = Swp00SustainStatus::Updated;
    if (down)
        return result;

    // Pedal-up flushes all Note Offs deferred while sustain was held.
    while (true) {
        const auto held = std::find_if(
            heldNotes_.begin(), heldNotes_.end(),
            [midiChannel](const HeldNote& candidate) {
                return candidate.midiChannel == midiChannel && candidate.pendingRelease;
            });
        if (held == heldNotes_.end())
            break;

        const auto speeds = held->releaseSpeedByLayer;
        auto released = releaseHeldNote(held, speeds);
        result.releasedVoiceCount += released.releasedVoiceCount;
        ++result.releasedNoteGroups;
        result.releasedNotes.push_back(std::move(released));
    }
    return result;
}

} // namespace cs1x
