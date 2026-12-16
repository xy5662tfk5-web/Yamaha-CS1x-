#include "cs1x/cs1x_runtime_session.hpp"

#include "cs1x/rom_image.hpp"
#include "cs1x/sysex.hpp"
#include "cs1x/voice_map.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <exception>
#include <fstream>
#include <limits>
#include <map>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace cs1x {
namespace {

namespace fs = std::filesystem;

bool fail(std::string* error, const std::string& message) {
    if (error) *error = message;
    return false;
}

std::string trim(std::string value) {
    const auto notSpace = [](unsigned char c) { return !std::isspace(c); };
    value.erase(value.begin(), std::find_if(value.begin(), value.end(), notSpace));
    value.erase(std::find_if(value.rbegin(), value.rend(), notSpace).base(),
                value.end());
    return value;
}

std::vector<std::string> split(std::string_view input, char delimiter) {
    std::vector<std::string> fields;
    std::size_t begin = 0;
    while (begin <= input.size()) {
        const auto end = input.find(delimiter, begin);
        const auto count = end == std::string_view::npos
            ? input.size() - begin : end - begin;
        fields.push_back(trim(std::string(input.substr(begin, count))));
        if (end == std::string_view::npos) break;
        begin = end + 1;
    }
    return fields;
}

bool parseInteger(std::string_view text,
                  std::int64_t minimum,
                  std::int64_t maximum,
                  std::int64_t& value) {
    const auto cleaned = trim(std::string(text));
    if (cleaned.empty()) return false;
    try {
        std::size_t consumed = 0;
        const auto parsed = std::stoll(cleaned, &consumed, 0);
        if (consumed != cleaned.size() || parsed < minimum || parsed > maximum)
            return false;
        value = parsed;
        return true;
    } catch (...) {
        return false;
    }
}

bool parseUnsigned(std::string_view text,
                  std::uint64_t maximum,
                  std::uint64_t& value) {
    std::int64_t parsed = 0;
    if (maximum > static_cast<std::uint64_t>(
            std::numeric_limits<std::int64_t>::max()))
        return false;
    if (!parseInteger(text, 0, static_cast<std::int64_t>(maximum), parsed))
        return false;
    value = static_cast<std::uint64_t>(parsed);
    return true;
}

bool parseEvidence(std::string_view text, WaveMapEvidence& evidence) {
    if (text == "hypothesis") {
        evidence = WaveMapEvidence::Hypothesis;
        return true;
    }
    if (text == "schematic_verified") {
        evidence = WaveMapEvidence::SchematicVerified;
        return true;
    }
    if (text == "dump_verified") {
        evidence = WaveMapEvidence::DumpVerified;
        return true;
    }
    return false;
}

bool evidenceAllowed(WaveMapEvidence evidence, bool allowHypothesis) {
    return evidence != WaveMapEvidence::Hypothesis || allowHypothesis;
}

bool readManifest(const fs::path& path,
                  std::map<std::string, std::string>& values,
                  std::string* error) {
    std::ifstream input(path);
    if (!input) return fail(error, "Cannot open runtime.ini");
    std::string line;
    std::size_t lineNumber = 0;
    const std::array<std::string_view, 10> allowed{{
        "format", "wave_rom_1", "wave_rom_1_crc32",
        "wave_rom_2", "wave_rom_2_crc32", "performance",
        "wave_windows", "samples", "voices", "release_by_layer"
    }};
    const std::array<std::string_view, 3> optional{{
        "dsp_preview", "dsp_preview_mix", "dsp_preview_provenance"
    }};
    while (std::getline(input, line)) {
        ++lineNumber;
        line = trim(std::move(line));
        if (line.empty() || line.front() == '#') continue;
        const auto equals = line.find('=');
        if (equals == std::string::npos)
            return fail(error, "runtime.ini line " + std::to_string(lineNumber) +
                               " has no '='");
        auto key = trim(line.substr(0, equals));
        auto value = trim(line.substr(equals + 1));
        if (std::find(allowed.begin(), allowed.end(), key) == allowed.end() &&
            std::find(optional.begin(), optional.end(), key) == optional.end() &&
            key != "release_by_part")
            return fail(error, "Unknown runtime.ini key: " + key);
        if (value.empty())
            return fail(error, "runtime.ini value is empty for key: " + key);
        if (!values.emplace(std::move(key), std::move(value)).second)
            return fail(error, "Duplicate runtime.ini key on line " +
                               std::to_string(lineNumber));
    }
    if (input.bad()) return fail(error, "I/O error while reading runtime.ini");

    for (const auto key : allowed) {
        if (values.find(std::string(key)) == values.end())
            return fail(error, "Missing required runtime.ini key: " +
                               std::string(key));
    }
    if (values.find("release_by_part") == values.end())
        return fail(error, "Missing required runtime.ini key: release_by_part");
    if (values["format"] != "CS1X_RUNTIME_BUNDLE_V2" &&
        values["format"] != "CS1X_RUNTIME_BUNDLE_V3")
        return fail(error, "Unsupported runtime bundle format; expected CS1X_RUNTIME_BUNDLE_V2 or V3 (per-ROM CRC32 fields are required)");
    return true;
}

bool resolveBundlePath(const fs::path& root,
                       const std::string& relativeName,
                       fs::path& resolved,
                       std::string* error) {
    const fs::path relative(relativeName);
    if (relative.empty() || relative.is_absolute())
        return fail(error, "Bundle paths must be non-empty and relative");
    for (const auto& component : relative) {
        if (component == "..")
            return fail(error, "Bundle path cannot contain '..': " + relativeName);
    }

    std::error_code ec;
    const auto candidate = fs::canonical(root / relative, ec);
    if (ec || (!fs::is_regular_file(candidate) && !fs::is_directory(candidate)))
        return fail(error, "Bundle path is missing or is not a regular file/directory: " +
                           relativeName);
    const auto inside = candidate.lexically_relative(root);
    if (inside.empty() || *inside.begin() == "..")
        return fail(error, "Bundle path resolves outside the selected directory: " +
                           relativeName);
    resolved = candidate;
    return true;
}

bool resolveBundleFile(const fs::path& root,
                       const std::string& relativeName,
                       fs::path& resolved,
                       std::string* error) {
    if (!resolveBundlePath(root, relativeName, resolved, error))
        return false;
    if (!fs::is_regular_file(resolved))
        return fail(error, "Bundle path is not a regular file: " + relativeName);
    return true;
}


bool readBundleText(const fs::path& root,
                    const std::string& relativeName,
                    std::vector<std::string>& lines,
                    std::string* error) {
    fs::path path;
    if (!resolveBundleFile(root, relativeName, path, error)) return false;
    std::ifstream input(path);
    if (!input) return fail(error, "Cannot open bundle text file: " + relativeName);
    std::string line;
    std::size_t lineNumber = 0;
    while (std::getline(input, line)) {
        ++lineNumber;
        line = trim(std::move(line));
        if (!line.empty() && line.front() != '#')
            lines.push_back(std::move(line));
    }
    if (input.bad())
        return fail(error, "I/O error in " + relativeName +
                           " near line " + std::to_string(lineNumber));
    return true;
}

bool parseReleaseSpeeds(const std::string& text,
                        std::size_t count,
                        std::uint8_t* output,
                        std::string* error,
                        const char* label) {
    const auto fields = split(text, ',');
    if (fields.size() != count)
        return fail(error, std::string(label) + " must contain exactly " +
                           std::to_string(count) + " comma-separated 7-bit values");
    for (std::size_t i = 0; i < count; ++i) {
        std::uint64_t value = 0;
        if (!parseUnsigned(fields[i], 0x7f, value))
            return fail(error, std::string(label) + " contains an invalid 7-bit value at index " +
                               std::to_string(i));
        output[i] = static_cast<std::uint8_t>(value);
    }
    return true;
}

bool parseWaveWindows(const fs::path& root,
                      const std::string& file,
                      Swp00WaveBusMap& bus,
                      bool allowHypothesis,
                      std::string* error) {
    std::vector<std::string> lines;
    if (!readBundleText(root, file, lines, error)) return false;
    if (lines.empty()) return fail(error, "wave_windows file contains no records");

    std::size_t lineNumber = 0;
    for (const auto& line : lines) {
        ++lineNumber;
        const auto f = split(line, '|');
        if (f.size() != 6)
            return fail(error, file + " line " + std::to_string(lineNumber) +
                               " must have six pipe-separated fields");
        WaveRomChip chip{};
        if (f[0] == "wave1") chip = WaveRomChip::WaveRom1_32Mbit;
        else if (f[0] == "wave2") chip = WaveRomChip::WaveRom2_4Mbit;
        else return fail(error, file + " line " + std::to_string(lineNumber) +
                                " has an unknown chip name");

        std::uint64_t busBase = 0, chipOffset = 0, length = 0;
        if (!parseUnsigned(f[1], 0xffffff, busBase) ||
            !parseUnsigned(f[2], 0xffffff, chipOffset) ||
            !parseUnsigned(f[3], 0x1000000, length) || length == 0)
            return fail(error, file + " line " + std::to_string(lineNumber) +
                               " has an invalid bus address, chip offset or length");
        WaveMapEvidence evidence{};
        if (!parseEvidence(f[4], evidence))
            return fail(error, file + " line " + std::to_string(lineNumber) +
                               " has an unknown evidence label");
        if (!evidenceAllowed(evidence, allowHypothesis))
            return fail(error, file + " contains a hypothesis-only Wave ROM window; "
                               "explicit test-only override is required");

        WaveRomWindow window;
        window.chip = chip;
        window.busBase = static_cast<std::uint32_t>(busBase);
        window.chipOffset = static_cast<std::uint32_t>(chipOffset);
        window.length = static_cast<std::uint32_t>(length);
        window.evidence = evidence;
        window.sourceNote = f[5];
        std::string detail;
        if (!bus.addWindow(window, &detail))
            return fail(error, file + " line " + std::to_string(lineNumber) +
                               ": " + detail);
    }
    return true;
}

bool parseSamples(const fs::path& root,
                  const std::string& file,
                  Awm2SampleMap& samples,
                  const Swp00WaveBusMap& bus,
                  bool allowHypothesis,
                  std::string* error) {
    std::vector<std::string> lines;
    if (!readBundleText(root, file, lines, error)) return false;
    if (lines.empty()) return fail(error, "samples file contains no records");

    std::size_t lineNumber = 0;
    for (const auto& line : lines) {
        ++lineNumber;
        const auto f = split(line, '|');
        if (f.size() != 11)
            return fail(error, file + " line " + std::to_string(lineNumber) +
                               " must have eleven pipe-separated fields");

        Awm2SampleRecord sample;
        sample.id = f[0];
        sample.name = f[1];
        std::uint64_t address = 0, length = 0, anchor = 0, preLoop = 0, loop = 0, control = 0;
        if (!parseUnsigned(f[2], 0xffffff, address) ||
            !parseUnsigned(f[3], 0xffffffffu, length) ||
            !parseUnsigned(f[4], 0xffffff, anchor) ||
            !parseUnsigned(f[5], 0xffff, preLoop) ||
            !parseUnsigned(f[6], 0xffff, loop) ||
            !parseUnsigned(f[8], 0xff, control))
            return fail(error, file + " line " + std::to_string(lineNumber) +
                               " has an invalid numeric sample field");

        if (f[7] == "pcm16") sample.format = Swp00SampleFormat::Pcm16;
        else if (f[7] == "pcm12") sample.format = Swp00SampleFormat::Pcm12;
        else if (f[7] == "pcm8") sample.format = Swp00SampleFormat::Pcm8;
        else if (f[7] == "compressed8") sample.format = Swp00SampleFormat::Compressed8;
        else return fail(error, file + " line " + std::to_string(lineNumber) +
                                " has an unknown sample format");

        if (!parseEvidence(f[9], sample.evidence))
            return fail(error, file + " line " + std::to_string(lineNumber) +
                               " has an unknown evidence label");
        if (!evidenceAllowed(sample.evidence, allowHypothesis))
            return fail(error, file + " contains a hypothesis-only sample record");

        sample.dataAddress = static_cast<std::uint32_t>(address);
        sample.encodedByteLength = static_cast<std::uint32_t>(length);
        sample.loopAnchorAddress = static_cast<std::uint32_t>(anchor);
        sample.preLoopSamples = static_cast<std::uint32_t>(preLoop);
        sample.loopSamples = static_cast<std::uint32_t>(loop);
        sample.formatControl = static_cast<std::uint8_t>(control);
        sample.sourceNote = f[10];

        const auto added = samples.add(sample, bus, allowHypothesis);
        if (!added.valid())
            return fail(error, file + " line " + std::to_string(lineNumber) +
                               ": " + std::string(added.message.view()));
    }
    return true;
}

bool parseVoiceZones(const fs::path& root,
                     const std::string& file,
                     Awm2VoiceMap& voices,
                     const Awm2SampleMap& samples,
                     bool allowHypothesis,
                     bool hasElementIndex,
                     std::string* error) {
    std::vector<std::string> lines;
    if (!readBundleText(root, file, lines, error)) return false;
    if (lines.empty()) return fail(error, "voices file contains no records");

    std::size_t lineNumber = 0;
    for (const auto& line : lines) {
        ++lineNumber;
        const auto f = split(line, '|');
        const std::size_t expectedFieldCount = hasElementIndex ? 33 : 32;
        if (f.size() != expectedFieldCount)
            return fail(error, file + " line " + std::to_string(lineNumber) +
                               " must have " + std::to_string(expectedFieldCount) +
                               " fields for the selected runtime bundle version");

        Awm2VoiceZone zone;
        zone.id = f[0];
        zone.sampleId = f[11];
        std::array<std::uint64_t, 10> numeric{};
        const std::array<std::uint64_t, 10> maxima{{
            0x7f, 0x7f, 128, 127, 127, 127, 127, 127, 32767, 0xffff
        }};
        const std::array<std::size_t, 10> indices{{1,2,3,4,5,6,7,8,9,10}};
        for (std::size_t i = 0; i < numeric.size(); ++i) {
            if (i == 8) {
                std::int64_t signedValue = 0;
                if (!parseInteger(f[indices[i]], -32768, 32767, signedValue))
                    return fail(error, file + " line " + std::to_string(lineNumber) +
                                       " has an invalid fine-tune value");
                zone.fineTuneCents = static_cast<std::int16_t>(signedValue);
                continue;
            }
            if (!parseUnsigned(f[indices[i]], maxima[i], numeric[i]))
                return fail(error, file + " line " + std::to_string(lineNumber) +
                                   " has an invalid numeric zone field");
        }
        zone.bankMsb = static_cast<std::uint8_t>(numeric[0]);
        zone.bankLsb = static_cast<std::uint8_t>(numeric[1]);
        zone.programNumber = static_cast<std::uint8_t>(numeric[2]);
        if (hasElementIndex) {
            std::uint64_t elementIndex = 0;
            if (!parseUnsigned(f[32], kMaxAwm2ElementsPerVoice - 1, elementIndex))
                return fail(error, file + " line " + std::to_string(lineNumber) +
                                   " has an invalid AWM2 element index (expected 0..3)");
            zone.elementIndex = static_cast<std::uint8_t>(elementIndex);
        }
        zone.keyLow = static_cast<std::uint8_t>(numeric[3]);
        zone.keyHigh = static_cast<std::uint8_t>(numeric[4]);
        zone.velocityLow = static_cast<std::uint8_t>(numeric[5]);
        zone.velocityHigh = static_cast<std::uint8_t>(numeric[6]);
        zone.rootKey = static_cast<std::uint8_t>(numeric[7]);
        zone.rootPitchWord = static_cast<std::uint16_t>(numeric[9]);
        zone.sourceNote = f[13];

        if (!parseEvidence(f[12], zone.evidence))
            return fail(error, file + " line " + std::to_string(lineNumber) +
                               " has unknown voice-zone evidence");
        if (!evidenceAllowed(zone.evidence, allowHypothesis))
            return fail(error, file + " contains a hypothesis-only voice zone");
        if (samples.find(zone.sampleId) == nullptr)
            return fail(error, file + " line " + std::to_string(lineNumber) +
                               " references an unknown sample ID: " + zone.sampleId);

        Awm2VoiceControlBlock controls;
        if (!parseEvidence(f[14], controls.evidence))
            return fail(error, file + " line " + std::to_string(lineNumber) +
                               " has unknown SWP00 control-profile evidence");
        if (!evidenceAllowed(controls.evidence, allowHypothesis))
            return fail(error, file + " contains a hypothesis-only SWP00 control profile");
        controls.sourceNote = f[15];
        if (controls.sourceNote.empty())
            return fail(error, file + " line " + std::to_string(lineNumber) +
                               " has an empty SWP00 control provenance note");

        for (std::size_t reg = 0; reg < controls.registers.size(); ++reg) {
            std::uint64_t value = 0;
            if (!parseUnsigned(f[16 + reg], 0xff, value))
                return fail(error, file + " line " + std::to_string(lineNumber) +
                                   " has an invalid 7-bit SWP00 register value");
            controls.registers[reg] = static_cast<std::uint8_t>(value);
        }
        if ((controls.registers[8] & 0x80U) != 0)
            return fail(error, file + " line " + std::to_string(lineNumber) +
                               " has the release-trigger bit set in normal Decay Speed");
        zone.swp00Controls = controls;

        std::string detail;
        if (voices.addZone(zone, &detail) != Awm2VoiceMapStatus::Prepared)
            return fail(error, file + " line " + std::to_string(lineNumber) +
                               ": " + detail);
    }
    return true;
}

bool performanceHasVoiceZones(const DecodedPerformance& performance,
                              const Awm2VoiceMap& voices,
                              std::string* error) {
    for (std::size_t layerIndex = 0; layerIndex < performance.layers.size(); ++layerIndex) {
        const auto& layer = performance.layers[layerIndex];
        if (!layer.receivesNotes()) continue;
        const auto selectorMatches = [&layer](const Awm2VoiceZone& zone) {
            return zone.kind == Awm2VoiceZoneKind::Melodic &&
                   zone.bankMsb == layer.voiceBankMsb &&
                   zone.bankLsb == layer.voiceBankLsb &&
                   zone.programNumber == layer.voiceNumber;
        };
        const auto first = std::find_if(
            voices.zones().begin(), voices.zones().end(), selectorMatches);
        if (first == voices.zones().end()) {
            return fail(error, "No voice zone matches active Performance layer " +
                               std::to_string(layerIndex + 1) + " bank/program " +
                               std::to_string(layer.voiceBankMsb) + ":" +
                               std::to_string(layer.voiceBankLsb) + "/" +
                               std::to_string(layer.voiceNumber));
        }

        // The Yamaha Data List EL field is authoritative for documented XG
        // selectors. A bundle must contain at least one zone for every
        // simultaneous element; a single matching zone is not enough to
        // claim that a two-element factory voice is playable.
        const auto resolved = resolveVoice(
            layer.voiceBankMsb, layer.voiceBankLsb, layer.voiceNumber);
        if (resolved.hasElementCount()) {
            for (std::uint8_t element = 0;
                 element < resolved.elementCount; ++element) {
                const bool elementPresent = std::any_of(
                    voices.zones().begin(), voices.zones().end(),
                    [&selectorMatches, element](const Awm2VoiceZone& zone) {
                        return selectorMatches(zone) &&
                               zone.elementIndex == element;
                    });
                if (!elementPresent) {
                    return fail(error,
                        "Runtime bundle is missing AWM2 element " +
                        std::to_string(element) + " of " +
                        std::to_string(resolved.elementCount) +
                        " for active Performance layer " +
                        std::to_string(layerIndex + 1) + " bank/program " +
                        std::to_string(layer.voiceBankMsb) + ":" +
                        std::to_string(layer.voiceBankLsb) + "/" +
                        std::to_string(layer.voiceNumber));
                }
            }
        }
    }
    return true;
}

} // namespace

