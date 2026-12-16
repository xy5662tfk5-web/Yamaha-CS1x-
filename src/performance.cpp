#include "cs1x/performance.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace cs1x {
namespace {

bool fail(std::string* error, const char* message) {
    if (error) *error = message;
    return false;
}

bool validPayload(const SysExMessage& message,
                  std::uint8_t page,
                  std::uint8_t middle,
                  std::uint8_t low,
                  std::uint8_t expectedCount,
                  bool requireChecksum,
                  std::vector<std::uint8_t>& payload) {
    const auto& b = message.bytes;
    if (b.size() < 11 || b[0] != 0xf0 || b[1] != 0x43 || b[3] != 0x4b || b.back() != 0xf7)
        return false;
    const auto count = static_cast<std::size_t>(b[5]);
    if (count != expectedCount || b.size() != 11 + count ||
        b[6] != page || b[7] != middle || b[8] != low)
        return false;
    if (requireChecksum && !message.hasValidCs1xChecksum())
        return false;
    payload.assign(b.begin() + 9, b.begin() + static_cast<std::ptrdiff_t>(9 + count));
    return true;
}

int centered(std::uint8_t value) noexcept {
    return static_cast<int>(value) - 0x40;
}

} // namespace

int PerformanceLayer::noteShiftSemitones() const noexcept { return centered(noteShiftRaw); }
int decodeCs1xDetuneTenthsHz(
    const std::array<std::uint8_t, 2>& raw) noexcept {
    const auto packed = static_cast<std::uint8_t>(
        ((raw[0] & 0x0fU) << 4U) | (raw[1] & 0x0fU));
    return static_cast<int>(packed) - 0x80;
}

int PerformanceLayer::detuneTenthsHz() const noexcept {
    return decodeCs1xDetuneTenthsHz(detuneRaw);
}

int PerformanceLayer::velocitySensitivityOffset() const noexcept { return centered(velocitySensitivityOffsetRaw); }
int PerformanceLayer::panOffset() const noexcept { return centered(panRaw); }
int PerformanceLayer::filterCutoffOffset() const noexcept { return centered(filterCutoffRaw); }
int PerformanceLayer::filterResonanceOffset() const noexcept { return centered(filterResonanceRaw); }

int PerformanceLayer::ampEgAttackOffset() const noexcept { return centered(ampEgAttackRaw); }
int PerformanceLayer::ampEgDecayOffset() const noexcept { return centered(ampEgDecayRaw); }
int PerformanceLayer::ampEgReleaseOffset() const noexcept { return centered(ampEgReleaseRaw); }
int PerformanceLayer::ampEgSustainLevelOffset() const noexcept { return centered(ampEgSustainLevelRaw); }
int PerformanceLayer::lfoSpeedOffset() const noexcept { return centered(lfoSpeedRaw); }
int PerformanceLayer::lfoAmplitudeDepthOffset() const noexcept { return centered(lfoAmplitudeDepthRaw); }
int PerformanceLayer::lfoPitchDepthOffset() const noexcept { return centered(lfoPitchDepthRaw); }
int PerformanceLayer::lfoFilterDepthOffset() const noexcept { return centered(lfoFilterDepthRaw); }
int PerformanceLayer::filterEgAttackOffset() const noexcept { return centered(filterEgAttackRaw); }
int PerformanceLayer::filterEgDecayOffset() const noexcept { return centered(filterEgDecayRaw); }
int PerformanceLayer::filterEgSustainLevelOffset() const noexcept { return centered(filterEgSustainRaw); }
int PerformanceLayer::filterEgReleaseOffset() const noexcept { return centered(filterEgReleaseRaw); }
int PerformanceLayer::pitchEgInitialLevelOffset() const noexcept { return centered(pitchEgInitialLevelRaw); }
int PerformanceLayer::pitchEgAttackTimeOffset() const noexcept { return centered(pitchEgAttackTimeRaw); }
int PerformanceLayer::pitchEgReleaseTimeOffset() const noexcept { return centered(pitchEgReleaseTimeRaw); }
int PerformanceLayer::pitchEgReleaseLevelOffset() const noexcept { return centered(pitchEgReleaseLevelRaw); }
int PerformanceLayer::pitchEgAttackLevelOffset() const noexcept { return centered(pitchEgAttackLevelRaw); }
int PerformanceLayer::pitchEgDecayTimeOffset() const noexcept { return centered(pitchEgDecayTimeRaw); }

