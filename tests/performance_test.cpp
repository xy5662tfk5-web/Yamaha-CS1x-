#include "cs1x/performance.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

namespace {
std::vector<std::uint8_t> packet(std::uint8_t count,
                                 std::uint8_t addressHigh,
                                 std::uint8_t addressMid,
                                 std::uint8_t addressLow,
                                 const std::vector<std::uint8_t>& data) {
    assert(data.size() == count);
    std::vector<std::uint8_t> bytes;
    bytes.reserve(11 + data.size());
    bytes.insert(bytes.end(), {0xf0, 0x43, 0x00, 0x4b, 0x00,
                               count, addressHigh, addressMid, addressLow});
    bytes.insert(bytes.end(), data.begin(), data.end());
    std::uint32_t sum = 0;
    for (std::size_t i = 5; i < bytes.size(); ++i) sum += bytes[i];
    bytes.push_back(static_cast<std::uint8_t>((0x80u - (sum & 0x7fu)) & 0x7fu));
    bytes.push_back(0xf7);
    return bytes;
}

std::vector<std::uint8_t> buildPerformance(bool currentPage) {
    const std::uint8_t page = currentPage ? 0x60 : 0x70;
    const std::uint8_t middle = currentPage ? 0x00 : 0x05;
    std::vector<std::uint8_t> common(0x2e, 0x40);
    const std::array<std::uint8_t, 8> name = {'R','O','U','T','E','T','E','S'};
    std::copy(name.begin(), name.end(), common.begin());
    common[8] = 0x12;
    common[9] = 0x64;
    common[41] = 0x00;
    common[42] = 0x65;
    common[43] = 0x09;
    common[44] = 0x07;
    common[45] = 0x01;

    const std::size_t effectCount = currentPage ? 0x17 : 0x15;
    std::vector<std::uint8_t> effects(effectCount, 0x00);
    effects[0] = 0x01; effects[1] = 0x00; // Reverb type
    effects[2] = 0x41; effects[3] = 0x00; // Chorus type
    effects[4] = 0x05; effects[5] = 0x00; // Variation type
    effects[19] = 0x40;
    effects[20] = 0x30;
    if (currentPage) { effects[21] = 0x28; effects[22] = 0x20; }

    std::vector<std::uint8_t> controls(9, 0x40);
    controls[0] = 0x40; controls[1] = 0x0a; controls[2] = 0x00;
    controls[3] = 0x42; controls[7] = 0x01; controls[8] = 0x32;

    std::vector<std::uint8_t> bytes;
    auto append = [&bytes](const std::vector<std::uint8_t>& p) {
        bytes.insert(bytes.end(), p.begin(), p.end());
    };
    append(packet(0x2e, page, middle, 0x00, common));
    append(packet(static_cast<std::uint8_t>(effectCount), page, middle, 0x30, effects));
    append(packet(0x09, page, middle, 0x50, controls));

    for (std::uint8_t layer = 0; layer < 4; ++layer) {
        std::vector<std::uint8_t> data(0x29, 0x40);
        data[0] = (layer == 0) ? 0x3f : 0x00;
        data[1] = 0x00;
        data[2] = (layer == 0) ? 0x09 : 0x00;
        data[3] = 0x01; // poly
        data[4] = (layer == 0) ? 0x44 : 0x40; // +4 semitones on layer 1
        data[5] = 0x08; data[6] = 0x00; // detune bytes preserved
        data[7] = (layer == 0) ? 0x64 : 0x32;
        data[8] = 0x40; data[9] = 0x40;
        data[10] = 0x40; // center pan
        data[11] = (layer == 2) ? 60 : 0;
        data[12] = (layer == 2) ? 72 : 127;
        data[13] = 0x22; data[14] = 0x28; data[15] = 0x7f;
        data[16] = 0x02;
        data[17] = 0x40; data[18] = 0x40;
        data[19] = 0x40; data[20] = 0x40; data[21] = 0x40;
        data[22] = (layer == 1) ? 0x00 : 0x01; // layer 2 muted
        data[27] = (layer == 3) ? 110 : ((layer == 1) ? 1 : 40);
        data[28] = 127;
        data[19] = (layer == 0) ? 0x11 : 0x40;
        data[20] = (layer == 0) ? 0x22 : 0x40;
        data[21] = (layer == 0) ? 0x33 : 0x40;
        data[35] = (layer == 0) ? 0x55 : 0x40;
        data[40] = (layer == 0) ? 0x66 : 0x40;
        data[30] = 0x40; data[31] = 0x03;
        const std::uint8_t high = currentPage ? 0x60 : static_cast<std::uint8_t>(0x71 + layer);
        const std::uint8_t mid = currentPage ? static_cast<std::uint8_t>(layer + 1) : middle;
        append(packet(0x29, high, mid, 0x00, data));
    }
    return bytes;
}

std::vector<std::uint8_t> buildLegacyMu50XgBank() {
    std::vector<std::uint8_t> bytes;
    const auto append = [&bytes](const std::vector<std::uint8_t>& message) {
        bytes.insert(bytes.end(), message.begin(), message.end());
    };
    for (std::uint16_t slot = 0; slot < 128; ++slot) {
        std::vector<std::uint8_t> common(0x2e, 0x40);
        const std::string name = "MU50BANK";
        std::copy(name.begin(), name.end(), common.begin());
        common[8] = 0x12;
        common[9] = 0x64;
        common[41] = 0x00;
        common[42] = 0x65;
        common[43] = 0x09;
        common[44] = 0x07;
        common[45] = 0x01;

        std::vector<std::uint8_t> effects(0x15, 0x00);
        effects[0] = 0x01;
        effects[2] = 0x41;
        effects[4] = 0x05;
        effects[19] = 0x40;
        effects[20] = 0x30;
        std::vector<std::uint8_t> controls(0x09, 0x40);
        controls[1] = 0x0a;
        controls[2] = 0x00;
        controls[3] = 0x42;
        controls[7] = 0x01;
        controls[8] = 0x32;
        append(packet(0x2e, 0x70, static_cast<std::uint8_t>(slot), 0x00, common));
        append(packet(0x15, 0x70, static_cast<std::uint8_t>(slot), 0x30, effects));
        append(packet(0x09, 0x70, static_cast<std::uint8_t>(slot), 0x50, controls));

        for (std::uint8_t layer = 0; layer < 4; ++layer) {
            std::vector<std::uint8_t> data(0x29, 0x40);
            data[0] = 0;
            data[1] = 0;
            data[2] = layer == 0 ? static_cast<std::uint8_t>(slot) : 0;
            data[3] = 0x01;
            data[4] = 0x40;
            data[5] = 0x08;
            data[6] = 0x00;
            data[7] = 0x64;
            data[8] = 0x40;
            data[9] = 0x40;
            data[10] = 0x40;
            // Legacy generator bug: the generic 0x40 fill made both limits 64.
            data[11] = 0x40;
            data[12] = 0x40;
            data[22] = layer == 0 ? 1 : 0;
            data[27] = 1;
            data[28] = 127;
            data[31] = 0x03;
            append(packet(0x29, static_cast<std::uint8_t>(0x71 + layer),
                          static_cast<std::uint8_t>(slot), 0x00, data));
        }
    }
    return bytes;
}

}