std::string defaultCs1xRuntimeBundleDirectory() {
    if (const char* overridePath = std::getenv("CS1X_RUNTIME_BUNDLE")) {
        if (*overridePath != '\0') return overridePath;
    }
    if (const char* home = std::getenv("HOME")) {
        if (*home != '\0') {
            return (fs::path(home) / "Library" / "Application Support" /
                    "Yamaha CS1x" / "RuntimeBundle").string();
        }
    }
    return {};
}

std::string defaultCs1xPerformanceLibraryDirectory() {
    if (const char* overridePath = std::getenv("CS1X_USER_PERFORMANCE_LIBRARY")) {
        if (*overridePath != '\0') return overridePath;
    }
    if (const char* home = std::getenv("HOME")) {
        if (*home != '\0') {
            return (fs::path(home) / "Library" / "Application Support" /
                    "Yamaha CS1x" / "Performances").string();
        }
    }
    return {};
}

Cs1xRuntimeSession::Cs1xRuntimeSession()
    : panel_(performance_, multi_),
      dspPreview_(std::make_unique<DspPreviewProcessor>()),
      dispatcher_(swp_, voices_, samples_, busMap_) {
    panel_.attachVoiceDispatcher(&dispatcher_);
}

Cs1xRuntimeSession::~Cs1xRuntimeSession() = default;