bool PerformanceLayer::lfoParametersInDocumentedRange() const noexcept {
    return lfoKeySync <= 2 && lfoWave <= 3 &&
           lfoAmplitudeDepthRaw >= 0x21 && lfoAmplitudeDepthRaw <= 0x5f &&
           lfoPitchDepthRaw >= 0x01 && lfoPitchDepthRaw <= 0x7f &&
           lfoFilterDepthRaw >= 0x31 && lfoFilterDepthRaw <= 0x4f;
}

PerformanceLayerControlOffsets PerformanceLayer::controlOffsets() const noexcept {
    return {
        static_cast<std::int8_t>(ampEgAttackOffset()),
        static_cast<std::int8_t>(ampEgDecayOffset()),
        static_cast<std::int8_t>(ampEgReleaseOffset()),
        static_cast<std::int8_t>(ampEgSustainLevelOffset()),
        static_cast<std::int8_t>(lfoSpeedOffset()),
        static_cast<std::int8_t>(lfoAmplitudeDepthOffset()),
        static_cast<std::int8_t>(lfoPitchDepthOffset()),
        static_cast<std::int8_t>(lfoFilterDepthOffset()),
        static_cast<std::int8_t>(filterEgAttackOffset()),
        static_cast<std::int8_t>(filterEgDecayOffset()),
        static_cast<std::int8_t>(filterEgSustainLevelOffset()),
        static_cast<std::int8_t>(filterEgReleaseOffset()),
        static_cast<std::int8_t>(pitchEgInitialLevelOffset()),
        static_cast<std::int8_t>(pitchEgAttackTimeOffset()),
        static_cast<std::int8_t>(pitchEgReleaseTimeOffset()),
        static_cast<std::int8_t>(pitchEgReleaseLevelOffset()),
        static_cast<std::int8_t>(pitchEgAttackLevelOffset()),
        static_cast<std::int8_t>(pitchEgDecayTimeOffset()),
        lfoParametersInDocumentedRange(),
        static_cast<std::int8_t>(filterCutoffOffset()),
        static_cast<std::int8_t>(filterResonanceOffset())
    };
}

std::array<std::uint8_t, 0x29>
PerformanceLayer::effectiveParameterBytes() const noexcept {
    auto bytes = raw;
    bytes[0] = voiceBankMsb;
    bytes[1] = voiceBankLsb;
    bytes[2] = voiceNumberRaw;
    bytes[3] = playModeRaw;
    bytes[4] = noteShiftRaw;
    bytes[5] = detuneRaw[0];
    bytes[6] = detuneRaw[1];
    bytes[7] = volume;
    bytes[8] = velocitySensitivityDepth;
    bytes[9] = velocitySensitivityOffsetRaw;
    bytes[10] = panRaw;
    bytes[11] = noteLimitLow;
    bytes[12] = noteLimitHigh;
    bytes[13] = chorusSend;
    bytes[14] = reverbSend;
    bytes[15] = variationSend;
    bytes[16] = lfoKeySync;
    bytes[17] = filterCutoffRaw;
    bytes[18] = filterResonanceRaw;
    bytes[19] = ampEgAttackRaw;
    bytes[20] = ampEgDecayRaw;
    bytes[21] = ampEgReleaseRaw;
    bytes[22] = receiveNoteMuteRaw;
    bytes[23] = pitchEgInitialLevelRaw;
    bytes[24] = pitchEgAttackTimeRaw;
    bytes[25] = pitchEgReleaseTimeRaw;
    bytes[26] = pitchEgReleaseLevelRaw;
    bytes[27] = velocityLimitLow;
    bytes[28] = velocityLimitHigh;
    bytes[29] = ampEgSustainLevelRaw;
    bytes[30] = lfoSpeedRaw;
    bytes[31] = lfoWave;
    bytes[32] = lfoAmplitudeDepthRaw;
    bytes[33] = lfoPitchDepthRaw;
    bytes[34] = lfoFilterDepthRaw;
    bytes[35] = filterEgAttackRaw;
    bytes[36] = filterEgDecayRaw;
    bytes[37] = filterEgSustainRaw;
    bytes[38] = filterEgReleaseRaw;
    bytes[39] = pitchEgAttackLevelRaw;
    bytes[40] = pitchEgDecayTimeRaw;
    return bytes;
}