int main() {

    // A RuntimeBundle created by the first MU50 XG Bank 0 generator had an
    // exact signature: 128 Bank-0 programs, layer 1 enabled, three muted
    // template layers, velocity 1..127, but all four key windows 64..64.
    // The compatibility migration must expand only that exact complete bank.
    auto legacyBank = cs1x::parsePerformanceBank(
        cs1x::splitSysEx(buildLegacyMu50XgBank()), true);
    assert(legacyBank.complete && legacyBank.performances.size() == 128);
    cs1x::DecodedPerformance legacyBefore;
    std::string legacyError;
    assert(cs1x::decodePerformance(legacyBank.performances[0],
                                   legacyBefore, true, &legacyError));
    for (const auto& layer : legacyBefore.layers) {
        assert(layer.noteLimitLow == 64 && layer.noteLimitHigh == 64);
        assert(layer.velocityLimitLow == 1 && layer.velocityLimitHigh == 127);
    }
    assert(cs1x::routePerformanceNoteOn(legacyBefore, 63, 100).empty());
    assert(cs1x::routePerformanceNoteOn(legacyBefore, 64, 100).size() == 1);

    std::string migrationDiagnostic;
    if (!cs1x::normalizeLegacyMu50XgBank0PerformanceNoteRanges(legacyBank,
                                                           &migrationDiagnostic)) {
        std::cerr << "Legacy MU50 bank migration rejected fixture: "
                  << migrationDiagnostic << std::endl;
        assert(false);
    }
    for (std::size_t slot = 0; slot < 128; ++slot) {
        cs1x::DecodedPerformance repaired;
        assert(cs1x::decodePerformance(legacyBank.performances[slot],
                                       repaired, true, &legacyError));
        for (const auto& layer : repaired.layers) {
            assert(layer.noteLimitLow == 0 && layer.noteLimitHigh == 127);
            assert(layer.velocityLimitLow == 1 && layer.velocityLimitHigh == 127);
            assert(layer.raw[11] == 0 && layer.raw[12] == 127);
        }
        assert(repaired.layers[0].voiceNumberRaw == slot);
        assert(repaired.layers[0].receivesNotes());
        for (std::size_t layer = 1; layer < 4; ++layer)
            assert(!repaired.layers[layer].receivesNotes());
        assert(cs1x::routePerformanceNoteOn(repaired, 0, 1).size() == 1);
        assert(cs1x::routePerformanceNoteOn(repaired, 127, 127).size() == 1);
    }
    assert(!cs1x::normalizeLegacyMu50XgBank0PerformanceNoteRanges(legacyBank));
    for (const bool currentPage : {false, true}) {
        const auto bytes = buildPerformance(currentPage);
        const auto messages = cs1x::splitSysEx(bytes);
        cs1x::Performance parsed;
        assert(messages.size() == 7);
        assert(cs1x::parsePerformance(messages, parsed));
        assert(parsed.displayName == "ROUTETES");
        assert(parsed.byteSize == (currentPage ? 319u : 317u));

        cs1x::DecodedPerformance decoded;
        std::string error;
        assert(cs1x::decodePerformance(parsed, decoded, true, &error));
        assert(decoded.currentEditBuffer == currentPage);
        assert(decoded.common.volume == 0x64);
        assert(decoded.common.arpeggiatorType == 0x09);
        assert(decoded.common.arpeggiatorSubdivision == 0x07);
        assert(decoded.common.arpeggiatorMode == 0x01);
        assert(decoded.common.reverbType[0] == 0x01);
        assert(decoded.common.chorusType[0] == 0x41);
        assert(decoded.common.hasCurrentEditBufferVariationSends == currentPage);

        const auto& layer0 = decoded.layers[0];
        assert(layer0.voiceBankMsb == 0x3f);
        assert(layer0.voiceNumberRaw == 0x09);
        assert(layer0.voiceNumber == 0x0a);
        assert(layer0.noteShiftSemitones() == 4);
        assert(layer0.detuneRaw[0] == 0x08 && layer0.detuneRaw[1] == 0x00);
        assert(layer0.detuneTenthsHz() == 0); // 0x80 packed detune is neutral
        auto detuneMin = layer0;
        detuneMin.detuneRaw = {0x00, 0x00};
        assert(detuneMin.detuneTenthsHz() == -128); // -12.8 Hz
        auto detuneMax = layer0;
        detuneMax.detuneRaw = {0x0f, 0x0f};
        assert(detuneMax.detuneTenthsHz() == 127); // +12.7 Hz
        assert(layer0.volume == 0x64);
        assert(layer0.receivesNotes());
        assert(layer0.panOffset() == 0);
        assert(layer0.filterCutoffOffset() == 0);
        assert(layer0.ampEgAttackOffset() == -47);  // raw 0x11 - center 0x40
        assert(layer0.ampEgDecayOffset() == -30);   // raw 0x22 - center 0x40
        assert(layer0.ampEgReleaseOffset() == -13); // raw 0x33 - center 0x40
        assert(layer0.ampEgSustainLevelOffset() == 0);
        assert(layer0.lfoSpeedOffset() == 0);
        assert(layer0.lfoAmplitudeDepthOffset() == 0);
        assert(layer0.lfoPitchDepthOffset() == 0);
        assert(layer0.lfoFilterDepthOffset() == 0);
        assert(layer0.filterEgAttackOffset() == 21); // raw 0x55 - center 0x40
        assert(layer0.filterEgDecayOffset() == 0);
        assert(layer0.filterEgSustainLevelOffset() == 0);
        assert(layer0.filterEgReleaseOffset() == 0);
        assert(layer0.pitchEgInitialLevelOffset() == 0);
        assert(layer0.pitchEgAttackTimeOffset() == 0);
        assert(layer0.pitchEgReleaseTimeOffset() == 0);
        assert(layer0.pitchEgReleaseLevelOffset() == 0);
        assert(layer0.pitchEgAttackLevelOffset() == 0);
        assert(layer0.pitchEgDecayTimeOffset() == 38); // raw 0x66 - center 0x40
        assert(layer0.lfoParametersInDocumentedRange());
        auto invalidLfo = layer0;
        invalidLfo.lfoAmplitudeDepthRaw = 0x20;
        assert(!invalidLfo.lfoParametersInDocumentedRange());

        const auto requests = cs1x::routePerformanceNoteOn(decoded, 64, 100);
        assert(requests.size() == 2); // layer 1 and layer 3; layer 2 is muted, layer 4 has velocity low=110
        assert(requests[0].layerIndex == 0);
        assert(requests[0].outputNote == 68);
        assert(requests[0].voiceBankMsb == 0x3f);
        assert(requests[0].voiceNumberRaw == 0x09);
        assert(requests[0].voiceNumber == 0x0a);
        assert(requests[0].rawLayerParameterBytes == decoded.layers[0].raw);
        assert(requests[0].detuneTenthsHz == 0);
        assert(requests[0].controlOffsets.ampEgAttack == -47);
        assert(requests[0].controlOffsets.ampEgDecay == -30);
        assert(requests[0].controlOffsets.ampEgRelease == -13);
        assert(requests[0].controlOffsets.filterEgAttack == 21);
        assert(requests[0].controlOffsets.pitchEgDecayTime == 38);
        assert(requests[0].controlOffsets.lfoParametersInDocumentedRange);
        assert(requests[0].rawLayerParameterBytes[19] == 0x11);
        assert(requests[0].rawLayerParameterBytes[20] == 0x22);
        assert(requests[0].rawLayerParameterBytes[21] == 0x33);
        assert(requests[0].rawLayerParameterBytes[35] == 0x55);
        assert(requests[0].rawLayerParameterBytes[40] == 0x66);
        assert(requests[1].layerIndex == 2);
        assert(requests[1].outputNote == 64);
        assert(requests[1].voiceNumber == 1); // raw SysEx 0 becomes PGM 1

        assert(cs1x::routePerformanceNoteOn(decoded, 50, 100).size() == 1);
        assert(cs1x::routePerformanceNoteOn(decoded, 64, 30).empty());

        auto damaged = parsed;
        damaged.messages[3].bytes[20] ^= 1;
        cs1x::DecodedPerformance rejected;
        assert(!cs1x::decodePerformance(damaged, rejected, true, &error));
        assert(!error.empty());
    }

    std::cout << "CS1x Performance semantic decoder and layer router tests passed.\n";
    return 0;
}