bool Cs1xRuntimeSession::loadBundleDirectory(const std::string& directory,
                                             bool allowHypothesis,
                                             std::string* error) {
    if (error) error->clear();
    if (ready_ || host_)
        return fail(error, "A runtime bundle is already loaded; create a new runtime session to replace it");

    std::error_code ec;
    const auto root = fs::canonical(fs::path(directory), ec);
    if (ec || !fs::is_directory(root))
        return fail(error, "Runtime bundle directory does not exist or is not a directory");

    fs::path manifestPath;
    if (!resolveBundleFile(root, "runtime.ini", manifestPath, error))
        return false;
    std::map<std::string, std::string> manifest;
    if (!readManifest(manifestPath, manifest, error)) return false;

    const auto getPath = [&manifest](const char* key) -> const std::string& {
        return manifest.at(key);
    };

    fs::path wave1Path, wave2Path, performancePath;
    const bool hasWaveRom2Dump = getPath("wave_rom_2") != "NO_DUMP";
    if (!resolveBundleFile(root, getPath("wave_rom_1"), wave1Path, error) ||
        (hasWaveRom2Dump &&
         !resolveBundleFile(root, getPath("wave_rom_2"), wave2Path, error)) ||
        !resolveBundlePath(root, getPath("performance"), performancePath, error))
        return false;

    // Check ROM file sizes before allocating their complete contents. This
    // prevents a wrongly selected multi-gigabyte file from being read merely
    // to discover that it cannot be a physical CS1x Wave ROM.
    const auto checkRomFileSize = [error](
        const fs::path& path, const WaveRomChipSpec& spec) -> bool {
        std::error_code sizeError;
        const auto actualSize = fs::file_size(path, sizeError);
        if (sizeError)
            return fail(error, "Cannot determine file size for " +
                               std::string(spec.boardReferenceDesignator) + " (" +
                               std::string(spec.logicalName) + "): " +
                               sizeError.message());
        if (actualSize != spec.capacityBytes)
            return fail(error, std::string(spec.boardReferenceDesignator) + " (" +
                               std::string(spec.logicalName) + ") file size mismatch: expected " +
                               std::to_string(spec.capacityBytes) + " bytes, got " +
                               std::to_string(actualSize));
        return true;
    };
    if (!checkRomFileSize(wave1Path,
                          Cs1xWaveRomSet::spec(WaveRomChip::WaveRom1_32Mbit)))
        return false;
    if (hasWaveRom2Dump &&
        !checkRomFileSize(wave2Path,
                          Cs1xWaveRomSet::spec(WaveRomChip::WaveRom2_4Mbit)))
        return false;

    // Parse and validate all assets into temporary objects first. A malformed
    // manifest cannot leave the live SWP00 renderer with a half-installed map.
    Cs1xWaveRomSet nextRoms;
    try {
        nextRoms.loadWaveRom1(wave1Path.string());
        if (hasWaveRom2Dump)
            nextRoms.loadWaveRom2(wave2Path.string());
    } catch (const std::exception& exception) {
        return fail(error, std::string("Physical Wave ROM validation failed: ") +
                           exception.what());
    }
    if (!nextRoms.hasWaveRom1())
        return fail(error, "Physical Wave ROM 1 (IC20) is required");
    if (!hasWaveRom2Dump && getPath("wave_rom_2_crc32") != "NO_DUMP")
        return fail(error, "When wave_rom_2=NO_DUMP, wave_rom_2_crc32 must also be NO_DUMP");

    // Pin the exact physical image bytes to the CRCs recorded by the local ROM
    // audit. This is a bundle-integrity check, not proof of ROM authenticity.
    std::uint64_t expectedWave1Crc = 0;
    if (!parseUnsigned(manifest.at("wave_rom_1_crc32"), 0xffffffffu,
                       expectedWave1Crc))
        return fail(error, "Wave ROM 1 CRC32 must be a 32-bit decimal or 0x-prefixed hexadecimal value");
    std::uint64_t expectedWave2Crc = 0;
    if (hasWaveRom2Dump &&
        !parseUnsigned(manifest.at("wave_rom_2_crc32"), 0xffffffffu,
                       expectedWave2Crc))
        return fail(error, "Wave ROM 2 CRC32 must be a 32-bit decimal or 0x-prefixed hexadecimal value");

    const auto romAudit = nextRoms.auditAll();
    if (romAudit[0].crc32 != static_cast<std::uint32_t>(expectedWave1Crc))
        return fail(error, "Wave ROM 1 (IC20) CRC32 mismatch: runtime.ini expected " +
                           std::to_string(expectedWave1Crc) + ", loaded " +
                           std::to_string(romAudit[0].crc32));
    if (hasWaveRom2Dump &&
        romAudit[1].crc32 != static_cast<std::uint32_t>(expectedWave2Crc))
        return fail(error, "Wave ROM 2 (IC21) CRC32 mismatch: runtime.ini expected " +
                           std::to_string(expectedWave2Crc) + ", loaded " +
                           std::to_string(romAudit[1].crc32));

    Performance parsedPerformance;
    DecodedPerformance nextPerformance;
    std::vector<PerformanceBank> parsedPerformanceBanks;
    std::vector<std::string> parsedPerformanceBankNames;
    std::vector<std::array<bool, 128>> parsedPerformanceSlotPresence;
    std::string detail;

    const auto parseBankFile = [&](const fs::path& bankPath) -> bool {
        std::vector<std::uint8_t> bytes;
        try {
            bytes = RomImage::load(bankPath.string()).bytes();
        } catch (const std::exception& exception) {
            return fail(error, "Could not read Performance bank " +
                               bankPath.filename().string() + ": " +
                               exception.what());
        }
        const auto messages = splitSysEx(bytes);
        auto bank = parsePerformanceBank(messages, true);
        std::array<bool, 128> slotPresence{};
        if (bank.complete && bank.performances.size() == 128) {
            // Migrate only the exact old MU50 XG Bank 0 generator signature.
            // Genuine CS1x split-key banks fail that signature and stay raw.
            (void)normalizeLegacyMu50XgBank0PerformanceNoteRanges(bank);
            slotPresence.fill(true);
        } else {
            // Individual factory/user Performance dumps are seven-packet
            // checksum-valid SysEx records addressed by page 0x70 and slot
            // 0..127. Keep the original slot number; do not invent the other
            // 127 records or pretend this file is a complete bank.
            Performance single;
            if (!parsePerformance(messages, single, true) ||
                single.addressPage != 0x70) {
                return fail(error, "Performance file " +
                                   bankPath.filename().string() +
                                   " is neither a complete checksum-valid 128-slot bank "
                                   "nor one complete checksum-valid User Performance dump");
            }
            const auto slot = static_cast<std::size_t>(single.slot);
            bank.performances.clear();
            bank.performances.resize(128);
            bank.performances[slot] = std::move(single);
            slotPresence[slot] = true;
        }
        parsedPerformanceBanks.push_back(std::move(bank));
        parsedPerformanceBankNames.push_back(bankPath.stem().string());
        parsedPerformanceSlotPresence.push_back(slotPresence);
        return true;
    };

    if (fs::is_directory(performancePath)) {
        // Directory mode accepts a library folder containing complete banks.
        // Paths are sorted for stable CC0 bank numbering across launches.
        std::vector<std::pair<std::string, fs::path>> bankFiles;
        std::error_code iteratorError;
        for (fs::recursive_directory_iterator it(
                 performancePath, fs::directory_options::skip_permission_denied,
                 iteratorError), end;
             !iteratorError && it != end; it.increment(iteratorError)) {
            if (!it->is_regular_file()) continue;
            auto extension = it->path().extension().string();
            std::transform(extension.begin(), extension.end(), extension.begin(),
                           [](unsigned char ch) {
                               return static_cast<char>(std::tolower(ch));
                           });
            if (extension != ".bank" && extension != ".syx" &&
                extension != ".sx")
                continue;

            // A regular-file symlink can still resolve outside the selected
            // Runtime Bundle. Re-resolve every bank through the same canonical
            // root-containment check used by runtime.ini resources.
            const auto relative = it->path().lexically_relative(root).generic_string();
            fs::path safeBankPath;
            if (!resolveBundleFile(root, relative, safeBankPath, error))
                return false;
            bankFiles.emplace_back(relative, std::move(safeBankPath));
        }
        if (iteratorError)
            return fail(error, "Could not enumerate Performance library directory: " +
                               iteratorError.message());
        std::sort(bankFiles.begin(), bankFiles.end(),
                  [](const auto& left, const auto& right) {
                      return left.first < right.first;
                  });
        for (const auto& bankFile : bankFiles)
            if (!parseBankFile(bankFile.second)) return false;
        if (parsedPerformanceBanks.empty())
            return fail(error, "Performance library directory contains no complete .bank/.syx/.sx 128-slot banks");
    } else {
        std::vector<std::uint8_t> performanceBytes;
        try {
            performanceBytes = RomImage::load(performancePath.string()).bytes();
        } catch (const std::exception& exception) {
            return fail(error, std::string("Could not read Performance SysEx: ") +
                               exception.what());
        }
        const auto messages = splitSysEx(performanceBytes);
        auto parsedBank = parsePerformanceBank(messages, true);
        std::array<bool, 128> slotPresence{};
        if (parsedBank.complete && parsedBank.performances.size() == 128) {
            (void)normalizeLegacyMu50XgBank0PerformanceNoteRanges(parsedBank);
            slotPresence.fill(true);
            parsedPerformanceBanks.push_back(std::move(parsedBank));
            parsedPerformanceBankNames.push_back(performancePath.stem().string());
            parsedPerformanceSlotPresence.push_back(slotPresence);
        } else {
            if (!parsePerformance(messages, parsedPerformance, true))
                return fail(error, "Performance SysEx must contain one complete checksum-valid User Performance or a complete 128-slot bank");
            if (parsedPerformance.addressPage == 0x70) {
                const auto slot = static_cast<std::size_t>(parsedPerformance.slot);
                parsedBank.performances.clear();
                parsedBank.performances.resize(128);
                parsedBank.performances[slot] = parsedPerformance;
                slotPresence[slot] = true;
                parsedPerformanceBanks.push_back(std::move(parsedBank));
                parsedPerformanceBankNames.push_back(performancePath.stem().string());
                parsedPerformanceSlotPresence.push_back(slotPresence);
            } else {
                // Preserve support for a 0x60 current-edit-buffer SysEx file;
                // it is a live performance but has no factory/user slot ID.
                if (!decodePerformance(parsedPerformance, nextPerformance,
                                       true, &detail))
                    return fail(error, "Performance SysEx decode failed: " + detail);
            }
        }
    }

    Swp00WaveBusMap nextBus;
    if (!parseWaveWindows(root, getPath("wave_windows"), nextBus,
                          allowHypothesis, error))
        return false;
    Awm2SampleMap nextSamples;
    if (!parseSamples(root, getPath("samples"), nextSamples,
                      nextBus, allowHypothesis, error))
        return false;
    Awm2VoiceMap nextVoices;
    const bool bundleHasElementIndex =
        manifest.at("format") == "CS1X_RUNTIME_BUNDLE_V3";
    if (!parseVoiceZones(root, getPath("voices"), nextVoices,
                         nextSamples, allowHypothesis,
                         bundleHasElementIndex, error))
        return false;
    std::vector<RuntimePerformanceBank> nextPerformanceBanks;
    std::int16_t nextCurrentPerformanceBankIndex = -1;
    std::int16_t nextCurrentPerformanceSlot = -1;
    if (!parsedPerformanceBanks.empty()) {
        nextPerformanceBanks.reserve(parsedPerformanceBanks.size());
        for (std::size_t bankIndex = 0;
             bankIndex < parsedPerformanceBanks.size(); ++bankIndex) {
            auto& parsedBank = parsedPerformanceBanks[bankIndex];
            RuntimePerformanceBank runtimeBank;
            runtimeBank.name = parsedPerformanceBankNames[bankIndex];
            runtimeBank.slotPresent = parsedPerformanceSlotPresence[bankIndex];
            for (std::size_t slot = 0; slot < runtimeBank.performances.size(); ++slot) {
                if (!runtimeBank.slotPresent[slot]) continue;
                if (!decodePerformance(parsedBank.performances[slot],
                                       runtimeBank.performances[slot],
                                       true, &detail)) {
                    return fail(error, "Performance source " +
                                       runtimeBank.name + " slot " +
                                       std::to_string(slot + 1) +
                                       " decode failed: " + detail);
                }
                std::string slotError;
                runtimeBank.slotAvailable[slot] =
                    performanceHasVoiceZones(runtimeBank.performances[slot],
                                              nextVoices, &slotError);
                if (runtimeBank.slotAvailable[slot] &&
                    runtimeBank.firstPlayableSlot < 0)
                    runtimeBank.firstPlayableSlot =
                        static_cast<std::int16_t>(slot);
            }
            nextPerformanceBanks.push_back(std::move(runtimeBank));
        }

        // Use the first bank with at least one compatible slot. Retain all
        // other banks, including banks whose current voice map is incomplete,
        // so the availability query is truthful and deterministic.
        for (std::size_t bankIndex = 0;
             bankIndex < nextPerformanceBanks.size(); ++bankIndex) {
            if (nextPerformanceBanks[bankIndex].firstPlayableSlot >= 0) {
                nextCurrentPerformanceBankIndex =
                    static_cast<std::int16_t>(bankIndex);
                nextCurrentPerformanceSlot =
                    nextPerformanceBanks[bankIndex].slotAvailable[0]
                        ? 0 : nextPerformanceBanks[bankIndex].firstPlayableSlot;
                break;
            }
        }
        if (nextCurrentPerformanceBankIndex < 0)
            return fail(error, "Performance library contains no slots compatible with the loaded AWM2 voice map");
        const auto& selectedBank = nextPerformanceBanks[
            static_cast<std::size_t>(nextCurrentPerformanceBankIndex)];
        nextPerformance = selectedBank.performances[
            static_cast<std::size_t>(nextCurrentPerformanceSlot)];
    } else if (!performanceHasVoiceZones(nextPerformance, nextVoices, error)) {
        return false;
    }

    // A manifest may opt into a clearly separate post-SWP00 DSP audition
    // stage. This must never be labelled as a native Yamaha MEG image.
    DspPreviewPreset nextDspPreview = DspPreviewPreset::Off;
    std::uint8_t nextDspPreviewWet = 28;
    if (const auto it = manifest.find("dsp_preview"); it != manifest.end()) {
        const auto value = it->second;
        nextDspPreview = parseDspPreviewPreset(value);
        const bool known = value == "off" || value == "room" || value == "hall" ||
                           value == "hall_chorus" || value == "chorus";
        if (!known)
            return fail(error, "dsp_preview must be off, room, hall, hall_chorus or chorus");
        if (nextDspPreview != DspPreviewPreset::Off) {
            const auto provenance = manifest.find("dsp_preview_provenance");
            if (provenance == manifest.end() ||
                provenance->second != "software_preview_post_swp00_not_native_meg")
                return fail(error, "DSP preview requires explicit software-preview provenance; it is not native SWP00 MEG");
        }
    }
    if (const auto it = manifest.find("dsp_preview_mix"); it != manifest.end()) {
        std::uint64_t value = 0;
        if (!parseUnsigned(it->second, 60, value))
            return fail(error, "dsp_preview_mix must be an integer from 0 to 60 percent");
        nextDspPreviewWet = static_cast<std::uint8_t>(value);
    }

    std::array<std::uint8_t, 4> nextReleaseByLayer{};
    std::array<std::uint8_t, 16> nextReleaseByPart{};
    if (!parseReleaseSpeeds(manifest.at("release_by_layer"),
                            nextReleaseByLayer.size(),
                            nextReleaseByLayer.data(), error,
                            "release_by_layer") ||
        !parseReleaseSpeeds(manifest.at("release_by_part"),
                            nextReleaseByPart.size(),
                            nextReleaseByPart.data(), error,
                            "release_by_part"))
        return false;

    std::vector<std::uint8_t> logicalWaveAddressSpace;
    if (!nextBus.materializeAddressSpace(nextRoms, logicalWaveAddressSpace,
                                         allowHypothesis, &detail))
        return fail(error, "SWP00 waveform address map could not be materialized: " +
                           detail);

    // Commit the validated package only after all files, mappings and voice
    // records passed. The SWP00 core holds the address-space vector by value.
    roms_ = std::move(nextRoms);
    busMap_ = std::move(nextBus);
    samples_ = std::move(nextSamples);
    voices_ = std::move(nextVoices);
    performance_ = std::move(nextPerformance);
    performanceBanks_ = std::move(nextPerformanceBanks);
    currentPerformanceBankIndex_.store(nextCurrentPerformanceBankIndex,
                                       std::memory_order_release);
    currentPerformanceSlot_.store(nextCurrentPerformanceSlot,
                                  std::memory_order_release);
    pendingPerformanceSelection_.store(-1, std::memory_order_release);
    // This method is called only while the host callbacks are stopped.
    // Drop the old host before replacing its referenced Performance/maps, and
    // clear its voice leases before resetting the SWP00 hardware state.
    host_.reset();
    dispatcher_.resetForRuntimeReplacement();
    ready_ = false;
    releaseByLayer_ = nextReleaseByLayer;
    releaseByPart_ = nextReleaseByPart;
    swp_.set_wave_rom(std::move(logicalWaveAddressSpace));
    swp_.reset();

    // The reverse-ported SWP00 starts with its 0x200..0x37F DSP coefficient
    // RAM cleared. Without the host DSP initialization program, the final
    // dry ADC path multiplies by m_const[0xBE] (left) and m_const[0x01]
    // (right), so a correctly started sample is still mathematically silent.
    // The explicitly experimental/reference path installs only unity dry
    // output coefficients. This is an audible Wave1 audition aid, not a claim
    // that the missing Yamaha DSP/MEG effect initialization has been recovered.
    if (allowHypothesis) {
        swp_.write_register(0x37d, 0x80); // const[0xBE] = +1.0, left dry gain
        swp_.write_register(0x203, 0x80); // const[0x01] = +1.0, right dry gain
    }

    panel_.refreshPerformanceBase();
    panel_.setMode(Cs1xPanelMode::Performance);
    host_ = std::make_unique<Cs1xSwp00AudioHost>(
        swp_, dispatcher_, performance_, multi_, panel_,
        releaseByLayer_, releaseByPart_, allowHypothesis);
    // One Multi Part note may fan out across multiple AWM2 elements.
    // Reserve the full physical SWP00 channel count for a single held group.
    if (!host_->prepare(64, 32)) {
        host_.reset();
        return fail(error, "SWP00 dispatcher could not reserve its setup-time voice capacity");
    }
    if (dspPreview_)
        dspPreview_->configure(nextDspPreview, nextDspPreviewWet);
    ready_ = true;
    return true;
}

