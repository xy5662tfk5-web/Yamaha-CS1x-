#include "cs1x/swp00_wave_bus_map.hpp"
#include "cs1x/swp00.hpp"

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>

namespace cs1x {
namespace {

bool fail(std::string* error, const char* message) {
    if (error) *error = message;
    return false;
}

bool evidenceAllowed(WaveMapEvidence evidence, bool allowHypothesis) noexcept {
    return evidence != WaveMapEvidence::Hypothesis || allowHypothesis;
}

bool overlaps(std::uint32_t aBase, std::uint32_t aLength,
              std::uint32_t bBase, std::uint32_t bLength) noexcept {
    const std::uint64_t aEnd = static_cast<std::uint64_t>(aBase) + aLength;
    const std::uint64_t bEnd = static_cast<std::uint64_t>(bBase) + bLength;
    return static_cast<std::uint64_t>(aBase) < bEnd &&
           static_cast<std::uint64_t>(bBase) < aEnd;
}

} // namespace

bool Swp00WaveBusMap::addWindow(const WaveRomWindow& window, std::string* error) {
    if (error) error->clear();
    if (window.length == 0)
        return fail(error, "Wave ROM window length must be non-zero");
    if (window.sourceNote.empty())
        return fail(error, "Wave ROM window must record its evidence/source note");

    const std::uint64_t busEnd =
        static_cast<std::uint64_t>(window.busBase) + window.length;
    if (busEnd > addressSpaceBytes)
        return fail(error, "Wave ROM window exceeds the SWP00 24-bit address space");

    std::size_t physicalCapacity = 0;
    try {
        physicalCapacity = Cs1xWaveRomSet::spec(window.chip).capacityBytes;
    } catch (const std::invalid_argument&) {
        return fail(error, "Wave ROM window refers to an unknown physical chip");
    }

    const std::uint64_t physicalEnd =
        static_cast<std::uint64_t>(window.chipOffset) + window.length;
    if (physicalEnd > physicalCapacity)
        return fail(error, "Wave ROM window exceeds the selected physical chip");

    for (const auto& existing : windows_) {
        if (overlaps(window.busBase, window.length,
                     existing.busBase, existing.length))
            return fail(error, "Wave ROM bus windows must not overlap");
    }

    windows_.push_back(window);
    std::sort(windows_.begin(), windows_.end(),
              [](const WaveRomWindow& a, const WaveRomWindow& b) {
                  return a.busBase < b.busBase;
              });
    return true;
}

void Swp00WaveBusMap::clear() noexcept {
    windows_.clear();
}

WaveBusReadStatus Swp00WaveBusMap::readByte(const Cs1xWaveRomSet& roms,
                                            std::uint32_t busAddress,
                                            std::uint8_t& value,
                                            bool allowHypothesis) const noexcept {
    if (busAddress >= addressSpaceBytes)
        return WaveBusReadStatus::InvalidAddress;

    for (const auto& window : windows_) {
        if (busAddress < window.busBase)
            break;
        const std::uint64_t end =
            static_cast<std::uint64_t>(window.busBase) + window.length;
        if (busAddress >= end)
            continue;

        if (!evidenceAllowed(window.evidence, allowHypothesis))
            return WaveBusReadStatus::EvidenceNotVerified;

        const auto physicalAddress =
            window.chipOffset + (busAddress - window.busBase);
        if (!roms.readByte(window.chip, physicalAddress, value))
            return WaveBusReadStatus::PhysicalRomNotLoaded;
        return WaveBusReadStatus::Read;
    }
    return WaveBusReadStatus::Unmapped;
}

bool Swp00WaveBusMap::covers(std::uint32_t address,
                             std::size_t length,
                             bool allowHypothesis) const noexcept {
    if (length == 0)
        return true;
    const std::uint64_t end = static_cast<std::uint64_t>(address) + length;
    if (address >= addressSpaceBytes || end > addressSpaceBytes)
        return false;

    std::uint64_t cursor = address;
    for (const auto& window : windows_) {
        const std::uint64_t windowStart = window.busBase;
        const std::uint64_t windowEnd = windowStart + window.length;
        if (windowEnd <= cursor)
            continue;
        if (windowStart > cursor)
            return false;
        if (!evidenceAllowed(window.evidence, allowHypothesis))
            return false;
        cursor = std::min(end, windowEnd);
        if (cursor == end)
            return true;
    }
    return false;
}

bool Swp00WaveBusMap::materializeAddressSpace(
    const Cs1xWaveRomSet& roms,
    std::vector<std::uint8_t>& output,
    bool allowHypothesis,
    std::string* error) const {
    if (error) error->clear();
    if (windows_.empty()) {
        if (error) *error = "Cannot materialize an empty SWP00 wave-bus map";
        return false;
    }

    std::vector<std::uint8_t> mapped(addressSpaceBytes, 0xff);
    for (const auto& window : windows_) {
        if (!evidenceAllowed(window.evidence, allowHypothesis)) {
            if (error) *error = "Refusing to materialize a hypothesis-only Wave ROM window";
            return false;
        }

        for (std::uint32_t offset = 0; offset < window.length; ++offset) {
            std::uint8_t value = 0xff;
            if (!roms.readByte(window.chip, window.chipOffset + offset, value)) {
                if (error) *error = "A physical Wave ROM window refers to an unloaded chip or invalid offset";
                return false;
            }
            mapped[window.busBase + offset] = value;
        }
    }

    output = std::move(mapped);
    return true;
}

bool Swp00WaveBusMap::bindToSwp00(
    Swp00& swp,
    const Cs1xWaveRomSet& roms,
    bool allowHypothesis,
    std::string* error) const {
    std::vector<std::uint8_t> mapped;
    if (!materializeAddressSpace(roms, mapped, allowHypothesis, error))
        return false;
    swp.set_wave_rom(std::move(mapped));
    return true;
}

} // namespace cs1x