bool PerformanceLayer::panIsRandom() const noexcept { return panRaw == 0; }
bool PerformanceLayer::receivesNotes() const noexcept { return receiveNoteMuteRaw != 0; }

bool decodePerformance(const Performance& source,
                       DecodedPerformance& decoded,
                       bool requireValidChecksums,
                       std::string* error) {
    if (error) error->clear();
    if (source.messages.size() != 7)
        return fail(error, "Performance must contain exactly seven SysEx messages");
    if (source.addressPage != 0x60 && source.addressPage != 0x70)
        return fail(error, "Unsupported CS1x Performance address page");
    if (requireValidChecksums && !source.checksumValid)
        return fail(error, "Performance contains one or more invalid CS1x checksums");

    const std::uint8_t page = source.addressPage;
    const std::uint8_t commonMiddle = page == 0x60 ? 0x00 : source.slot;
    const SysExMessage* commonHeader = nullptr;
    const SysExMessage* commonEffects = nullptr;
    const SysExMessage* commonControl = nullptr;
    std::array<const SysExMessage*, 4> layerMessages{};

    for (const auto& message : source.messages) {
        const auto& b = message.bytes;
        if (b.size() < 11) return fail(error, "Truncated Performance packet");
        if (b[6] == page && b[7] == commonMiddle && b[8] == 0x00 && b[5] == 0x2e) {
            if (commonHeader) return fail(error, "Duplicate common parameter block at address 0x00");
            commonHeader = &message;
        } else if (b[6] == page && b[7] == commonMiddle && b[8] == 0x30 &&
                   (b[5] == 0x15 || b[5] == 0x17)) {
            if (commonEffects) return fail(error, "Duplicate common effects block at address 0x30");
            commonEffects = &message;
        } else if (b[6] == page && b[7] == commonMiddle && b[8] == 0x50 && b[5] == 0x09) {
            if (commonControl) return fail(error, "Duplicate common controller block at address 0x50");
            commonControl = &message;
        } else if (b[5] == 0x29) {
            std::size_t layer = 4;
            if (page == 0x60 && b[6] == 0x60 && b[8] == 0x00 && b[7] >= 1 && b[7] <= 4)
                layer = static_cast<std::size_t>(b[7] - 1);
            else if (page == 0x70 && b[6] >= 0x71 && b[6] <= 0x74 &&
                     b[7] == source.slot && b[8] == 0x00)
                layer = static_cast<std::size_t>(b[6] - 0x71);
            if (layer >= 4 || layerMessages[layer])
                return fail(error, "Invalid or duplicate layer parameter block");
            layerMessages[layer] = &message;
        } else {
            return fail(error, "Unexpected packet in CS1x Performance");
        }
    }

    if (!commonHeader || !commonEffects || !commonControl ||
        std::any_of(layerMessages.begin(), layerMessages.end(), [](auto p) { return p == nullptr; }))
        return fail(error, "Performance is missing one or more common/layer blocks");

    std::vector<std::uint8_t> common0, effects, controls;
    if (!validPayload(*commonHeader, page, commonMiddle, 0x00, 0x2e,
                      requireValidChecksums, common0))
        return fail(error, "Invalid common block at address 0x00");
    const std::uint8_t effectCount = page == 0x60 ? 0x17 : 0x15;
    // Some edit-buffer captures use the 23-byte Current Performance common
    // block; factory/user banks carry the 21-byte User Performance version.
    if (!validPayload(*commonEffects, page, commonMiddle, 0x30, effectCount,
                      requireValidChecksums, effects))
        return fail(error, "Invalid common effects block at address 0x30");
    if (!validPayload(*commonControl, page, commonMiddle, 0x50, 0x09,
                      requireValidChecksums, controls))
        return fail(error, "Invalid common controller block at address 0x50");

    DecodedPerformance result;
    result.slot = source.slot;
    result.addressPage = page;
    result.currentEditBuffer = page == 0x60;

    auto& c = result.common;
    std::copy_n(common0.begin(), 8, c.name.begin());
    c.category = common0[8];
    c.volume = common0[9];
    std::copy_n(common0.begin() + 10, 6, c.scene1.begin());
    std::copy_n(common0.begin() + 16, 6, c.scene2.begin());
    std::copy_n(common0.begin() + 22, 6, c.knobValues.begin());
    for (std::size_t i = 0; i < 4; ++i) {
        c.knob6Parameters[i][0] = common0[28 + i * 2];
        c.knob6Parameters[i][1] = common0[29 + i * 2];
    }
    std::copy_n(common0.begin() + 36, 4, c.knob6Sensitivity.begin());
    c.knob3Parameter = common0[40];
    c.arpeggiatorTempoMsb = common0[41];
    c.arpeggiatorTempoLsb = common0[42];
    c.arpeggiatorType = common0[43];
    c.arpeggiatorSubdivision = common0[44];
    c.arpeggiatorMode = common0[45];

    std::copy_n(effects.begin(), 2, c.reverbType.begin());
    std::copy_n(effects.begin() + 2, 2, c.chorusType.begin());
    std::copy_n(effects.begin() + 4, 2, c.variationType.begin());
    for (std::size_t i = 0; i < 6; ++i) {
        c.variationParameters[i][0] = effects[6 + i * 2];
        c.variationParameters[i][1] = effects[7 + i * 2];
    }
    c.variationReserved = effects[18];
    c.footControllerVariationDepth = effects[19];
    c.sendChorusToReverb = effects[20];
    c.hasCurrentEditBufferVariationSends = effects.size() == 0x17;
    if (c.hasCurrentEditBufferVariationSends) {
        c.variationLayerReverbSend = effects[21];
        c.variationLayerChorusSend = effects[22];
    }

    c.modulationWheelFilterControl = controls[0];
    c.modulationWheelLfoPitchDepth = controls[1];
    c.modulationWheelLfoFilterDepth = controls[2];
    c.pitchBendControl = controls[3];
    c.footControllerFilterControl = controls[4];
    c.controlReserved = controls[5];
    c.footControllerLfoFilterDepth = controls[6];
    c.portamentoSwitch = controls[7];
    c.portamentoTime = controls[8];

    for (std::size_t layerIndex = 0; layerIndex < 4; ++layerIndex) {
        std::vector<std::uint8_t> data;
        const auto* message = layerMessages[layerIndex];
        const std::uint8_t high = page == 0x60 ? 0x60 : static_cast<std::uint8_t>(0x71 + layerIndex);
        const std::uint8_t middle = page == 0x60 ? static_cast<std::uint8_t>(layerIndex + 1) : source.slot;
        if (!validPayload(*message, high, middle, 0x00, 0x29, requireValidChecksums, data))
            return fail(error, "Invalid layer parameter block or byte count");

        auto& l = result.layers[layerIndex];
        std::copy_n(data.begin(), l.raw.size(), l.raw.begin());
        l.voiceBankMsb = data[0];
        l.voiceBankLsb = data[1];
        l.voiceNumberRaw = data[2];
        l.voiceNumber = static_cast<std::uint8_t>(data[2] + 1);
        l.playModeRaw = data[3];
        l.noteShiftRaw = data[4];
        l.detuneRaw = {data[5], data[6]};
        l.volume = data[7];
        l.velocitySensitivityDepth = data[8];
        l.velocitySensitivityOffsetRaw = data[9];
        l.panRaw = data[10];
        l.noteLimitLow = data[11];
        l.noteLimitHigh = data[12];
        l.chorusSend = data[13];
        l.reverbSend = data[14];
        l.variationSend = data[15];
        l.lfoKeySync = data[16];
        l.filterCutoffRaw = data[17];
        l.filterResonanceRaw = data[18];
        l.ampEgAttackRaw = data[19];
        l.ampEgDecayRaw = data[20];
        l.ampEgReleaseRaw = data[21];
        l.receiveNoteMuteRaw = data[22];
        l.pitchEgInitialLevelRaw = data[23];
        l.pitchEgAttackTimeRaw = data[24];
        l.pitchEgReleaseTimeRaw = data[25];
        l.pitchEgReleaseLevelRaw = data[26];
        l.velocityLimitLow = data[27];
        l.velocityLimitHigh = data[28];
        l.ampEgSustainLevelRaw = data[29];
        l.lfoSpeedRaw = data[30];
        l.lfoWave = data[31];
        l.lfoAmplitudeDepthRaw = data[32];
        l.lfoPitchDepthRaw = data[33];
        l.lfoFilterDepthRaw = data[34];
        l.filterEgAttackRaw = data[35];
        l.filterEgDecayRaw = data[36];
        l.filterEgSustainRaw = data[37];
        l.filterEgReleaseRaw = data[38];
        l.pitchEgAttackLevelRaw = data[39];
        l.pitchEgDecayTimeRaw = data[40];
    }

    decoded = std::move(result);
    return true;
}


