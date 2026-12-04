#include "cs1x/cs1x_wave_rom_set.hpp"

#include <stdexcept>
#include <utility>

namespace cs1x {
namespace {

constexpr std::array<WaveRomChipSpec, 2> kChipSpecs{{
    {WaveRomChip::WaveRom1_32Mbit, "Wave ROM 1", "IC20", "MX23C3210MC-12", "XR709A00", 32u * 1024u * 1024u, Cs1xWaveRomSet::waveRom1Bytes, 22, 8},
    {WaveRomChip::WaveRom2_4Mbit, "Wave ROM 2", "IC21", "MSM534021B", "XS291A00", 4u * 1024u * 1024u, Cs1xWaveRomSet::waveRom2Bytes, 19, 8}
}};

std::size_t chipIndex(WaveRomChip chip) {
    switch (chip) {
    case WaveRomChip::WaveRom1_32Mbit: return 0;
    case WaveRomChip::WaveRom2_4Mbit: return 1;
    }
    throw std::invalid_argument("Unknown CS1x waveform ROM chip");
}

const std::optional<RomImage>& imageFor(
    WaveRomChip chip,
    const std::optional<RomImage>& wave1,
    const std::optional<RomImage>& wave2) noexcept {
    return chip == WaveRomChip::WaveRom1_32Mbit ? wave1 : wave2;
}

} // namespace

const WaveRomChipSpec& Cs1xWaveRomSet::spec(WaveRomChip chip) {
    return kChipSpecs[chipIndex(chip)];
}

void Cs1xWaveRomSet::loadWaveRom1(const std::string& path) {
    setWaveRom1(RomImage::load(path, waveRom1Bytes));
}

void Cs1xWaveRomSet::loadWaveRom2(const std::string& path) {
    setWaveRom2(RomImage::load(path, waveRom2Bytes));
}

void Cs1xWaveRomSet::setWaveRom1(RomImage image) {
    setChip(WaveRomChip::WaveRom1_32Mbit, std::move(image));
}

void Cs1xWaveRomSet::setWaveRom2(RomImage image) {
    setChip(WaveRomChip::WaveRom2_4Mbit, std::move(image));
}

void Cs1xWaveRomSet::setChip(WaveRomChip chip, RomImage image) {
    const auto& chipSpec = spec(chip);
    if (image.size() != chipSpec.capacityBytes) {
        throw std::invalid_argument(
            std::string(chipSpec.boardReferenceDesignator) + " (" +
            std::string(chipSpec.logicalName) + ") has invalid size: expected " +
            std::to_string(chipSpec.capacityBytes) + " bytes, got " +
            std::to_string(image.size()));
    }

    // Validate before replacement so a rejected image never destroys a
    // previously loaded chip image.
    switch (chip) {
    case WaveRomChip::WaveRom1_32Mbit:
        waveRom1_ = std::move(image);
        break;
    case WaveRomChip::WaveRom2_4Mbit:
        waveRom2_ = std::move(image);
        break;
    }
}

void Cs1xWaveRomSet::clear() noexcept {
    waveRom1_.reset();
    waveRom2_.reset();
}

bool Cs1xWaveRomSet::readByte(WaveRomChip chip, std::uint32_t address,
                              std::uint8_t& value) const noexcept {
    const std::optional<RomImage>* image = nullptr;
    std::size_t capacity = 0;

    switch (chip) {
    case WaveRomChip::WaveRom1_32Mbit:
        image = &waveRom1_;
        capacity = waveRom1Bytes;
        break;
    case WaveRomChip::WaveRom2_4Mbit:
        image = &waveRom2_;
        capacity = waveRom2Bytes;
        break;
    default:
        return false;
    }

    if (!image->has_value() || static_cast<std::size_t>(address) >= capacity)
        return false;

    value = image->value().bytes()[address];
    return true;
}

WaveRomChipAudit Cs1xWaveRomSet::audit(WaveRomChip chip) const {
    const auto& chipSpec = spec(chip);
    const auto& image = imageFor(chip, waveRom1_, waveRom2_);
    WaveRomChipAudit result;
    result.spec = chipSpec;
    result.loaded = image.has_value();
    if (result.loaded) {
        result.actualBytes = image->size();
        const auto digest = image->digest();
        result.crc32 = digest.crc32;
        result.sha256 = digest.sha256Hex();
    }
    return result;
}

std::array<WaveRomChipAudit, 2> Cs1xWaveRomSet::auditAll() const {
    return {{
        audit(WaveRomChip::WaveRom1_32Mbit),
        audit(WaveRomChip::WaveRom2_4Mbit)
    }};
}

} // namespace cs1x