bool Cs1xRuntimeSession::loadPerformanceLibraryDirectory(
    const std::string& directory, std::string* error) {
    if (error) error->clear();
    if (!ready_ || !host_)
        return fail(error, "Load the Runtime Bundle before importing User Performances");
    if (directory.empty()) return true;

    std::error_code ec;
    if (!fs::exists(directory, ec)) return !ec;
    const auto root = fs::canonical(fs::path(directory), ec);
    if (ec || !fs::is_directory(root))
        return fail(error, "User Performance library is not a directory");

    std::vector<fs::path> files;
    for (fs::directory_iterator it(root, fs::directory_options::skip_permission_denied, ec),
                                end;
         !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file()) continue;
        auto extension = it->path().extension().string();
        std::transform(extension.begin(), extension.end(), extension.begin(),
                       [](unsigned char ch) {
                           return static_cast<char>(std::tolower(ch));
                       });
        if (extension == ".syx" || extension == ".sx" ||
            extension == ".bank")
            files.push_back(it->path());
    }
    if (ec)
        return fail(error, "Could not enumerate User Performance library: " +
                           ec.message());
    std::sort(files.begin(), files.end());
    std::int32_t firstImportedSelection = -1;

    for (const auto& path : files) {
        const auto bankName = path.stem().string();
        const auto duplicate = std::find_if(
            performanceBanks_.begin(), performanceBanks_.end(),
            [&bankName](const RuntimePerformanceBank& bank) {
                return bank.name == bankName;
            });
        if (duplicate != performanceBanks_.end()) continue;
        if (performanceBanks_.size() >= 256)
            return fail(error, "User Performance library exceeds the 256-bank AU limit");

        std::vector<std::uint8_t> bytes;
        try {
            bytes = RomImage::load(path.string()).bytes();
        } catch (const std::exception& exception) {
            return fail(error, "Could not read User Performance " + path.filename().string() +
                               ": " + exception.what());
        }

        const auto messages = splitSysEx(bytes);
        auto parsedBank = parsePerformanceBank(messages, true);
        if (parsedBank.complete && parsedBank.performances.size() == 128) {
            (void)normalizeLegacyMu50XgBank0PerformanceNoteRanges(parsedBank);
            RuntimePerformanceBank bank;
            bank.name = bankName;
            bank.slotPresent.fill(true);
            std::string detail;
            for (std::size_t slot = 0; slot < 128; ++slot) {
                if (!decodePerformance(parsedBank.performances[slot],
                                       bank.performances[slot], true, &detail)) {
                    return fail(error, "Performance bank " +
                                       path.filename().string() + " slot " +
                                       std::to_string(slot + 1) +
                                       " decode failed: " + detail);
                }
                std::string mapError;
                bank.slotAvailable[slot] =
                    performanceHasVoiceZones(bank.performances[slot],
                                              voices_, &mapError);
                if (bank.slotAvailable[slot] && bank.firstPlayableSlot < 0)
                    bank.firstPlayableSlot = static_cast<std::int16_t>(slot);
            }

            const auto importedBankIndex = performanceBanks_.size();
            performanceBanks_.push_back(std::move(bank));
            if (firstImportedSelection < 0) {
                firstImportedSelection = static_cast<std::int32_t>(
                    importedBankIndex * 128U);
            }
            continue;
        }

        auto extension = path.extension().string();
        std::transform(extension.begin(), extension.end(), extension.begin(),
                       [](unsigned char ch) {
                           return static_cast<char>(std::tolower(ch));
                       });
        if (extension == ".bank") {
            return fail(error, "Performance bank " + path.filename().string() +
                               " is not a complete checksum-valid 128-slot CS1x bank");
        }

        Performance source;
        if (!parsePerformance(messages, source, true) || source.addressPage != 0x70)
            return fail(error, "User Performance " + path.filename().string() +
                               " is not one checksum-valid seven-packet CS1x User Performance");

        DecodedPerformance decoded;
        std::string detail;
        if (!decodePerformance(source, decoded, true, &detail))
            return fail(error, "User Performance " + path.filename().string() +
                               " decode failed: " + detail);

        RuntimePerformanceBank bank;
        bank.name = bankName;
        bank.slotPresent[source.slot] = true;
        bank.performances[source.slot] = std::move(decoded);
        std::string mapError;
        bank.slotAvailable[source.slot] =
            performanceHasVoiceZones(bank.performances[source.slot], voices_, &mapError);
        if (bank.slotAvailable[source.slot])
            bank.firstPlayableSlot = static_cast<std::int16_t>(source.slot);

        const auto importedBankIndex = performanceBanks_.size();
        performanceBanks_.push_back(std::move(bank));
        if (firstImportedSelection < 0) {
            firstImportedSelection = static_cast<std::int32_t>(
                importedBankIndex * 128U + source.slot);
        }
    }

    // A single Current-Edit-Buffer performance in runtime.ini has no bank/slot
    // identity. If no numbered Performance was active before this import, make
    // the first user-supplied record the initial selection at the next render
    // boundary. Existing banked Runtime selections are left untouched.
    if (currentPerformanceBankIndex_.load(std::memory_order_acquire) < 0 &&
        currentPerformanceSlot_.load(std::memory_order_acquire) < 0 &&
        firstImportedSelection >= 0 &&
        pendingPerformanceSelection_.load(std::memory_order_acquire) < 0) {
        pendingPerformanceSelection_.store(
            firstImportedSelection, std::memory_order_release);
    }
    return true;
}

