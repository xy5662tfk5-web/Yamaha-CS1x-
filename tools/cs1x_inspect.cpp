#include "cs1x/arpeggiator_type.hpp"
#include "cs1x/performance.hpp"
#include "cs1x/sysex.hpp"
#include "cs1x/voice_map.hpp"

#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
std::vector<std::uint8_t> read(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("Cannot open " + path);
    std::vector<std::uint8_t> bytes;
    for (std::istreambuf_iterator<char> it(in), end; it != end; ++it)
        bytes.push_back(static_cast<std::uint8_t>(static_cast<unsigned char>(*it)));
    if (in.bad()) throw std::runtime_error("Read error " + path);
    return bytes;
}

void printRawLayerPayload(const std::array<std::uint8_t, 0x29>& bytes) {
    const auto oldFlags = std::cout.flags();
    const auto oldFill = std::cout.fill();
    std::cout << " raw_layer=" << std::hex << std::setfill('0');
    for (const auto value : bytes)
        std::cout << std::setw(2) << static_cast<unsigned>(value);
    std::cout.flags(oldFlags);
    std::cout.fill(oldFill);
}

void print(const cs1x::Performance& performance, bool requireValidChecksums) {
    std::cout << "slot=" << unsigned(performance.slot)
              << " name=\"" << performance.displayName << "\""
              << " bytes=" << performance.byteSize
              << " checksum=" << (performance.checksumValid ? "valid" : "INVALID");

    cs1x::DecodedPerformance decoded;
    std::string error;
    if (!cs1x::decodePerformance(performance, decoded, requireValidChecksums, &error)) {
        std::cout << " parameter_decode=FAILED reason=\"" << error << "\"\n";
        return;
    }

    std::size_t activeLayers = 0;
    for (const auto& layer : decoded.layers)
        if (layer.receivesNotes()) ++activeLayers;

    const auto* arpeggiatorType =
        cs1x::findCs1xArpeggiatorTypeInfo(decoded.common.arpeggiatorType);
    std::cout << " parameter_decode=valid"
              << " layers=" << activeLayers
              << " common_volume=" << unsigned(decoded.common.volume)
              << " arp=" << unsigned(decoded.common.arpeggiatorType)
              << " arp_name="
              << (arpeggiatorType ? arpeggiatorType->name : std::string_view("unknown"))
              << " arp_type_list_row="
              << (arpeggiatorType ? unsigned(arpeggiatorType->dataListNumber) : 0u)
              << " arp_mode=" << unsigned(decoded.common.arpeggiatorMode)
              << '\n';

    for (std::size_t i = 0; i < decoded.layers.size(); ++i) {
        const auto& layer = decoded.layers[i];
        const auto voice = cs1x::resolveVoice(layer.voiceBankMsb, layer.voiceBankLsb, layer.voiceNumber);
        std::cout << "  layer=" << (i + 1)
                  << " enabled=" << (layer.receivesNotes() ? "yes" : "no")
                  << " bank=" << unsigned(layer.voiceBankMsb) << ':' << unsigned(layer.voiceBankLsb)
                  << " bank_label=" << voice.bankLabel
                  << " bank_kind=" << cs1x::voiceBankKindName(voice.kind)
                  << " voice=" << unsigned(layer.voiceNumber)
                  << " program_change=" << unsigned(layer.voiceNumberRaw)
                  << " voice_map=" << cs1x::voiceResolveStatusName(voice.status)
                  << " voice_name=" << (voice.hasVoiceName() ? voice.voiceName : std::string_view("-"))
                  << " shift=" << layer.noteShiftSemitones()
                  << " key=" << unsigned(layer.noteLimitLow) << '-' << unsigned(layer.noteLimitHigh)
                  << " velocity=" << unsigned(layer.velocityLimitLow) << '-' << unsigned(layer.velocityLimitHigh)
                  << " volume=" << unsigned(layer.volume)
                  << " pan_raw=" << unsigned(layer.panRaw)
                  << " sends=" << unsigned(layer.chorusSend) << '/'
                  << unsigned(layer.reverbSend) << '/' << unsigned(layer.variationSend)
                  << " detune_raw=" << unsigned(layer.detuneRaw[0]) << '/' << unsigned(layer.detuneRaw[1])
                  << " detune_offset_0p1Hz=" << layer.detuneTenthsHz()
                  << " filter_raw=" << unsigned(layer.filterCutoffRaw) << '/' << unsigned(layer.filterResonanceRaw)
                  << " aeg_raw=" << unsigned(layer.ampEgAttackRaw) << '/'
                  << unsigned(layer.ampEgDecayRaw) << '/' << unsigned(layer.ampEgReleaseRaw) << '/'
                  << unsigned(layer.ampEgSustainLevelRaw)
                  << " aeg_offset=" << layer.ampEgAttackOffset() << '/'
                  << layer.ampEgDecayOffset() << '/' << layer.ampEgReleaseOffset() << '/'
                  << layer.ampEgSustainLevelOffset()
                  << " feg_raw=" << unsigned(layer.filterEgAttackRaw) << '/'
                  << unsigned(layer.filterEgDecayRaw) << '/' << unsigned(layer.filterEgSustainRaw) << '/'
                  << unsigned(layer.filterEgReleaseRaw)
                  << " feg_offset=" << layer.filterEgAttackOffset() << '/'
                  << layer.filterEgDecayOffset() << '/' << layer.filterEgSustainLevelOffset() << '/'
                  << layer.filterEgReleaseOffset()
                  << " pitcheg_raw=" << unsigned(layer.pitchEgInitialLevelRaw) << '/'
                  << unsigned(layer.pitchEgAttackTimeRaw) << '/' << unsigned(layer.pitchEgReleaseTimeRaw) << '/'
                  << unsigned(layer.pitchEgReleaseLevelRaw) << '/' << unsigned(layer.pitchEgAttackLevelRaw) << '/'
                  << unsigned(layer.pitchEgDecayTimeRaw)
                  << " pitcheg_offset=" << layer.pitchEgInitialLevelOffset() << '/'
                  << layer.pitchEgAttackTimeOffset() << '/' << layer.pitchEgReleaseTimeOffset() << '/'
                  << layer.pitchEgReleaseLevelOffset() << '/' << layer.pitchEgAttackLevelOffset() << '/'
                  << layer.pitchEgDecayTimeOffset()
                  << " lfo_raw=" << unsigned(layer.lfoKeySync) << '/'
                  << unsigned(layer.lfoSpeedRaw) << '/' << unsigned(layer.lfoWave) << '/'
                  << unsigned(layer.lfoAmplitudeDepthRaw) << '/' << unsigned(layer.lfoPitchDepthRaw) << '/'
                  << unsigned(layer.lfoFilterDepthRaw)
                  << " lfo_offset=" << layer.lfoSpeedOffset() << '/'
                  << layer.lfoAmplitudeDepthOffset() << '/' << layer.lfoPitchDepthOffset() << '/'
                  << layer.lfoFilterDepthOffset()
                  << " lfo_range_valid=" << (layer.lfoParametersInDocumentedRange() ? "yes" : "no");
        printRawLayerPayload(layer.raw);
        std::cout << '\n';
    }
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 2 || argc > 3) {
        std::cerr << "Usage: cs1x_inspect <file.syx|file.bank> [--allow-invalid-checksums]\n";
        return 2;
    }
    const bool allow = argc == 3 && std::string(argv[2]) == "--allow-invalid-checksums";
    if (argc == 3 && !allow) {
        std::cerr << "Unknown option: " << argv[2] << '\n';
        return 2;
    }
    try {
        const auto raw = read(argv[1]);
        const auto messages = cs1x::splitSysEx(raw);
        std::cout << "file=" << argv[1] << " bytes=" << raw.size()
                  << " sysex_messages=" << messages.size() << '\n';

        const auto bank = cs1x::parsePerformanceBank(messages, !allow);
        if (bank.performances.size() > 1 || bank.complete) {
            std::cout << "bank_records=" << bank.performances.size()
                      << " prefix_messages=" << bank.prefixMessages.size()
                      << " trailing_messages=" << bank.trailingMessages.size()
                      << " checksum_failures=" << bank.checksumFailures
                      << " complete=" << (bank.complete ? "yes" : "no") << '\n';
            for (const auto& performance : bank.performances) print(performance, !allow);
            return bank.complete ? 0 : 1;
        }

        cs1x::Performance performance;
        if (cs1x::parsePerformance(messages, performance, !allow)) {
            print(performance, !allow);
            return performance.checksumValid ? 0 : 1;
        }
        std::cerr << "No complete CS1x Performance or 128-slot bank found.\n";
        return 1;
    } catch (const std::exception& error) {
        std::cerr << "cs1x_inspect: " << error.what() << '\n';
        return 2;
    }
}
