#include "cs1x/cs1x_runtime_session.hpp"
#include "cs1x/voice_map.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

namespace {
namespace fs = std::filesystem;
using namespace cs1x;

std::vector<std::uint8_t> makePacket(
    std::uint8_t count, std::uint8_t high, std::uint8_t middle,
    std::uint8_t low, const std::vector<std::uint8_t>& data) {
    assert(data.size() == count);
    std::vector<std::uint8_t> bytes;
    bytes.insert(bytes.end(), {0xf0, 0x43, 0x00, 0x4b, 0x00,
                               count, high, middle, low});
    bytes.insert(bytes.end(), data.begin(), data.end());
    std::uint32_t sum = 0;
    for (std::size_t i = 5; i < bytes.size(); ++i)
        sum += bytes[i];
    bytes.push_back(static_cast<std::uint8_t>(
        (0x80u - (sum & 0x7fu)) & 0x7fu));
    bytes.push_back(0xf7);
    return bytes;
}

std::vector<std::uint8_t> makePerformanceSysEx(
    std::uint8_t bankMsb = 0x3f, std::uint8_t bankLsb = 0,
    std::uint8_t programRaw = 0, std::uint8_t page = 0x60,
    std::uint8_t slot = 0, const std::string& name = {},
    bool legacyMu50Template = false) {
    const std::uint8_t commonMiddle = page == 0x70 ? slot : 0x00;
    std::vector<std::uint8_t> common(0x2e, 0x40);
    const std::array<std::uint8_t, 8> currentName{{'R','U','N','T','I','M','E','1'}};
    std::copy(currentName.begin(), currentName.end(), common.begin());
    if (page == 0x70) {
        const std::array<std::uint8_t, 8> bankName{{
            'S','L','O','T',
            static_cast<std::uint8_t>('0' + (slot / 1000) % 10),
            static_cast<std::uint8_t>('0' + (slot / 100) % 10),
            static_cast<std::uint8_t>('0' + (slot / 10) % 10),
            static_cast<std::uint8_t>('0' + slot % 10)
        }};
        std::copy(bankName.begin(), bankName.end(), common.begin());
        if (!name.empty()) {
            std::fill(common.begin(), common.begin() + 8, static_cast<std::uint8_t>(' '));
            std::copy_n(name.begin(), std::min<std::size_t>(name.size(), 8),
                        common.begin());
        }
    }
    common[8] = 0x12;
    common[9] = 0x64;
    common[41] = 0x00;
    common[42] = 0x65;
    common[43] = 0x09;
    common[44] = 0x07;
    common[45] = 0x01;

    const std::uint8_t effectsSize = page == 0x70 ? 0x15 : 0x17;
    std::vector<std::uint8_t> effects(effectsSize, 0x00);
    effects[0] = 0x01;
    effects[1] = 0x00;
    effects[2] = 0x41;
    effects[3] = 0x00;
    effects[4] = 0x05;
    effects[5] = 0x00;
    effects[19] = 0x40;
    effects[20] = 0x30;
    if (effects.size() > 21) {
        effects[21] = 0x28;
        effects[22] = 0x20;
    }

    std::vector<std::uint8_t> controls(9, 0x40);
    controls[0] = 0x40;
    controls[1] = 0x0a;
    controls[2] = 0x00;
    controls[3] = 0x42;
    controls[7] = 0x01;
    controls[8] = 0x32;

    std::vector<std::uint8_t> bytes;
    const auto append = [&bytes](const std::vector<std::uint8_t>& packet) {
        bytes.insert(bytes.end(), packet.begin(), packet.end());
    };
    append(makePacket(0x2e, page, commonMiddle, 0x00, common));
    append(makePacket(effectsSize, page, commonMiddle, 0x30, effects));
    append(makePacket(0x09, page, commonMiddle, 0x50, controls));

    for (std::uint8_t layer = 0; layer < 4; ++layer) {
        std::vector<std::uint8_t> data(0x29, 0x40);
        data[0] = legacyMu50Template ? 0x00 : (layer == 0 ? bankMsb : 0x00);
        data[1] = legacyMu50Template ? 0x00 : (layer == 0 ? bankLsb : 0x00);
        data[2] = legacyMu50Template
            ? (layer == 0 ? slot : 0x00)
            : (layer == 0 ? programRaw : 0x00); // MIDI Program Change / Data List +1
        data[3] = 0x01;
        data[4] = 0x40;
        data[5] = 0x08;
        data[6] = 0x00;
        data[7] = 0x64;
        data[8] = 0x40;
        data[9] = 0x40;
        data[10] = 0x40;
        data[11] = legacyMu50Template ? 0x40 : 0x00;
        data[12] = legacyMu50Template ? 0x40 : 0x7f;
        data[13] = 0x22;
        data[14] = 0x28;
        data[15] = 0x7f;
        data[16] = 0x02;
        data[17] = 0x40;
        data[18] = 0x40;
        data[19] = 0x40;
        data[20] = 0x40;
        data[21] = 0x40;
        data[22] = layer == 0 ? 0x01 : 0x00;
        data[27] = 0x01;
        data[28] = 0x7f;
        data[29] = 0x40;
        data[30] = 0x40;
        data[31] = 0x03;
        data[35] = 0x40;
        data[40] = 0x40;
        if (legacyMu50Template) {
            // Match the exact old generator template (all unspecified layer
            // fields remained at the generic 0x40 fill value).
            for (std::size_t offset = 13; offset <= 21; ++offset)
                data[offset] = 0x40;
            for (std::size_t offset = 23; offset <= 26; ++offset)
                data[offset] = 0x40;
            data[29] = 0x40;
            data[30] = 0x40;
            data[31] = 0x03;
            for (std::size_t offset = 32; offset <= 40; ++offset)
                data[offset] = 0x40;
        }
        if (page == 0x70) {
            append(makePacket(0x29, static_cast<std::uint8_t>(0x71 + layer),
                              slot, 0x00, data));
        } else {
            append(makePacket(0x29, page,
                              static_cast<std::uint8_t>(layer + 1), 0x00, data));
        }
    }
    return bytes;
}

std::vector<std::uint8_t> makePerformanceBank() {
    std::vector<std::uint8_t> bank;
    for (std::uint16_t slot = 0; slot < 128; ++slot) {
        // Slot 12 deliberately references a selector absent from the fixture
        // voice map, proving unsupported programs are rejected before switching.
        const auto bankMsb = slot == 12 ? 0x00 : 0x3f;
        const auto performance = makePerformanceSysEx(
            bankMsb, 0, 0, 0x70, static_cast<std::uint8_t>(slot));
        bank.insert(bank.end(), performance.begin(), performance.end());
    }
    return bank;
}

std::vector<std::uint8_t> makeLegacyMu50XgBank0PerformanceBank() {
    std::vector<std::uint8_t> bank;
    for (std::uint16_t slot = 0; slot < 128; ++slot) {
        const auto performance = makePerformanceSysEx(
            0, 0, static_cast<std::uint8_t>(slot), 0x70,
            static_cast<std::uint8_t>(slot), "MU50BANK", true);
        bank.insert(bank.end(), performance.begin(), performance.end());
    }
    return bank;
}

void writeBytes(const fs::path& path, const std::vector<std::uint8_t>& bytes) {
    std::ofstream out(path, std::ios::binary);
    assert(out.good());
    out.write(reinterpret_cast<const char*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
    assert(out.good());
}

void writeText(const fs::path& path, const std::string& text) {
    std::ofstream out(path);
    assert(out.good());
    out << text;
    assert(out.good());
}

std::string makeRuntimeIni(const std::string& wave1Path,
                           std::uint32_t wave1Crc,
                           std::uint32_t wave2Crc,
                           bool includeElementIndex = false,
                           bool includeWave2 = true) {
    std::ostringstream out;
    out << "format=CS1X_RUNTIME_BUNDLE_" << (includeElementIndex ? "V3" : "V2") << "\n"
        << "wave_rom_1=" << wave1Path << "\n"
        << "wave_rom_1_crc32=" << wave1Crc << "\n"
        << "wave_rom_2=" << (includeWave2 ? "wave2.bin" : "NO_DUMP") << "\n"
        << "wave_rom_2_crc32=" << (includeWave2 ? std::to_string(wave2Crc) : "NO_DUMP") << "\n"
        << "performance=performance.syx\n"
        << "wave_windows=wave_windows.psv\n"
        << "samples=samples.psv\n"
        << "voices=voices.psv\n"
        << "release_by_layer=0x35,0x35,0x35,0x35\n"
        << "release_by_part=0x35,0x35,0x35,0x35,0x35,0x35,0x35,0x35,"
           "0x35,0x35,0x35,0x35,0x35,0x35,0x35,0x35\n";
    return out.str();
}

std::string makeVoiceRecord(std::uint8_t bankMsb = 63,
                            std::uint8_t bankLsb = 0,
                            std::uint8_t programNumber = 1) {
    std::ostringstream line;
    line << "synthetic-test-zone|" << static_cast<unsigned>(bankMsb)
         << '|' << static_cast<unsigned>(bankLsb) << '|'
         << static_cast<unsigned>(programNumber) << "|0|127|1|127|60|0|0x0f00|"
         << "synthetic-test-sample|hypothesis|synthetic test zone only|"
         << "hypothesis|synthetic 16-register test profile only";
    const std::array<std::uint8_t, 16> registers{{
        0x27, 0xff, 0x00, 0x00, 0x80, 0x00, 0xff, 0x00,
        0x03, 0x10, 0xff, 0x00, 0xff, 0xff, 0x00, 0x00
    }};
    for (const auto value : registers)
        line << '|' << "0x" << std::hex << static_cast<unsigned>(value);
    return line.str();
}

std::string makeVoiceRecordV3(std::uint8_t elementIndex,
                               std::uint8_t bankMsb = 63,
                               std::uint8_t bankLsb = 0,
                               std::uint8_t programNumber = 1,
                               const std::string& zoneIdPrefix = "synthetic-test-zone") {
    auto record = makeVoiceRecord(bankMsb, bankLsb, programNumber);
    const auto idEnd = record.find('|');
    assert(idEnd != std::string::npos);
    const auto zoneId = zoneIdPrefix +
        (elementIndex == 0 ? std::string{} :
         "-element-" + std::to_string(elementIndex));
    record.replace(0, idEnd, zoneId);
    return record + "|" + std::to_string(elementIndex);
}

void createBundle(const fs::path& root, bool includeElementIndex = false,
                  bool includeWave2 = true) {
    fs::create_directories(root);
    std::vector<std::uint8_t> wave1(Cs1xWaveRomSet::waveRom1Bytes, 0xff);
    std::vector<std::uint8_t> wave2(Cs1xWaveRomSet::waveRom2Bytes, 0xff);
    for (std::size_t i = 0; i < 128; ++i) {
        const std::int16_t sample = (i & 8u) ? 12000 : -12000;
        wave1[i * 2] = static_cast<std::uint8_t>(sample & 0xff);
        wave1[i * 2 + 1] = static_cast<std::uint8_t>(
            (static_cast<std::uint16_t>(sample) >> 8) & 0xff);
    }
    writeBytes(root / "wave1.bin", wave1);
    if (includeWave2)
        writeBytes(root / "wave2.bin", wave2);
    writeBytes(root / "performance.syx", makePerformanceSysEx());

    const auto wave1Crc = RomImage::fromBytes(wave1).crc32();
    const auto wave2Crc = RomImage::fromBytes(wave2).crc32();
    writeText(root / "runtime.ini",
              makeRuntimeIni("wave1.bin", wave1Crc, wave2Crc,
                             includeElementIndex, includeWave2));

    std::string waveWindows =
        "# chip|bus base|chip offset|length|evidence|source note\n"
        "wave1|0x000000|0x000000|0x400000|hypothesis|synthetic bus window for loader test\n";
    if (includeWave2)
        waveWindows +=
            "wave2|0x400000|0x000000|0x080000|hypothesis|synthetic second-chip window for loader test\n";
    writeText(root / "wave_windows.psv", waveWindows);

    writeText(root / "samples.psv",
        "# id|name|data address|encoded bytes|anchor|pre-loop|loop|format|format byte|evidence|source\n"
        "synthetic-test-sample|Synthetic PCM test only|0x000000|0x100|0x80|64|0|pcm16|0x00|hypothesis|generated PCM bytes, not Yamaha ROM content\n");

    std::string voiceRecords = makeVoiceRecord() + "\n";
    if (includeElementIndex) {
        voiceRecords = makeVoiceRecordV3(0) + "\n" +
                       makeVoiceRecordV3(1) + "\n";
    }
    writeText(root / "voices.psv",
        "# id|bank MSB|bank LSB|program|key low|key high|velocity low|velocity high|root key|fine tune cents|root pitch|sample ID|zone evidence|zone source|control evidence|control source|16 raw SWP00 register bytes[|elementIndex in V3]\n"
        + voiceRecords);
}
} // namespace

int main() {
    const auto root = fs::temp_directory_path() / "cs1x-runtime-session-test";
    std::error_code ec;
    fs::remove_all(root, ec);
    createBundle(root);

    // Production loading refuses the test fixture's hypothesis-only ROM map.
    Cs1xRuntimeSession productionSession;
    std::string error;
    assert(!productionSession.loadBundleDirectory(root.string(), false, &error));
    assert(!productionSession.ready());
    assert(error.find("hypothesis-only") != std::string::npos);

    {
    // IC21 is explicitly NO_DUMP in a Wave1-only bundle: no fake all-0xFF
    // ROM is created or loaded. The Wave1 address window still renders, but
    // the physical ROM audit must continue to report IC21 as absent.
    const auto wave1OnlyRoot =
        fs::temp_directory_path() / "cs1x-runtime-session-wave1-only";
    fs::remove_all(wave1OnlyRoot, ec);
    createBundle(wave1OnlyRoot, false, false);
    Cs1xRuntimeSession wave1OnlySession;
    assert(wave1OnlySession.loadBundleDirectory(wave1OnlyRoot.string(), true, &error));
    assert(wave1OnlySession.ready());
    const auto wave1OnlyAudit = wave1OnlySession.waveRomAudit();
    assert(wave1OnlyAudit[0].loaded && wave1OnlyAudit[0].actualBytes == 0x400000);
    assert(!wave1OnlyAudit[1].loaded && wave1OnlyAudit[1].actualBytes == 0);
    assert(wave1OnlySession.hasHypothesisOnlyData());

    // A map must not claim a physical Wave2 bus window unless an IC21 image
    // is actually present. The runtime should reject this rather than silently
    // returning bytes from a fabricated placeholder.
    const auto wave1OnlyMappedRoot =
        fs::temp_directory_path() / "cs1x-runtime-session-wave1-only-mapped-ic21";
    fs::remove_all(wave1OnlyMappedRoot, ec);
    createBundle(wave1OnlyMappedRoot, false, false);
    writeText(wave1OnlyMappedRoot / "wave_windows.psv",
        "# chip|bus base|chip offset|length|evidence|source note\n"
        "wave1|0x000000|0x000000|0x400000|hypothesis|synthetic Wave1 window\n"
        "wave2|0x400000|0x000000|0x080000|hypothesis|must fail without IC21 dump\n");
    Cs1xRuntimeSession absentIc21MappedSession;
    assert(!absentIc21MappedSession.loadBundleDirectory(
        wave1OnlyMappedRoot.string(), true, &error));
    assert(!absentIc21MappedSession.ready());
    assert(error.find("unloaded chip") != std::string::npos ||
           error.find("unloaded physical chip") != std::string::npos);
    }

    // A complete bank can live in runtime.ini's existing performance= file.
    // Keep the original single-Performance production rejection above, then
    // replace the fixture with 128 checksum-valid edit-buffer records.
    const auto bankBytes = makePerformanceBank();
    const auto bankMessages = splitSysEx(bankBytes);
    const auto parsedTestBank = parsePerformanceBank(bankMessages, true);
    if (!parsedTestBank.complete)
        std::cerr << "Synthetic Performance bank parse failed: records="
                  << parsedTestBank.performances.size()
                  << " checksumFailures=" << parsedTestBank.checksumFailures
                  << std::endl;
    assert(parsedTestBank.complete);

    // Runtime Bundle directory mode loads every complete bank in stable
    // filename order. This fixture uses two different source filenames while
    // keeping the same compatible selector so slot switching stays audible.
    const auto performanceLibrary = root / "PerformanceBanks";
    fs::create_directories(performanceLibrary);
    writeBytes(performanceLibrary / "01_AnalogPower.syx", bankBytes);
    writeBytes(performanceLibrary / "02_LondonCD.bank", bankBytes);
    // A seven-packet single Performance is a sparse bank entry. This mapped
    // example proves that its actual slot address is retained for selection.
    writeBytes(performanceLibrary / "03_SingleMapped.syx",
        makePerformanceSysEx(0x3f, 0, 0, 0x70, 7, "Single01"));
    // The user's LD_MegaHook P044 record uses separate CS1x voice banks
    // (63/4..7, program 44). This fixture intentionally has no such voice
    // maps: it must be listed as present but unavailable, not fabricated.
    writeBytes(performanceLibrary / "04_044_LD_MegaHook.syx",
        makePerformanceSysEx(0x3f, 4, 43, 0x70, 43, "MegaHook"));
    const auto wave1CrcForLibrary =
        RomImage::load((root / "wave1.bin").string()).crc32();
    const auto wave2CrcForLibrary =
        RomImage::load((root / "wave2.bin").string()).crc32();
    auto libraryManifest = makeRuntimeIni(
        "wave1.bin", wave1CrcForLibrary, wave2CrcForLibrary);
    const auto performanceEntry = libraryManifest.find("performance=performance.syx");
    assert(performanceEntry != std::string::npos);
    libraryManifest.replace(performanceEntry,
                            std::string("performance=performance.syx").size(),
                            "performance=PerformanceBanks");
    writeText(root / "runtime.ini", libraryManifest);

    // Test-only override proves the full physical-ROM -> bus -> sample/voice
    // map -> Performance dispatcher -> SWP00 host rendering path.
    Cs1xRuntimeSession testSession;
    if (!testSession.loadBundleDirectory(root.string(), true, &error))
        std::cerr << "Performance bank runtime load failed: " << error << std::endl;
    assert(testSession.ready());
    assert(testSession.hasHypothesisOnlyData());
    assert(testSession.hasPerformanceBank());
    assert(testSession.performanceBankCount() == 4);
    assert(testSession.performanceBankName(0) == "AnalogPower");
    assert(testSession.performanceBankName(1) == "LondonCD");
    assert(testSession.performanceBankName(2) == "SingleMapped");
    assert(testSession.performanceBankName(3) == "044_LD_MegaHook");
    assert(testSession.isPerformanceSlotPresent(2, 7));
    assert(testSession.isPerformanceSlotAvailable(2, 7));
    assert(testSession.performancePresetName(2, 7) ==
           "SingleMapped / Single01 (P008)");
    assert(testSession.isPerformanceSlotPresent(3, 43));
    assert(!testSession.isPerformanceSlotAvailable(3, 43));
    assert(testSession.performancePresetName(3, 43) ==
           "044_LD_MegaHook / MegaHook (P044)");
    assert(!testSession.isPerformanceSlotPresent(3, 42));
    assert(testSession.performancePresetName(0, 37) ==
           "AnalogPower / SLOT0037 (P038)");
    assert(testSession.isPerformanceSlotAvailable(1, 37));
    assert(testSession.currentPerformanceBankIndex() == 0);
    assert(testSession.currentPerformanceSlot() == 0);
    assert(testSession.isPerformanceSlotAvailable(37));
    std::array<float, 64 * 2> selectionOutput{};
    assert(testSession.requestPerformancePreset(2, 7));
    const auto singlePresetRender =
        testSession.renderInterleaved(selectionOutput.data(), 64);
    assert(singlePresetRender.status == Swp00MidiBlockStatus::Rendered);
    assert(testSession.currentPerformanceBankIndex() == 2);
    assert(testSession.currentPerformanceSlot() == 7);
    // An imported Performance with a missing AWM2 selector map remains
    // selectable so its CS1x Common/Effect/Control/Layer state can be loaded.
    // It is explicitly not reported as playable and must not be mistaken for
    // an audible, mapped preset.
    assert(testSession.requestPerformancePreset(3, 43));
    const auto unmappedPresetRender =
        testSession.renderInterleaved(selectionOutput.data(), 64);
    assert(unmappedPresetRender.status == Swp00MidiBlockStatus::Rendered);
    assert(testSession.currentPerformanceBankIndex() == 3);
    assert(testSession.currentPerformanceSlot() == 43);
    assert(!testSession.isPerformanceSlotAvailable(3, 43));
    assert(!testSession.isPerformanceSlotAvailable(12));

    // AU and Standalone discover both complete .bank libraries and individual
    // .SYX/.SX records in the per-user Performances directory. The full bank
    // is imported first by its stable 00_ filename; P044 remains a separate
    // sparse User Performance bank after it.
    const auto userPerformanceLibrary = root / "UserPerformances";
    fs::create_directories(userPerformanceLibrary);
    writeBytes(userPerformanceLibrary / "00_CS1x_Factory_Preset_Bank.bank",
               makePerformanceBank());
    writeBytes(userPerformanceLibrary / "04_LD_MegaHook.SYX",
        makePerformanceSysEx(0x3f, 4, 43, 0x70, 43, "MegaHook"));
    assert(testSession.loadPerformanceLibraryDirectory(
        userPerformanceLibrary.string(), &error));
    assert(testSession.performanceBankCount() == 6);
    assert(testSession.performanceBankName(4) == "CS1x_Factory_Preset_Bank");
    assert(testSession.isPerformanceSlotPresent(4, 0));
    assert(testSession.isPerformanceSlotPresent(4, 127));
    assert(testSession.performancePresetName(4, 0).find("SLOT0000") !=
           std::string::npos);
    assert(testSession.performancePresetName(4, 127).find("SLOT0127") !=
           std::string::npos);
    assert(testSession.performanceBankName(5) == "LD_MegaHook");
    assert(testSession.isPerformanceSlotPresent(5, 43));
    assert(!testSession.isPerformanceSlotAvailable(5, 43));
    assert(testSession.performancePresetName(5, 43) ==
           "LD_MegaHook / MegaHook (P044)");
    assert(testSession.requestPerformancePreset(4, 127));
    const auto factoryPresetRender =
        testSession.renderInterleaved(selectionOutput.data(), 64);
    assert(factoryPresetRender.status == Swp00MidiBlockStatus::Rendered);
    assert(testSession.currentPerformanceBankIndex() == 4);
    assert(testSession.currentPerformanceSlot() == 127);
    assert(testSession.requestPerformancePreset(5, 43));
    const auto importedPresetRender =
        testSession.renderInterleaved(selectionOutput.data(), 64);
    assert(importedPresetRender.status == Swp00MidiBlockStatus::Rendered);
    assert(testSession.currentPerformanceBankIndex() == 5);
    assert(testSession.currentPerformanceSlot() == 43);

    assert(testSession.requestPerformancePreset(0, 45));
    const auto atomicPresetRender =
        testSession.renderInterleaved(selectionOutput.data(), 64);
    assert(atomicPresetRender.status == Swp00MidiBlockStatus::Rendered);
    assert(testSession.currentPerformanceBankIndex() == 0);
    assert(testSession.currentPerformanceSlot() == 45);
    assert(testSession.requestPerformanceBankSelect(1));
    assert(testSession.requestPerformanceProgramChange(37));
    assert(!testSession.requestPerformanceProgramChange(12));
    const auto selectedSlotRender =
        testSession.renderInterleaved(selectionOutput.data(), 64);
    assert(selectedSlotRender.status == Swp00MidiBlockStatus::Rendered);
    assert(testSession.currentPerformanceBankIndex() == 1);
    assert(testSession.currentPerformanceSlot() == 37);

    // Two simultaneously active runtime sessions may read the same immutable
    // bundle directory, but each must keep independent SWP00 voices, MIDI
    // queues and audio state (one AU instance per Logic instrument track).
    // Reuse testSession as the first instance so the memory-intensive test
    // holds exactly two complete ROM/address-space sessions at the same time.
    Cs1xRuntimeSession parallelSessionB;
    assert(parallelSessionB.loadBundleDirectory(root.string(), true, &error));
    assert(testSession.ready() && parallelSessionB.ready());
    assert(parallelSessionB.hasPerformanceBank());
    assert(parallelSessionB.performanceBankCount() == 4);
    assert(parallelSessionB.currentPerformanceBankIndex() == 0);
    assert(parallelSessionB.currentPerformanceSlot() == 0);
    assert(parallelSessionB.requestPerformanceProgramChange(67));
    const auto parallelSlotRender =
        parallelSessionB.renderInterleaved(selectionOutput.data(), 64);
    assert(parallelSlotRender.status == Swp00MidiBlockStatus::Rendered);
    assert(parallelSessionB.currentPerformanceBankIndex() == 0);
    assert(parallelSessionB.currentPerformanceSlot() == 67);
    assert(testSession.currentPerformanceBankIndex() == 1);
    assert(testSession.currentPerformanceSlot() == 37);
    std::array<float, 64 * 2> parallelOutputA{};
    std::array<float, 64 * 2> parallelOutputB{};
    assert(testSession.enqueueMidiAtFrameOffset(0x90, 60, 100, 8) ==
           Swp00HostInputStatus::Accepted);
    const auto parallelAOn = testSession.renderInterleaved(
        parallelOutputA.data(), 64);
    const auto parallelBSilence = parallelSessionB.renderInterleaved(
        parallelOutputB.data(), 64);
    assert(parallelAOn.status == Swp00MidiBlockStatus::Rendered);
    assert(parallelAOn.eventsProcessed == 1);
    assert(parallelBSilence.status == Swp00MidiBlockStatus::Rendered);
    assert(parallelBSilence.eventsProcessed == 0);
    bool parallelAIsAudible = false;
    bool parallelBIsSilent = true;
    for (const auto sample : parallelOutputA)
        parallelAIsAudible = parallelAIsAudible || std::abs(sample) > 1.0e-6f;
    for (const auto sample : parallelOutputB)
        parallelBIsSilent = parallelBIsSilent && std::abs(sample) <= 1.0e-6f;
    assert(parallelAIsAudible && parallelBIsSilent);
    assert(parallelSessionB.enqueueMidiAtFrameOffset(0x90, 67, 100, 8) ==
           Swp00HostInputStatus::Accepted);
    const auto parallelBOn = parallelSessionB.renderInterleaved(
        parallelOutputB.data(), 64);
    assert(parallelBOn.status == Swp00MidiBlockStatus::Rendered);
    assert(parallelBOn.eventsProcessed == 1);
    bool parallelBIsAudible = false;
    for (const auto sample : parallelOutputB)
        parallelBIsAudible = parallelBIsAudible || std::abs(sample) > 1.0e-6f;
    assert(parallelBIsAudible);

    // Release both held notes before continuing with the regular single-session
    // regression checks below.
    assert(testSession.enqueueMidiAtFrameOffset(0x80, 60, 0, 0) ==
           Swp00HostInputStatus::Accepted);
    assert(parallelSessionB.enqueueMidiAtFrameOffset(0x80, 67, 0, 0) ==
           Swp00HostInputStatus::Accepted);
    const auto parallelAOff = testSession.renderInterleaved(
        parallelOutputA.data(), 64);
    const auto parallelBOff = parallelSessionB.renderInterleaved(
        parallelOutputB.data(), 64);
    assert(parallelAOff.status == Swp00MidiBlockStatus::Rendered);
    assert(parallelBOff.status == Swp00MidiBlockStatus::Rendered);

    assert(testSession.enqueueMidiAtFrameOffset(0x90, 60, 100, 8) ==
           Swp00HostInputStatus::Accepted);
    std::array<float, 64 * 2> output{};
    const auto noteOn = testSession.renderInterleaved(output.data(), 64);
    assert(noteOn.status == Swp00MidiBlockStatus::Rendered);
    assert(noteOn.outputFrames == 64);
    assert(noteOn.eventsProcessed == 1);
    assert(noteOn.rejectedEvents == 0);

    bool audibleOutput = false;
    for (const float sample : output) {
        assert(std::isfinite(sample));
        audibleOutput = audibleOutput || std::abs(sample) > 1.0e-6f;
    }
    assert(audibleOutput && "SWP00 runtime must produce non-silent PCM for an accepted mapped MIDI note");

    assert(testSession.enqueueMidiAtFrameOffset(0x80, 60, 0, 12) ==
           Swp00HostInputStatus::Accepted);
    const auto noteOff = testSession.renderInterleaved(output.data(), 64);
    assert(noteOff.status == Swp00MidiBlockStatus::Rendered);
    assert(noteOff.outputFrames == 64);
    assert(noteOff.eventsProcessed == 1);
    assert(noteOff.rejectedEvents == 0);

    // Runtime Bundle V3 persists separate simultaneous AWM2 element records.
    // The records overlap in key/velocity by design but have different indexes.
    const auto v3Root = fs::temp_directory_path() / "cs1x-runtime-session-test-v3";
    fs::remove_all(v3Root, ec);
    createBundle(v3Root, true);
    Cs1xRuntimeSession v3Session;
    assert(v3Session.loadBundleDirectory(v3Root.string(), true, &error));
    assert(v3Session.ready());
    assert(v3Session.enqueueMidiAtFrameOffset(0x90, 60, 100, 8) ==
           Swp00HostInputStatus::Accepted);
    const auto v3NoteOn = v3Session.renderInterleaved(output.data(), 64);
    assert(v3NoteOn.status == Swp00MidiBlockStatus::Rendered);
    assert(v3NoteOn.eventsProcessed == 1);
    assert(v3NoteOn.rejectedEvents == 0);
    assert(v3Session.enqueueMidiAtFrameOffset(0x80, 60, 0, 12) ==
           Swp00HostInputStatus::Accepted);
    const auto v3NoteOff = v3Session.renderInterleaved(output.data(), 64);
    assert(v3NoteOff.status == Swp00MidiBlockStatus::Rendered);
    assert(v3NoteOff.eventsProcessed == 1);
    assert(v3NoteOff.rejectedEvents == 0);

    // A runtime loaded from a 0x60 Current-Edit-Buffer SysEx has no numbered
    // preset bank yet. Importing a user P044 must make it the initial active
    // Performance on the next audio block, rather than only listing it.
    const auto editBufferUserLibrary = v3Root / "UserPerformances";
    fs::create_directories(editBufferUserLibrary);
    writeBytes(editBufferUserLibrary / "04_LD_MegaHook.SYX",
        makePerformanceSysEx(0x3f, 4, 43, 0x70, 43, "MegaHook"));
    assert(v3Session.currentPerformanceBankIndex() < 0);
    assert(v3Session.loadPerformanceLibraryDirectory(
        editBufferUserLibrary.string(), &error));
    assert(v3Session.hasPendingPerformanceSelection());
    const auto importedDefaultRender =
        v3Session.renderInterleaved(output.data(), 64);
    assert(importedDefaultRender.status == Swp00MidiBlockStatus::Rendered);
    assert(v3Session.currentPerformanceBankIndex() == 0);
    assert(v3Session.currentPerformanceSlot() == 43);

    // Data List EL is a completeness requirement, not merely descriptive metadata.
    const auto xgElementRoot = fs::temp_directory_path() / "cs1x-runtime-session-xg-elements";
    fs::remove_all(xgElementRoot, ec);
    createBundle(xgElementRoot, true);
    const auto xgProgram = resolveVoice(0, 0, 3);
    assert(xgProgram.hasElementCount());
    assert(xgProgram.elementCount >= 1 && xgProgram.elementCount <= 4);
    writeBytes(xgElementRoot / "performance.syx", makePerformanceSysEx(0, 0, 2));
    std::string completeXgZones;
    for (std::uint8_t element = 0; element < xgProgram.elementCount; ++element)
        completeXgZones += makeVoiceRecordV3(element, 0, 0, 3) + "\n";
    writeText(xgElementRoot / "voices.psv",
        "# XG Bank 0 Program 1 with every documented EL element\n" + completeXgZones);
    Cs1xRuntimeSession completeXgElementsSession;
    assert(completeXgElementsSession.loadBundleDirectory(xgElementRoot.string(), true, &error));
    assert(completeXgElementsSession.ready());
    if (xgProgram.elementCount > 1) {
        std::string incompleteXgZones;
        for (std::uint8_t element = 0; element + 1 < xgProgram.elementCount; ++element)
            incompleteXgZones += makeVoiceRecordV3(element, 0, 0, 3) + "\n";
        writeText(xgElementRoot / "voices.psv",
            "# Deliberately missing the final documented element\n" + incompleteXgZones);
        Cs1xRuntimeSession incompleteXgElementsSession;
        assert(!incompleteXgElementsSession.loadBundleDirectory(xgElementRoot.string(), true, &error));
        assert(error.find("missing AWM2 element") != std::string::npos);
    }

    // Load the actual legacy-format RuntimeBundle shape produced by the
    // original MU50 XG Bank 0 builder. The compatibility migration must run
    // inside loadBundleDirectory(), not just in the standalone generator test.
    const auto legacyMu50Root =
        fs::temp_directory_path() / "cs1x-runtime-session-legacy-mu50";
    fs::remove_all(legacyMu50Root, ec);
    createBundle(legacyMu50Root, true);
    writeBytes(legacyMu50Root / "performance.syx",
               makeLegacyMu50XgBank0PerformanceBank());
    std::string legacyVoiceRecords;
    for (std::uint16_t program = 1; program <= 128; ++program) {
        const auto voice = resolveVoice(0, 0, static_cast<std::uint8_t>(program));
        const auto elementCount = voice.hasElementCount()
            ? voice.elementCount : std::uint8_t{1};
        for (std::uint8_t element = 0; element < elementCount; ++element) {
            legacyVoiceRecords += makeVoiceRecordV3(
                element, 0, 0, static_cast<std::uint8_t>(program),
                "legacy-mu50-xg0-p" + std::to_string(program)) + "\n";
        }
    }
    writeText(legacyMu50Root / "voices.psv",
        "# complete MU50 Bank 0 voice fixture for legacy key-window migration test\n" +
        legacyVoiceRecords);
    auto legacyMu50Session = std::make_unique<Cs1xRuntimeSession>();
    assert(legacyMu50Session->loadBundleDirectory(
        legacyMu50Root.string(), true, &error));
    assert(legacyMu50Session->ready());
    assert(legacyMu50Session->performanceBankCount() == 1);
    for (std::size_t slot = 0; slot < 128; ++slot)
        assert(legacyMu50Session->isPerformanceSlotAvailable(0, slot));

    // Notes on both sides of old C4/note-64 must enter the dispatcher after
    // the runtime loader migrates the old bundle; test extreme MIDI endpoints
    // as well so a hidden single-note clamp cannot survive.
    for (const std::uint8_t note : {std::uint8_t{60}, std::uint8_t{63},
                                   std::uint8_t{65}, std::uint8_t{67}}) {
        assert(legacyMu50Session->enqueueMidiAtFrameOffset(
            0x90, note, 100, 8) == Swp00HostInputStatus::Accepted);
        const auto acceptedLegacyNote =
            legacyMu50Session->renderInterleaved(output.data(), 64);
        assert(acceptedLegacyNote.status == Swp00MidiBlockStatus::Rendered);
        assert(acceptedLegacyNote.eventsProcessed == 1);
        assert(acceptedLegacyNote.rejectedEvents == 0);
        assert(legacyMu50Session.enqueueMidiAtFrameOffset(
            0x80, note, 0, 12) == Swp00HostInputStatus::Accepted);
        const auto releasedLegacyNote =
            legacyMu50Session.renderInterleaved(output.data(), 64);
        assert(releasedLegacyNote.status == Swp00MidiBlockStatus::Rendered);
        assert(releasedLegacyNote.eventsProcessed == 1);
        assert(releasedLegacyNote.rejectedEvents == 0);
    }

    // An element index outside 0..3 is rejected instead of being truncated.
    const auto v3VoicePath = v3Root / "voices.psv";
    {
        std::ifstream input(v3VoicePath);
        std::string records((std::istreambuf_iterator<char>(input)),
                            std::istreambuf_iterator<char>());
        const auto lastPipe = records.rfind('|');
        assert(lastPipe != std::string::npos);
        const auto lineEnd = records.find('\n', lastPipe);
        assert(lineEnd != std::string::npos);
        records.replace(lastPipe + 1, lineEnd - lastPipe - 1, "4");
        writeText(v3VoicePath, records);
    }
    Cs1xRuntimeSession invalidV3ElementSession;
    assert(!invalidV3ElementSession.loadBundleDirectory(v3Root.string(), true, &error));
    assert(error.find("element index") != std::string::npos);

    // A bundle file path may not escape the selected directory.
    const auto manifest = fs::path(root) / "runtime.ini";
    const auto wave1Crc = RomImage::load((root / "wave1.bin").string()).crc32();
    const auto wave2Crc = RomImage::load((root / "wave2.bin").string()).crc32();
    writeText(manifest, makeRuntimeIni("../wave1.bin", wave1Crc, wave2Crc));
    Cs1xRuntimeSession pathSession;
    assert(!pathSession.loadBundleDirectory(root.string(), true, &error));
    assert(!pathSession.ready());
    assert(error.find("..") != std::string::npos);

    // A production runtime bundle must pin both physical ROM images.
    auto incompleteManifest = makeRuntimeIni("wave1.bin", wave1Crc, wave2Crc);
    const auto crcKey = incompleteManifest.find("wave_rom_1_crc32=");
    assert(crcKey != std::string::npos);
    const auto crcLineEnd = incompleteManifest.find('\n', crcKey);
    assert(crcLineEnd != std::string::npos);
    incompleteManifest.erase(crcKey, crcLineEnd - crcKey + 1);
    writeText(manifest, incompleteManifest);
    Cs1xRuntimeSession missingWave1ChecksumSession;
    assert(!missingWave1ChecksumSession.loadBundleDirectory(root.string(), true, &error));
    assert(!missingWave1ChecksumSession.ready());
    assert(error.find("wave_rom_1_crc32") != std::string::npos);

    // The earlier V1 format had no per-ROM fingerprints and is intentionally
    // rejected rather than silently treated as integrity-pinned.
    auto legacyManifest = makeRuntimeIni("wave1.bin", wave1Crc, wave2Crc);
    const auto currentFormat = legacyManifest.find("CS1X_RUNTIME_BUNDLE_V2");
    assert(currentFormat != std::string::npos);
    legacyManifest.replace(currentFormat, std::string("CS1X_RUNTIME_BUNDLE_V2").size(),
                           "CS1X_RUNTIME_BUNDLE_V1");
    writeText(manifest, legacyManifest);
    Cs1xRuntimeSession legacyFormatSession;
    assert(!legacyFormatSession.loadBundleDirectory(root.string(), true, &error));
    assert(!legacyFormatSession.ready());
    assert(error.find("CS1X_RUNTIME_BUNDLE_V2") != std::string::npos);

    // ROMs with valid capacities but mismatched audit fingerprints are refused.
    writeText(manifest, makeRuntimeIni("wave1.bin", wave1Crc ^ 1u, wave2Crc));
    Cs1xRuntimeSession wrongWave1ChecksumSession;
    assert(!wrongWave1ChecksumSession.loadBundleDirectory(root.string(), true, &error));
    assert(!wrongWave1ChecksumSession.ready());
    assert(error.find("IC20") != std::string::npos);
    assert(error.find("CRC32 mismatch") != std::string::npos);

    // CRC failure occurs before live-state commit; the same session can retry
    // successfully once the manifest is corrected.
    writeText(manifest, makeRuntimeIni("wave1.bin", wave1Crc, wave2Crc));
    assert(wrongWave1ChecksumSession.loadBundleDirectory(root.string(), true, &error));
    assert(wrongWave1ChecksumSession.ready());

    writeText(manifest, makeRuntimeIni("wave1.bin", wave1Crc, wave2Crc ^ 1u));
    Cs1xRuntimeSession wrongWave2ChecksumSession;
    assert(!wrongWave2ChecksumSession.loadBundleDirectory(root.string(), true, &error));
    assert(!wrongWave2ChecksumSession.ready());
    assert(error.find("IC21") != std::string::npos);
    assert(error.find("CRC32 mismatch") != std::string::npos);

    // Reject an oversized file using filesystem metadata before reading it.
    fs::resize_file(root / "wave1.bin", Cs1xWaveRomSet::waveRom1Bytes + 1);
    Cs1xRuntimeSession oversizedWave1Session;
    assert(!oversizedWave1Session.loadBundleDirectory(root.string(), true, &error));
    assert(!oversizedWave1Session.ready());
    assert(error.find("IC20") != std::string::npos);
    assert(error.find("file size mismatch") != std::string::npos);

    // A symlinked manifest that resolves outside the selected bundle is also
    // rejected before the loader trusts any manifest-controlled paths.
    const auto externalManifest =
        fs::temp_directory_path() / "cs1x-runtime-session-external.ini";
    writeText(externalManifest,
        "format=CS1X_RUNTIME_BUNDLE_V2\\n"
        "wave_rom_1=wave1.bin\\n");
    fs::remove(manifest, ec);
    ec.clear();
    fs::create_symlink(externalManifest, manifest, ec);
    if (!ec) {
        Cs1xRuntimeSession symlinkSession;
        assert(!symlinkSession.loadBundleDirectory(root.string(), true, &error));
        assert(!symlinkSession.ready());
        assert(error.find("outside") != std::string::npos);
        fs::remove(manifest, ec);
    }
    fs::remove(externalManifest, ec);

    fs::remove_all(root, ec);
    fs::remove_all(v3Root, ec);
    fs::remove_all(xgElementRoot, ec);
    fs::remove_all(legacyMu50Root, ec);
    std::cout << "CS1x runtime bundle loader tests passed.\n";
    return 0;
}