Swp00HostInputStatus Cs1xRuntimeSession::enqueueMidi(
    std::uint8_t status, std::uint8_t data1, std::uint8_t data2) noexcept {
    if (!ready_ || !host_) return Swp00HostInputStatus::InvalidMessage;
    return host_->enqueueMidi(status, data1, data2);
}

Swp00HostInputStatus Cs1xRuntimeSession::enqueueMidiAtFrameOffset(
    std::uint8_t status, std::uint8_t data1, std::uint8_t data2,
    std::uint32_t frameOffset) noexcept {
    if (!ready_ || !host_) return Swp00HostInputStatus::InvalidMessage;
    return host_->enqueueMidiAtFrameOffset(status, data1, data2, frameOffset);
}

Swp00HostInputStatus Cs1xRuntimeSession::enqueueMidiAtFrameOffsetNonBlocking(
    std::uint8_t status, std::uint8_t data1, std::uint8_t data2,
    std::uint32_t frameOffset) noexcept {
    if (!ready_ || !host_) return Swp00HostInputStatus::InvalidMessage;
    return host_->enqueueMidiAtFrameOffsetNonBlocking(
        status, data1, data2, frameOffset);
}

Swp00HostInputStatus Cs1xRuntimeSession::enqueuePanelControl(
    const char* control, std::uint8_t value) noexcept {
    if (!ready_ || !host_) return Swp00HostInputStatus::InvalidMessage;
    return host_->enqueuePanelControl(control, value);
}