bool normalizeLegacyMu50XgBank0PerformanceNoteRanges(
    PerformanceBank& bank, std::string* diagnostic) {
    if (diagnostic) diagnostic->clear();
    const auto reject = [diagnostic](const char* reason) {
        if (diagnostic) *diagnostic = reason;
        return false;
    };
    if (!bank.complete || bank.performances.size() != 128)
        return reject("bank is not a complete 128-slot Performance bank");

    // Validate the whole bank before changing any bytes. This signature is
    // specific to the old generated MU50 XG Bank 0 audition bank:
    // Bank 0, one active layer per program, four identical template layers,
    // velocity 1..127, and the erroneous key window 64..64 everywhere.
    std::array<DecodedPerformance, 128> decoded{};
    for (std::size_t slot = 0; slot < bank.performances.size(); ++slot) {
        const auto& source = bank.performances[slot];
        if (!source.checksumValid || source.addressPage != 0x70 ||
            source.slot != slot)
            return reject("slot page, number or checksum does not match legacy bank");

        std::string error;
        if (!decodePerformance(source, decoded[slot], true, &error))
            return reject("slot cannot be decoded as a checksum-valid Performance");

        const auto& performance = decoded[slot];
        if (performance.addressPage != 0x70 || performance.slot != slot)
            return reject("decoded slot address does not match bank position");

        const auto findPacket = [&source, slot](
            std::uint8_t address, std::uint8_t count) -> const SysExMessage* {
            for (const auto& message : source.messages) {
                const auto& bytes = message.bytes;
                if (bytes.size() == static_cast<std::size_t>(count) + 11 &&
                    bytes[0] == 0xf0 && bytes[1] == 0x43 &&
                    bytes[3] == 0x4b && bytes[5] == count &&
                    bytes[6] == 0x70 && bytes[7] == slot &&
                    bytes[8] == address && bytes.back() == 0xf7)
                    return &message;
            }
            return nullptr;
        };
        const auto* common = findPacket(0x00, 0x2e);
        const auto* effects = findPacket(0x30, 0x15);
        const auto* controls = findPacket(0x50, 0x09);
        if (!common || !effects || !controls)
            return reject("common, effect or controller packet is not the legacy template");
        const auto& commonBytes = common->bytes;
        if (commonBytes[9 + 8] != 0x12 ||
            commonBytes[9 + 9] != 0x64 ||
            !std::all_of(commonBytes.begin() + 9 + 10,
                         commonBytes.begin() + 9 + 41,
                         [](std::uint8_t value) { return value == 0x40; }) ||
            commonBytes[9 + 41] != 0x00 ||
            commonBytes[9 + 42] != 0x65 ||
            commonBytes[9 + 43] != 0x09 ||
            commonBytes[9 + 44] != 0x07 ||
            commonBytes[9 + 45] != 0x01)
            return reject("common block does not match legacy MU50 template");
        const auto& effectBytes = effects->bytes;
        const std::array<std::uint8_t, 21> expectedEffects{{
            0x01, 0x00, 0x41, 0x00, 0x05, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x00, 0x40, 0x30
        }};
        if (!std::equal(expectedEffects.begin(), expectedEffects.end(),
                        effectBytes.begin() + 9))
            return reject("effect block does not match legacy MU50 template");
        const auto& controlBytes = controls->bytes;
        const std::array<std::uint8_t, 9> expectedControls{{
            0x40, 0x0a, 0x00, 0x42, 0x40, 0x40, 0x40, 0x01, 0x32
        }};
        if (!std::equal(expectedControls.begin(), expectedControls.end(),
                        controlBytes.begin() + 9)) {
            std::string reason = "controller block differs from legacy MU50 template:";
            for (std::size_t i = 0; i < expectedControls.size(); ++i) {
                const auto actual = controlBytes[9 + i];
                if (actual != expectedControls[i])
                    reason += " offset " + std::to_string(i) + "=" +
                              std::to_string(actual);
            }
            if (diagnostic) *diagnostic = std::move(reason);
            return false;
        }

        for (std::size_t layerIndex = 0; layerIndex < performance.layers.size();
             ++layerIndex) {
            const auto& layer = performance.layers[layerIndex];
            const auto expectedProgram = layerIndex == 0
                ? static_cast<std::uint8_t>(slot) : std::uint8_t{0};
            const auto expectedReceive = layerIndex == 0
                ? std::uint8_t{1} : std::uint8_t{0};
            std::array<std::uint8_t, 0x29> expectedLayer{};
            expectedLayer.fill(0x40);
            expectedLayer[0] = 0;
            expectedLayer[1] = 0;
            expectedLayer[2] = expectedProgram;
            expectedLayer[3] = 0x01;
            expectedLayer[4] = 0x40;
            expectedLayer[5] = 0x08;
            expectedLayer[6] = 0x00;
            expectedLayer[7] = 0x64;
            expectedLayer[11] = 0x40;
            expectedLayer[12] = 0x40;
            expectedLayer[22] = expectedReceive;
            expectedLayer[27] = 1;
            expectedLayer[28] = 127;
            expectedLayer[31] = 0x03;
            if (layer.raw != expectedLayer ||
                layer.voiceBankMsb != 0 || layer.voiceBankLsb != 0 ||
                layer.voiceNumberRaw != expectedProgram ||
                layer.noteLimitLow != 0x40 || layer.noteLimitHigh != 0x40 ||
                layer.receiveNoteMuteRaw != expectedReceive ||
                layer.velocityLimitLow != 1 || layer.velocityLimitHigh != 127)
                return reject("layer payload does not match legacy MU50 single-key template");
        }
    }

    for (std::size_t slot = 0; slot < bank.performances.size(); ++slot) {
        auto& source = bank.performances[slot];
        for (std::size_t layerIndex = 0; layerIndex < 4; ++layerIndex) {
            const auto expectedAddress = static_cast<std::uint8_t>(0x71 + layerIndex);
            auto message = std::find_if(
                source.messages.begin(), source.messages.end(),
                [expectedAddress, slot](const SysExMessage& candidate) {
                    const auto& bytes = candidate.bytes;
                    return bytes.size() == 0x29 + 11 &&
                           bytes[0] == 0xf0 && bytes[1] == 0x43 &&
                           bytes[3] == 0x4b && bytes[5] == 0x29 &&
                           bytes[6] == expectedAddress &&
                           bytes[7] == slot && bytes[8] == 0x00 &&
                           bytes.back() == 0xf7;
                });
            if (message == source.messages.end())
                return reject("layer packet missing during legacy bank patch");

            auto& bytes = message->bytes;
            bytes[9 + 11] = 0;
            bytes[9 + 12] = 127;
            std::uint32_t sum = 0;
            for (std::size_t i = 5; i < bytes.size() - 2; ++i)
                sum += bytes[i];
            bytes[bytes.size() - 2] = static_cast<std::uint8_t>(
                (0x80u - (sum & 0x7fu)) & 0x7fu);
        }
        source.checksumValid = true;
    }
    return true;
}