Swp00HostInputStatus Cs1xRuntimeSession::enqueuePanelControlAtFrameOffset(
    const char* control, std::uint8_t value,
    std::uint32_t frameOffset) noexcept {
    if (!ready_ || !host_) return Swp00HostInputStatus::InvalidMessage;
    return host_->enqueuePanelControlAtFrameOffset(
        control, value, frameOffset);
}

Swp00HostInputStatus Cs1xRuntimeSession::enqueuePanelControlAtFrameOffsetNonBlocking(
    const char* control, std::uint8_t value,
    std::uint32_t frameOffset) noexcept {
    if (!ready_ || !host_) return Swp00HostInputStatus::InvalidMessage;
    return host_->enqueuePanelControlAtFrameOffsetNonBlocking(
        control, value, frameOffset);
}

bool Cs1xRuntimeSession::isPerformanceSlotAvailable(
    std::uint8_t slot) const noexcept {
    if (slot >= 128) return false;
    const auto bankIndex =
        currentPerformanceBankIndex_.load(std::memory_order_acquire);
    if (bankIndex < 0 ||
        static_cast<std::size_t>(bankIndex) >= performanceBanks_.size())
        return false;
    return performanceBanks_[static_cast<std::size_t>(bankIndex)]
        .slotAvailable[slot];
}

bool Cs1xRuntimeSession::isPerformanceSlotPresent(
    std::size_t bankIndex, std::size_t slot) const noexcept {
    return bankIndex < performanceBanks_.size() && slot < 128 &&
           performanceBanks_[bankIndex].slotPresent[slot];
}

bool Cs1xRuntimeSession::isPerformanceSlotAvailable(
    std::size_t bankIndex, std::size_t slot) const noexcept {
    return bankIndex < performanceBanks_.size() && slot < 128 &&
           performanceBanks_[bankIndex].slotAvailable[slot];
}

std::string Cs1xRuntimeSession::performanceBankName(
    std::size_t bankIndex) const {
    if (bankIndex >= performanceBanks_.size()) return {};
    auto name = performanceBanks_[bankIndex].name;
    if (name.size() > 3 &&
        std::isdigit(static_cast<unsigned char>(name[0])) &&
        std::isdigit(static_cast<unsigned char>(name[1])) &&
        name[2] == '_')
        name.erase(0, 3);
    return name;
}

std::string Cs1xRuntimeSession::performancePresetName(
    std::size_t bankIndex, std::size_t slot) const {
    if (bankIndex >= performanceBanks_.size() || slot >= 128 ||
        !performanceBanks_[bankIndex].slotPresent[slot])
        return {};

    // Present but unmapped records keep their authentic SysEx names; absent
    // slots in sparse single-Performance sources return an empty name.
    const auto& common =
        performanceBanks_[bankIndex].performances[slot].common;
    std::string performanceName;
    performanceName.reserve(common.name.size());
    for (const auto value : common.name) {
        const auto ch = static_cast<unsigned char>(value);
        if (ch == 0) break;
        if (std::isprint(ch)) performanceName.push_back(static_cast<char>(ch));
    }
    while (!performanceName.empty() &&
           std::isspace(static_cast<unsigned char>(performanceName.back())))
        performanceName.pop_back();
    while (!performanceName.empty() &&
           std::isspace(static_cast<unsigned char>(performanceName.front())))
        performanceName.erase(performanceName.begin());
    if (performanceName.empty()) performanceName = "Performance";

    auto bankName = performanceBankName(bankIndex);
    if (bankName.empty()) bankName = "Bank " + std::to_string(bankIndex + 1);
    const auto program = slot + 1;
    std::string programLabel = std::to_string(program);
    if (programLabel.size() < 3)
        programLabel.insert(programLabel.begin(), 3 - programLabel.size(), '0');
    return bankName + " / " + performanceName + " (P" + programLabel + ")";
}