void routePerformanceNoteOnInto(
    const DecodedPerformance& performance,
    std::uint8_t note,
    std::uint8_t velocity,
    FixedCapacityVector<LayerNoteRequest, 4>& requests) {
    requests.clear();
    if (note > 127 || velocity == 0 || velocity > 127)
        return;

    for (std::size_t i = 0; i < performance.layers.size(); ++i) {
        const auto& layer = performance.layers[i];
        if (!layer.receivesNotes()) continue;
        if (layer.noteLimitLow > layer.noteLimitHigh ||
            layer.velocityLimitLow > layer.velocityLimitHigh)
            continue;
        if (note < layer.noteLimitLow || note > layer.noteLimitHigh ||
            velocity < layer.velocityLimitLow || velocity > layer.velocityLimitHigh)
            continue;

        const int transposed = static_cast<int>(note) + layer.noteShiftSemitones();
        if (transposed < 0 || transposed > 127)
            continue;

        LayerNoteRequest request;
        request.layerIndex = static_cast<std::uint8_t>(i);
        request.voiceBankMsb = layer.voiceBankMsb;
        request.voiceBankLsb = layer.voiceBankLsb;
        request.voiceNumberRaw = layer.voiceNumberRaw;
        request.voiceNumber = layer.voiceNumber;
        request.inputNote = note;
        request.outputNote = static_cast<std::uint8_t>(transposed);
        request.inputVelocity = velocity;
        request.volume = layer.volume;
        request.panRaw = layer.panRaw;
        request.velocitySensitivityDepth = layer.velocitySensitivityDepth;
        request.velocitySensitivityOffsetRaw = layer.velocitySensitivityOffsetRaw;
        request.chorusSend = layer.chorusSend;
        request.reverbSend = layer.reverbSend;
        request.variationSend = layer.variationSend;
        request.detuneRaw = layer.detuneRaw;
        request.detuneTenthsHz = static_cast<std::int16_t>(layer.detuneTenthsHz());
        request.rawLayerParameterBytes = layer.raw;
        request.effectiveLayerParameterBytes = layer.effectiveParameterBytes();
        request.controlOffsets = layer.controlOffsets();
        request.commonParameters = performance.common;
        requests.push_back(request);
    }
}

std::vector<LayerNoteRequest> routePerformanceNoteOn(
    const DecodedPerformance& performance,
    std::uint8_t note,
    std::uint8_t velocity) {
    FixedCapacityVector<LayerNoteRequest, 4> fixedRequests;
    routePerformanceNoteOnInto(performance, note, velocity, fixedRequests);
    std::vector<LayerNoteRequest> result;
    result.reserve(fixedRequests.size());
    for (const auto& request : fixedRequests)
        result.push_back(request);
    return result;
}
} // namespace cs1x