bool Cs1xRuntimeSession::requestPerformanceBankSelect(
    std::uint8_t bankIndex) noexcept {
    if (!ready_ || panel_.audioMode() != Cs1xPanelMode::Performance ||
        static_cast<std::size_t>(bankIndex) >= performanceBanks_.size())
        return false;

    const auto& bank = performanceBanks_[bankIndex];
    if (bank.firstPlayableSlot < 0) return false;

    const auto pending = pendingPerformanceSelection_.load(
        std::memory_order_acquire);
    auto slot = pending >= 0
        ? static_cast<std::size_t>(pending % 128)
        : static_cast<std::size_t>(std::max<std::int16_t>(
              0, currentPerformanceSlot_.load(std::memory_order_acquire)));
    if (slot >= 128 || !bank.slotAvailable[slot])
        slot = static_cast<std::size_t>(bank.firstPlayableSlot);

    pendingPerformanceSelection_.store(
        static_cast<std::int32_t>(static_cast<std::size_t>(bankIndex) * 128U +
                                  slot),
        std::memory_order_release);
    return true;
}

bool Cs1xRuntimeSession::requestPerformanceProgramChange(
    std::uint8_t program) noexcept {
    if (!ready_ || program >= 128 ||
        panel_.audioMode() != Cs1xPanelMode::Performance)
        return false;

    const auto pending = pendingPerformanceSelection_.load(
        std::memory_order_acquire);
    const auto bankIndex = pending >= 0
        ? static_cast<std::size_t>(pending / 128)
        : static_cast<std::size_t>(std::max<std::int16_t>(
              0, currentPerformanceBankIndex_.load(std::memory_order_acquire)));
    if (bankIndex >= performanceBanks_.size() ||
        !performanceBanks_[bankIndex].slotAvailable[program])
        return false;

    pendingPerformanceSelection_.store(
        static_cast<std::int32_t>(bankIndex * 128U + program),
        std::memory_order_release);
    return true;
}

bool Cs1xRuntimeSession::requestPerformancePreset(
    std::size_t bankIndex, std::size_t slot) noexcept {
    if (!ready_ || panel_.audioMode() != Cs1xPanelMode::Performance ||
        bankIndex >= performanceBanks_.size() || bankIndex > 255 ||
        slot >= 128 || !performanceBanks_[bankIndex].slotPresent[slot])
        return false;

    pendingPerformanceSelection_.store(
        static_cast<std::int32_t>(bankIndex * 128U + slot),
        std::memory_order_release);
    return true;
}

void Cs1xRuntimeSession::applyPendingPerformanceSelection() noexcept {
    const auto requested =
        pendingPerformanceSelection_.exchange(-1, std::memory_order_acq_rel);
    if (requested < 0 || panel_.audioMode() != Cs1xPanelMode::Performance)
        return;

    const auto targetBank = static_cast<std::size_t>(requested / 128);
    const auto targetSlot = static_cast<std::size_t>(requested % 128);
    if (targetBank >= performanceBanks_.size() || targetSlot >= 128)
        return;

    const auto& bank = performanceBanks_[targetBank];
    if (!bank.slotPresent[targetSlot])
        return;

    const auto currentBank =
        currentPerformanceBankIndex_.load(std::memory_order_relaxed);
    const auto currentSlot =
        currentPerformanceSlot_.load(std::memory_order_relaxed);
    if (static_cast<std::int16_t>(targetBank) == currentBank &&
        static_cast<std::int16_t>(targetSlot) == currentSlot)
        return;

    // Release every Performance-mode MIDI channel using the caller-supplied
    // release speeds before changing layer routing. No filesystem access or
    // allocation is performed on this audio-thread path.
    for (std::uint8_t channel = 0; channel < 16; ++channel) {
        const auto released =
            dispatcher_.allNotesOffRealtime(channel, releaseByLayer_);
        if (released.status != Swp00AllNotesOffStatus::Completed) {
            pendingPerformanceSelection_.store(
                requested, std::memory_order_release);
            return;
        }
    }

    performance_ = bank.performances[targetSlot];
    panel_.refreshPerformanceBase();
    currentPerformanceBankIndex_.store(
        static_cast<std::int16_t>(targetBank), std::memory_order_release);
    currentPerformanceSlot_.store(
        static_cast<std::int16_t>(targetSlot), std::memory_order_release);
}

Swp00MidiBlockResult Cs1xRuntimeSession::renderInterleaved(
    float* output, std::size_t frameCount) noexcept {
    if (host_ && ready_) {
        applyPendingPerformanceSelection();
        auto result = host_->renderInterleaved(output, frameCount);
        if (result.status == Swp00MidiBlockStatus::Rendered && dspPreview_)
            dspPreview_->processInterleaved(output, frameCount);
        return result;
    }
    if (output != nullptr) std::fill_n(output, frameCount * 2, 0.0f);
    Swp00MidiBlockResult result;
    result.status = Swp00MidiBlockStatus::InvalidBuffer;
    return result;
}

} // namespace cs1x
