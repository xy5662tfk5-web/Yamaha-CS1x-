#include "cs1x/multi.hpp"
#include "cs1x/performance.hpp"

#include <algorithm>

namespace cs1x {
namespace {

constexpr std::uint8_t kXgModelId = 0x4c;
constexpr std::uint8_t kMultiPartAddressHigh = 0x08;
constexpr std::uint8_t kDetuneOffset = 0x09;
constexpr std::uint8_t kDetuneSecondByte = 0x0a;
constexpr std::uint8_t kLastMultiPartOffset = 0x28;
constexpr std::uint8_t kLastExtendedOffset = 0x6e;

bool validParameterOffset(std::uint8_t offset) noexcept {
    return offset <= kLastMultiPartOffset ||
           (offset >= MultiPartState::extendedOffset && offset <= kLastExtendedOffset);
}

bool validValue(std::uint8_t offset, std::uint8_t value) noexcept {
    if (value > 0x7f)
        return false;

    if (offset >= MultiPartState::extendedOffset) {
        switch (offset) {
        case 0x30: case 0x31: case 0x32: case 0x33: case 0x34:
        case 0x35: case 0x36: case 0x37: case 0x38: case 0x39:
        case 0x3a: case 0x3b: case 0x3c: case 0x3d: case 0x3e:
        case 0x3f: case 0x40:
        case 0x67:
            return value <= 0x01; // Receive switches / Portamento switch
        case 0x4d: case 0x53: case 0x5a: case 0x61:
            return value >= 0x28 && value <= 0x58; // Pitch controls: -24..+24
        case 0x59: case 0x60:
            return value <= 0x5f; // AC1/AC2 controller number
        case 0x6d: case 0x6e:
            return value >= 0x01; // Velocity limit: 1..127
        default:
            return true;
        }
    }

    switch (offset) {
    case 0x00: return value <= 0x20;                  // Element Reserve: 0..32
    case 0x04: return value <= 0x10 || value == 0x7f; // Receive channel or Omni/off
    case 0x05: return value <= 0x01;                  // Mono/Poly
    case 0x06: return value <= 0x02;                  // Same-note Key-On assignment
    case 0x07: return value <= 0x03;                  // Normal / Drum Thru / Drum 1 / Drum 2
    case 0x08: return value >= 0x28 && value <= 0x58; // Note Shift: -24..+24
    case 0x1d: return value >= 0x28 && value <= 0x58; // MW Pitch Control
    case 0x23: return value >= 0x28 && value <= 0x58; // Bend Pitch Control
    default: return true;
    }
}

bool receivesOnMidiChannel(const MultiPartState& part,
                           std::uint8_t midiChannel) noexcept {
    const auto receiveChannel = part.receiveChannelRaw();
    return receiveChannel != 0x7f &&
           (receiveChannel == 0x10 || receiveChannel == midiChannel);
}

} // namespace

std::string_view xgEffectTypeName(
    XgEffectSlot slot, std::uint8_t msb, std::uint8_t lsb) noexcept {
    if (slot == XgEffectSlot::Reverb) {
        if (msb == 0x00 && lsb == 0x00) return "No Effect";
        if (msb == 0x01 && lsb == 0x00) return "Hall1";
        if (msb == 0x01 && lsb == 0x01) return "Hall2";
        if (msb == 0x02 && lsb == 0x00) return "Room1";
        if (msb == 0x02 && lsb == 0x01) return "Room2";
        if (msb == 0x02 && lsb == 0x02) return "Room3";
        if (msb == 0x03 && lsb == 0x00) return "Stage1";
        if (msb == 0x03 && lsb == 0x01) return "Stage2";
        if (msb == 0x04 && lsb == 0x00) return "Plate";
        if (msb == 0x10 && lsb == 0x00) return "White Room";
        if (msb == 0x11 && lsb == 0x00) return "Tunnel";
        if (msb == 0x13 && lsb == 0x00) return "Basement";
        // The CS1x Type List explicitly prints No Effect in every other
        // Reverb row at LSB 00; non-zero LSBs remain unnamed unless listed.
        return lsb == 0x00 ? "No Effect" : std::string_view{};
    }

    if (slot == XgEffectSlot::Chorus) {
        if (msb == 0x00 && lsb == 0x00) return "No Effect";
        if (msb == 0x41) {
            if (lsb == 0x00) return "Chorus1";
            if (lsb == 0x01) return "Chorus2";
            if (lsb == 0x02) return "Chorus3";
            if (lsb == 0x08) return "Chorus4";
        }
        if (msb == 0x42) {
            if (lsb == 0x00) return "Celeste1";
            if (lsb == 0x01) return "Celeste2";
            if (lsb == 0x02) return "Celeste3";
            if (lsb == 0x08) return "Celeste";
        }
        if (msb == 0x43) {
            if (lsb == 0x00) return "Flanger1";
            if (lsb == 0x01) return "Flanger2";
            if (lsb == 0x08) return "Flanger3";
        }
        // Undefined/empty cells in the official Type List are No Effect only
        // for the default LSB column; unsupported LSB combinations stay unnamed.
        if (lsb == 0x00) return "No Effect";
        return {};
    }

    if (slot != XgEffectSlot::Variation)
        return {};
    if (msb == 0x00 && lsb == 0x00) return "No Effect";
    if (msb == 0x01 && lsb == 0x00) return "Reverb Hall1";
    if (msb == 0x01 && lsb == 0x01) return "Reverb Hall2";
    if (msb == 0x02 && lsb == 0x00) return "Reverb Room1";
    if (msb == 0x02 && lsb == 0x01) return "Reverb Room2";
    if (msb == 0x02 && lsb == 0x02) return "Reverb Room3";
    if (msb == 0x03 && lsb == 0x00) return "Reverb Stage1";
    if (msb == 0x03 && lsb == 0x01) return "Reverb Stage2";
    if (msb == 0x04 && lsb == 0x00) return "Reverb Plate";
    if (msb == 0x05 && lsb == 0x00) return "Delay L,C,R";
    if (msb == 0x06 && lsb == 0x00) return "Delay L,R";
    if (msb == 0x07 && lsb == 0x00) return "Echo";
    if (msb == 0x08 && lsb == 0x00) return "Cross Delay";
    if (msb == 0x09 && lsb == 0x00) return "Early Ref1";
    if (msb == 0x09 && lsb == 0x01) return "Early Ref2";
    if (msb == 0x0a && lsb == 0x00) return "Gate Reverb";
    if (msb == 0x0b && lsb == 0x00) return "Reverse Gate";
    if (msb >= 0x0c && msb <= 0x13 && lsb == 0x00)
        return "No Effect (system) / THRU (insertion)";
    if (msb == 0x14) {
        if (lsb == 0x00) return "Reverb Karaoke1";
        if (lsb == 0x01) return "Reverb Karaoke2";
        if (lsb == 0x02) return "Reverb Karaoke3";
    }
    if (msb >= 0x15 && msb <= 0x3f && lsb == 0x00)
        return "No Effect (system) / THRU (insertion)";
    if (msb == 0x40 && lsb == 0x00) return "THRU";
    if (msb == 0x41) {
        if (lsb == 0x00) return "Chorus1";
        if (lsb == 0x01) return "Chorus2";
        if (lsb == 0x02) return "Chorus3";
        if (lsb == 0x08) return "Chorus4";
    }
    if (msb == 0x42) {
        if (lsb == 0x00) return "Celeste1";
        if (lsb == 0x01) return "Celeste2";
        if (lsb == 0x02) return "Celeste3";
        if (lsb == 0x08) return "Celeste4";
    }
    if (msb == 0x43) {
        if (lsb == 0x00) return "Flanger1";
        if (lsb == 0x01) return "Flanger2";
        if (lsb == 0x08) return "Flanger3";
    }
    if (msb == 0x44 && lsb == 0x00) return "Symphonic";
    if (msb == 0x45 && lsb == 0x00) return "Rotary Speaker";
    if (msb == 0x46 && lsb == 0x00) return "Tremolo";
    if (msb == 0x47 && lsb == 0x00) return "Auto Pan";
    if (msb == 0x48) {
        if (lsb == 0x00) return "Phaser1";
        if (lsb == 0x08) return "Phaser2";
    }
    if (msb == 0x49 && lsb == 0x00) return "Distortion";
    if (msb == 0x4a && lsb == 0x00) return "Overdrive";
    if (msb == 0x4b && lsb == 0x00) return "Guitar Amp Simulator";
    if (msb == 0x4c && lsb == 0x00) return "3 Band EQ";
    if (msb == 0x4d && lsb == 0x00) return "2 Band EQ";
    if (msb == 0x4e && lsb == 0x00) return "Auto Wah";
    if (msb >= 0x4f && msb <= 0x7f && lsb == 0x00)
        return "THRU";
    return {};
}

std::string_view XgEffect1State::typeName(XgEffectSlot slot) const noexcept {
    std::uint8_t offset = 0;
    switch (slot) {
    case XgEffectSlot::Reverb: offset = 0x00; break;
    case XgEffectSlot::Chorus: offset = 0x20; break;
    case XgEffectSlot::Variation: offset = 0x40; break;
    default: return {};
    }
    if (!hasValue(offset) || !hasValue(static_cast<std::uint8_t>(offset + 1)))
        return {};
    return xgEffectTypeName(slot, value(offset),
                            value(static_cast<std::uint8_t>(offset + 1)));
}

std::uint8_t XgEffect1State::parameterSizeAt(std::uint8_t offset) noexcept {
    // XG EFFECT1 parameter groups from the CS1x Data List, Table 1-4.
    if (offset == 0x00 || offset == 0x20 || offset == 0x40)
        return 2; // Reverb / Chorus / Variation type MSB+LSB
    if ((offset >= 0x02 && offset <= 0x0d) ||
        (offset >= 0x10 && offset <= 0x15) ||
        (offset >= 0x22 && offset <= 0x2e) ||
        (offset >= 0x30 && offset <= 0x35) ||
        (offset >= 0x56 && offset <= 0x60) ||
        (offset >= 0x70 && offset <= 0x75))
        return 1;
    if (offset >= 0x42 && offset <= 0x54 && (offset & 1U) == 0)
        return 2; // Variation's ten MSB/LSB parameter pairs
    return 0; // Reserved gaps and second bytes of 2-byte parameters
}

bool XgEffect1State::validValueAt(
    std::uint8_t offset, std::uint8_t value) noexcept {
    if (value > 0x7f)
        return false;
    switch (offset) {
    case 0x0d: case 0x2d: case 0x57:
        return value >= 0x01; // Reverb / Chorus / Variation pan: 1..127
    case 0x5a:
        return value <= 0x01; // Variation connection: insertion / system
    case 0x5b:
        return value <= 0x1f || value == 0x7f; // Variation Part or off
    case 0x5c: case 0x5d: case 0x5e: case 0x5f: case 0x60:
        return value >= 0x01; // Variation controller depths: 1..127
    default:
        return true;
    }
}

void XgEffect1State::resetToDataListDefaults() noexcept {
    raw_.fill(0);
    present_.fill(false);

    const auto setKnown = [this](std::uint8_t offset, std::uint8_t value) {
        raw_[offset] = value;
        present_[offset] = true;
    };

    // Values explicitly printed in the CS1x Data List. Algorithm-dependent
    // parameter defaults remain absent until an effect dump/change supplies them.
    setKnown(0x00, 0x01); // Reverb HALL1
    setKnown(0x01, 0x00);
    setKnown(0x0c, 0x60); // Reverb Return
    setKnown(0x0d, 0x40); // Reverb Pan

    setKnown(0x20, 0x41); // Chorus1
    setKnown(0x21, 0x00);
    setKnown(0x2c, 0x60); // Chorus Return
    setKnown(0x2d, 0x40); // Chorus Pan
    setKnown(0x2e, 0x00); // Send Chorus To Reverb

    setKnown(0x40, 0x05); // Delay L,C,R
    setKnown(0x41, 0x00);
    setKnown(0x56, 0x60); // Variation Return
    setKnown(0x57, 0x40); // Variation Pan
    setKnown(0x58, 0x00); // Send Variation To Reverb
    setKnown(0x59, 0x00); // Send Variation To Chorus
    setKnown(0x5a, 0x00); // Variation insertion connection
    setKnown(0x5b, 0x7f); // Variation Part off
    for (std::uint8_t offset = 0x5c; offset <= 0x60; ++offset)
        setKnown(offset, 0x40); // Variation controller depths
}

MultiPartUpdateResult XgEffect1State::applyParameterChange(
    std::uint8_t offset, const std::uint8_t* data,
    std::size_t dataSize) noexcept {
    if (data == nullptr || dataSize == 0 || dataSize > rawSize ||
        static_cast<std::size_t>(offset) + dataSize > rawSize)
        return {MultiPartUpdateStatus::InvalidLength, 0xff, offset, 0};

    // Validate all parameter boundaries and values before mutating state.
    std::size_t cursor = 0;
    while (cursor < dataSize) {
        const auto currentOffset = static_cast<std::uint8_t>(
            static_cast<std::size_t>(offset) + cursor);
        const auto parameterSize = parameterSizeAt(currentOffset);
        if (parameterSize == 0)
            return {MultiPartUpdateStatus::InvalidParameter, 0xff, currentOffset, 0};
        if (cursor + parameterSize > dataSize)
            return {MultiPartUpdateStatus::InvalidLength, 0xff, currentOffset, 0};
        for (std::size_t byte = 0; byte < parameterSize; ++byte) {
            const auto valueOffset = static_cast<std::uint8_t>(currentOffset + byte);
            if (!validValueAt(valueOffset, data[cursor + byte]))
                return {MultiPartUpdateStatus::InvalidValue, 0xff, valueOffset, 0};
        }
        cursor += parameterSize;
    }

    cursor = 0;
    while (cursor < dataSize) {
        const auto currentOffset = static_cast<std::uint8_t>(
            static_cast<std::size_t>(offset) + cursor);
        const auto parameterSize = parameterSizeAt(currentOffset);
        for (std::size_t byte = 0; byte < parameterSize; ++byte) {
            const auto valueOffset = static_cast<std::uint8_t>(currentOffset + byte);
            raw_[valueOffset] = data[cursor + byte];
            present_[valueOffset] = true;
        }
        cursor += parameterSize;
    }

    return {MultiPartUpdateStatus::Applied, 0xff, offset,
            static_cast<std::uint8_t>(dataSize)};
}

void XgDrumSetupState::resetAll() noexcept {
    for (auto& setup : setups_)
        for (auto& note : setup)
            note = NoteRecord{};
}

bool XgDrumSetupState::resetSetup(std::uint8_t setupIndex) noexcept {
    if (setupIndex >= setupCount)
        return false;
    for (auto& note : setups_[setupIndex])
        note = NoteRecord{};
    return true;
}

bool XgDrumSetupState::validValueAt(
    std::uint8_t parameterOffset, std::uint8_t value) noexcept {
    if (value > 0x7f || parameterOffset >= parameterCount)
        return false;
    switch (parameterOffset) {
    case 0x08: case 0x09: case 0x0a:
        return value <= 0x01; // Key Assign, Receive Note Off/On
    default:
        return true;
    }
}

MultiPartUpdateResult XgDrumSetupState::applyParameterChange(
    std::uint8_t setupIndex, std::uint8_t noteNumber,
    std::uint8_t parameterOffset, const std::uint8_t* data,
    std::size_t dataSize) noexcept {
    if (setupIndex >= setupCount)
        return {MultiPartUpdateStatus::InvalidValue, setupIndex,
                parameterOffset, 0};
    if (noteNumber < minNoteNumber || noteNumber > maxNoteNumber)
        return {MultiPartUpdateStatus::InvalidValue, setupIndex,
                noteNumber, 0};
    if (data == nullptr || dataSize == 0 ||
        dataSize > parameterCount ||
        static_cast<std::size_t>(parameterOffset) + dataSize > parameterCount)
        return {MultiPartUpdateStatus::InvalidLength, setupIndex,
                parameterOffset, 0};

    for (std::size_t i = 0; i < dataSize; ++i) {
        const auto offset = static_cast<std::uint8_t>(
            static_cast<std::size_t>(parameterOffset) + i);
        if (!validValueAt(offset, data[i]))
            return {MultiPartUpdateStatus::InvalidValue, setupIndex, offset, 0};
    }

    auto& record = setups_[setupIndex][noteNumber];
    for (std::size_t i = 0; i < dataSize; ++i) {
        const auto offset = static_cast<std::uint8_t>(
            static_cast<std::size_t>(parameterOffset) + i);
        record.raw[offset] = data[i];
        record.present[offset] = true;
    }
    return {MultiPartUpdateStatus::Applied, setupIndex, parameterOffset,
            static_cast<std::uint8_t>(dataSize)};
}

MultiPartUpdateResult XgDrumSetupState::replaceFromBulkData(
    std::uint8_t setupIndex, std::uint8_t noteNumber,
    const std::uint8_t* data, std::size_t dataSize) noexcept {
    if (data == nullptr || dataSize != parameterCount)
        return {MultiPartUpdateStatus::InvalidLength, setupIndex,
                noteNumber, 0};
    return applyParameterChange(setupIndex, noteNumber, 0x00,
                                data, dataSize);
}

bool XgDrumSetupState::hasValue(
    std::uint8_t setupIndex, std::uint8_t noteNumber,
    std::uint8_t parameterOffset) const noexcept {
    return setupIndex < setupCount &&
           noteNumber >= minNoteNumber && noteNumber <= maxNoteNumber &&
           parameterOffset < parameterCount &&
           setups_[setupIndex][noteNumber].present[parameterOffset];
}

std::uint8_t XgDrumSetupState::value(
    std::uint8_t setupIndex, std::uint8_t noteNumber,
    std::uint8_t parameterOffset) const noexcept {
    return hasValue(setupIndex, noteNumber, parameterOffset)
        ? setups_[setupIndex][noteNumber].raw[parameterOffset] : 0;
}

const std::array<std::uint8_t, XgDrumSetupState::parameterCount>*
XgDrumSetupState::noteData(
    std::uint8_t setupIndex, std::uint8_t noteNumber) const noexcept {
    if (setupIndex >= setupCount || noteNumber < minNoteNumber ||
        noteNumber > maxNoteNumber)
        return nullptr;
    return &setups_[setupIndex][noteNumber].raw;
}

MultiPartState::MultiPartState() noexcept {
    resetToDataListDefaults(0);
}

void MultiPartState::resetToDataListDefaults(std::uint8_t partIndex) noexcept {
    raw_.fill(0);
    extendedRaw_.fill(0);
    liveControllers_ = MultiPartLiveControllerState{};

    raw_[0x00] = (partIndex == 9) ? 0x00 : 0x02; // Element Reserve
    raw_[0x01] = (partIndex == 9) ? 0x7f : 0x00; // Bank MSB; Part 10 is drum part
    raw_[0x02] = 0x00;                           // Bank LSB
    raw_[0x03] = 0x00;                           // Program 1 (raw PC 0)
    raw_[0x04] = partIndex;                      // Receive channel defaults to part
    raw_[0x05] = 0x01;                           // Poly
    raw_[0x06] = 0x00;                           // Same-note assignment: single
    raw_[0x07] = (partIndex == 9) ? 0x01 : 0x00; // Part 10 default: Drum Thru
    raw_[0x08] = 0x40;                           // Note Shift 0
    raw_[0x09] = 0x08;                           // Detune raw MSB
    raw_[0x0a] = 0x00;                           // Detune raw LSB
    raw_[0x0b] = 0x64;                           // Volume 100
    raw_[0x0c] = 0x40;                           // Velocity Sense Depth
    raw_[0x0d] = 0x40;                           // Velocity Sense Offset
    raw_[0x0e] = 0x40;                           // Pan center
    raw_[0x0f] = 0x00;                           // Note Limit Low
    raw_[0x10] = 0x7f;                           // Note Limit High
    raw_[0x11] = 0x7f;                           // Dry Level
    raw_[0x12] = 0x00;                           // Chorus Send
    raw_[0x13] = 0x28;                           // Reverb Send
    raw_[0x14] = 0x00;                           // Variation Send
    raw_[0x15] = 0x40;                           // Vibrato Rate
    raw_[0x16] = 0x40;                           // Vibrato Depth
    raw_[0x17] = 0x40;                           // Vibrato Delay
    raw_[0x18] = 0x40;                           // Filter Cutoff
    raw_[0x19] = 0x40;                           // Filter Resonance
    raw_[0x1a] = 0x40;                           // EG Attack
    raw_[0x1b] = 0x40;                           // EG Decay
    raw_[0x1c] = 0x40;                           // EG Release
    raw_[0x1d] = 0x40;                           // MW Pitch
    raw_[0x1e] = 0x40;                           // MW Filter
    raw_[0x1f] = 0x40;                           // MW Amp
    raw_[0x20] = 0x0a;                           // MW LFO Pitch Depth
    raw_[0x21] = 0x00;                           // MW LFO Filter Depth
    raw_[0x22] = 0x00;                           // MW LFO Amp Depth
    raw_[0x23] = 0x42;                           // Bend Pitch: +2 semitones
    raw_[0x24] = 0x40;                           // Bend Filter
    raw_[0x25] = 0x40;                           // Bend Amp
    raw_[0x26] = 0x00;                           // Bend LFO Pitch Depth
    raw_[0x27] = 0x00;                           // Bend LFO Filter Depth
    raw_[0x28] = 0x00;                           // Bend LFO Amp Depth

    // XG Multi Part MIDI Data Table 1-6 (address offsets 30..6E).
    // Each part receives all standard MIDI messages by default in XG mode.
    for (std::size_t i = 0; i <= 0x10; ++i)
        extendedRaw_[i] = 0x01;                  // Receive switches 30..40
    extendedRaw_[0x37 - 0x30] = 0x01;            // Receive NRPN: XG default
    for (std::size_t i = 0x41 - 0x30; i <= 0x4c - 0x30; ++i)
        extendedRaw_[i] = 0x40;                  // Scale tuning: equal temperament
    extendedRaw_[0x4d - 0x30] = 0x40;
    extendedRaw_[0x4e - 0x30] = 0x40;
    extendedRaw_[0x4f - 0x30] = 0x40;
    extendedRaw_[0x53 - 0x30] = 0x40;
    extendedRaw_[0x54 - 0x30] = 0x40;
    extendedRaw_[0x55 - 0x30] = 0x40;
    extendedRaw_[0x59 - 0x30] = 0x10;            // AC1 controller number
    extendedRaw_[0x5a - 0x30] = 0x40;
    extendedRaw_[0x5b - 0x30] = 0x40;
    extendedRaw_[0x5c - 0x30] = 0x40;
    extendedRaw_[0x60 - 0x30] = 0x11;            // AC2 controller number
    extendedRaw_[0x61 - 0x30] = 0x40;
    extendedRaw_[0x62 - 0x30] = 0x40;
    extendedRaw_[0x63 - 0x30] = 0x7f;            // AC2 Amp Control
    extendedRaw_[0x67 - 0x30] = 0x00;            // Portamento off
    extendedRaw_[0x68 - 0x30] = 0x00;            // Portamento time
    for (std::size_t i = 0x69 - 0x30; i <= 0x6c - 0x30; ++i)
        extendedRaw_[i] = 0x40;                  // Pitch EG neutral
    extendedRaw_[0x6d - 0x30] = 0x01;            // Velocity Limit Low
    extendedRaw_[0x6e - 0x30] = 0x7f;            // Velocity Limit High
}

void MultiPartState::setLiveController(
    std::uint8_t controller, std::uint8_t value) noexcept {
    switch (controller) {
    case 1: liveControllers_.modulation = value; break;
    case 16: liveControllers_.footController = value; break;
    case 5:
        liveControllers_.portamentoTime = value;
        liveControllers_.portamentoTimeReceived = true;
        break;
    case 11: liveControllers_.expression = value; break;
    case 64: liveControllers_.hold1 = value; break;
    case 65:
        liveControllers_.portamento = value;
        liveControllers_.portamentoSwitchReceived = true;
        break;
    case 66: liveControllers_.sostenuto = value; break;
    case 67: liveControllers_.softPedal = value; break;
    case 84: liveControllers_.portamentoSourceNote = value; break;
    default: break;
    }
}

MultiPartUpdateResult MultiPartState::applyParameterChange(
    std::uint8_t offset, const std::uint8_t* data, std::size_t dataSize) noexcept {
    if (!validParameterOffset(offset) || offset == kDetuneSecondByte)
        return {MultiPartUpdateStatus::InvalidParameter, 0xff, offset, 0};
    if (data == nullptr)
        return {MultiPartUpdateStatus::InvalidLength, 0xff, offset, 0};

    const std::size_t expectedSize = (offset == kDetuneOffset) ? 2U : 1U;
    if (dataSize != expectedSize)
        return {MultiPartUpdateStatus::InvalidLength, 0xff, offset, 0};

    for (std::size_t i = 0; i < dataSize; ++i) {
        const auto parameterOffset = static_cast<std::uint8_t>(offset + i);
        if (!validParameterOffset(parameterOffset) ||
            !validValue(parameterOffset, data[i]))
            return {MultiPartUpdateStatus::InvalidValue, 0xff, offset, 0};
    }

    if (offset < MultiPartState::extendedOffset) {
        std::copy(data, data + dataSize, raw_.begin() + offset);
    } else {
        const auto extendedIndex = static_cast<std::size_t>(
            offset - MultiPartState::extendedOffset);
        std::copy(data, data + dataSize, extendedRaw_.begin() + extendedIndex);
    }
    return {MultiPartUpdateStatus::Applied, 0xff, offset,
            static_cast<std::uint8_t>(dataSize)};
}

MultiPartUpdateResult MultiPartState::replaceFromBulkData(
    const std::uint8_t* data, std::size_t dataSize) noexcept {
    if (data == nullptr || dataSize != rawSize)
        return {MultiPartUpdateStatus::InvalidLength, 0xff, 0x00, 0};
    for (std::size_t i = 0; i < rawSize; ++i) {
        if (!validValue(static_cast<std::uint8_t>(i), data[i]))
            return {MultiPartUpdateStatus::InvalidValue, 0xff,
                    static_cast<std::uint8_t>(i), 0};
    }
    std::copy(data, data + rawSize, raw_.begin());
    return {MultiPartUpdateStatus::Applied, 0xff, 0x00,
            static_cast<std::uint8_t>(rawSize)};
}

MultiPartUpdateResult MultiPartState::replaceExtendedFromBulkData(
    const std::uint8_t* data, std::size_t dataSize) noexcept {
    if (data == nullptr || dataSize != extendedRawSize)
        return {MultiPartUpdateStatus::InvalidLength, 0xff,
                extendedOffset, 0};
    for (std::size_t i = 0; i < extendedRawSize; ++i) {
        const auto offset = static_cast<std::uint8_t>(extendedOffset + i);
        if (!validValue(offset, data[i]))
            return {MultiPartUpdateStatus::InvalidValue, 0xff, offset, 0};
    }
    std::copy(data, data + extendedRawSize, extendedRaw_.begin());
    return {MultiPartUpdateStatus::Applied, 0xff, extendedOffset,
            static_cast<std::uint8_t>(extendedRawSize)};
}


bool MultiPartState::centeredOffset(std::uint8_t offset, int& value) const noexcept {
    switch (offset) {
    case 0x08: case 0x15: case 0x16: case 0x17:
    case 0x18: case 0x19: case 0x1a: case 0x1b: case 0x1c:
    case 0x1d: case 0x1e: case 0x1f:
    case 0x23: case 0x24: case 0x25:
        value = static_cast<int>(raw_[offset]) - 0x40;
        return true;
    default:
        break;
    }

    if (offset >= extendedOffset && offset <= kLastExtendedOffset) {
        switch (offset) {
        case 0x41: case 0x42: case 0x43: case 0x44: case 0x45: case 0x46:
        case 0x47: case 0x48: case 0x49: case 0x4a: case 0x4b: case 0x4c:
        case 0x4d: case 0x4e: case 0x4f:
        case 0x53: case 0x54: case 0x55:
        case 0x5a: case 0x5b: case 0x5c:
        case 0x61: case 0x62: case 0x63:
        case 0x69: case 0x6a: case 0x6b: case 0x6c:
            value = static_cast<int>(extendedRaw_[offset - extendedOffset]) - 0x40;
            return true;
        default:
            return false;
        }
    }
    return false;
}

std::uint8_t MultiPartState::applyVelocitySensitivity(
    std::uint8_t receivedVelocity) const noexcept {
    if (receivedVelocity == 0 || receivedVelocity > 127)
        return 0;

    const int depth = static_cast<int>(raw_[0x0c]);
    const int offset = static_cast<int>(raw_[0x0d]);

    // Yamaha XG's 1..127 velocity curve is linear in the depth parameter.
    // Offset shifts the curve by two output-velocity units per setting step.
    // Integer division is deliberately downward, matching the 7-bit datapath;
    // the result is clipped to the MIDI velocity domain.
    const int depthScaled =
        ((static_cast<int>(receivedVelocity) - 1) * depth) / 64;
    const int offsetShift = 2 * (offset - 64);
    const int output = 1 + depthScaled + offsetShift;
    return static_cast<std::uint8_t>(std::clamp(output, 1, 127));
}

MultiModeState::MultiModeState() noexcept {
    resetToDataListDefaults();
}

void MultiModeState::resetToDataListDefaults() noexcept {
    effect1_.resetToDataListDefaults();
    drumSetups_.resetAll();
    for (std::size_t i = 0; i < parts_.size(); ++i)
        parts_[i].resetToDataListDefaults(static_cast<std::uint8_t>(i));
}

MultiPartUpdateResult MultiModeState::applyXgParameterChange(
    const SysExMessage& message) noexcept {
    const auto& bytes = message.bytes;
    if (bytes.size() < 9 || bytes.front() != 0xf0 || bytes.back() != 0xf7 ||
        bytes[1] != 0x43 || bytes[3] != kXgModelId ||
        (bytes[2] & 0xf0) != 0x10)
        return {MultiPartUpdateStatus::NotXgParameterChange, 0xff, 0xff, 0};

    // XG System On and All Parameter Reset restore the published Multi,
    // Effect1 and drum-setup defaults. Drum note base values are left unknown
    // until supplied by the selected XG Drum Voice map or explicit SysEx.
    if (bytes[4] == 0x00 && bytes[5] == 0x00 &&
        (bytes[6] == 0x7e || bytes[6] == 0x7f)) {
        if (bytes.size() != 9 || bytes[7] != 0x00)
            return {MultiPartUpdateStatus::InvalidLength, 0xff, bytes[6], 0};
        resetToDataListDefaults();
        return {MultiPartUpdateStatus::Applied, 0xff, bytes[6], 1};
    }

    // XG Drum Setup Reset: address 00 00 7D, data is zero-based setup 0 or 1.
    if (bytes[4] == 0x00 && bytes[5] == 0x00 && bytes[6] == 0x7d) {
        if (bytes.size() != 9)
            return {MultiPartUpdateStatus::InvalidLength, 0xff, 0x7d, 0};
        if (!drumSetups_.resetSetup(bytes[7]))
            return {MultiPartUpdateStatus::InvalidValue, bytes[7], 0x7d, 0};
        return {MultiPartUpdateStatus::Applied, bytes[7], 0x7d, 1};
    }

        // XG Drum Setup records: 3n rr xx, where n is setup number - 1,
    // rr is a MIDI note (00..5B), and xx selects one of 16 per-note fields.
    if (bytes[4] == 0x30 || bytes[4] == 0x31) {
        const auto setupIndex = static_cast<std::uint8_t>(bytes[4] - 0x30);
        const auto noteNumber = bytes[5];
        const auto parameterOffset = bytes[6];
        const std::size_t dataSize = bytes.size() - 8U;
        const auto updated = drumSetups_.applyParameterChange(
            setupIndex, noteNumber, parameterOffset,
            bytes.data() + 7, dataSize);
        return {updated.status, setupIndex, updated.parameterOffset,
                updated.bytesWritten};
    }

    // XG EFFECT1 is global at address 02 01 xx (Reverb, Chorus, Variation).
    if (bytes[4] == 0x02 && bytes[5] == 0x01) {
        const auto offset = bytes[6];
        const std::size_t dataSize = bytes.size() - 8U;
        const auto updated = effect1_.applyParameterChange(
            offset, bytes.data() + 7, dataSize);
        return {updated.status, 0xff, offset, updated.bytesWritten};
    }

    if (bytes[4] != kMultiPartAddressHigh)
        return {MultiPartUpdateStatus::UnsupportedAddress, 0xff, bytes[6], 0};

    const auto partIndex = bytes[5];
    if (partIndex >= partCount)
        return {MultiPartUpdateStatus::InvalidPart, partIndex, bytes[6], 0};

    const auto offset = bytes[6];
    const std::size_t dataSize = bytes.size() - 8U;
    if (offset == 0x00 && dataSize == 1) {
        std::size_t otherReserves = 0;
        for (std::size_t i = 0; i < partCount; ++i) {
            if (i != partIndex)
                otherReserves += parts_[i].elementReserve();
        }
        if (bytes[7] > 32U - std::min<std::size_t>(32U, otherReserves))
            return {MultiPartUpdateStatus::InvalidValue, partIndex, offset, 0};
    }
    const auto updated = parts_[partIndex].applyParameterChange(
        offset, bytes.data() + 7, dataSize);
    return {updated.status, partIndex, offset, updated.bytesWritten};
}

MultiPartUpdateResult MultiModeState::applyXgBulkDump(
    const SysExMessage& message) noexcept {
    const auto& bytes = message.bytes;
    if (bytes.size() < 11 || bytes.front() != 0xf0 || bytes.back() != 0xf7 ||
        bytes[1] != 0x43 || bytes[3] != kXgModelId ||
        (bytes[2] & 0xf0) != 0x00)
        return {MultiPartUpdateStatus::NotXgBulkDump, 0xff, 0xff, 0};

    const std::size_t dataSize =
        (static_cast<std::size_t>(bytes[4]) << 7) | bytes[5];

    // XG Drum Setup Bulk Dump transmits one complete 16-byte record per note.
    if (bytes[6] == 0x30 || bytes[6] == 0x31) {
        const auto setupIndex = static_cast<std::uint8_t>(bytes[6] - 0x30);
        const auto noteNumber = bytes[7];
        if (bytes[8] != 0x00)
            return {MultiPartUpdateStatus::UnsupportedAddress, setupIndex, bytes[8], 0};
        if (noteNumber > XgDrumSetupState::maxNoteNumber)
            return {MultiPartUpdateStatus::InvalidValue, setupIndex, noteNumber, 0};
        if (dataSize != XgDrumSetupState::parameterCount ||
            bytes.size() != dataSize + 11U)
            return {MultiPartUpdateStatus::InvalidLength, setupIndex, noteNumber, 0};

        for (std::size_t i = 4; i <= 9U + dataSize; ++i) {
            if (bytes[i] > 0x7f)
                return {MultiPartUpdateStatus::InvalidValue, setupIndex, noteNumber, 0};
        }
        std::uint32_t sum = 0;
        for (std::size_t i = 4; i <= 9U + dataSize; ++i)
            sum += bytes[i];
        if ((sum & 0x7fU) != 0)
            return {MultiPartUpdateStatus::InvalidChecksum, setupIndex, noteNumber, 0};

        const auto updated = drumSetups_.replaceFromBulkData(
            setupIndex, noteNumber, bytes.data() + 9, dataSize);
        return {updated.status, setupIndex, noteNumber, updated.bytesWritten};
    }

    // XG EFFECT1 Bulk Dump transmits the six published global blocks
    // independently; each block has its own address and exact byte count.
    if (bytes[6] == 0x02 && bytes[7] == 0x01) {
        std::size_t expectedSize = 0;
        switch (bytes[8]) {
        case 0x00: expectedSize = 0x0e; break; // Reverb Type + Params 1..10 + Return/Pan
        case 0x10: expectedSize = 0x06; break; // Reverb Params 11..16
        case 0x20: expectedSize = 0x0f; break; // Chorus Type + Params 1..10 + Return/Pan/Send
        case 0x30: expectedSize = 0x06; break; // Chorus Params 11..16
        case 0x40: expectedSize = 0x21; break; // Variation Type + 10 x 14-bit params + routing
        case 0x70: expectedSize = 0x06; break; // Optional Variation Params 11..16
        default:
            return {MultiPartUpdateStatus::UnsupportedAddress, 0xff, bytes[8], 0};
        }
        if (dataSize != expectedSize || bytes.size() != dataSize + 11U)
            return {MultiPartUpdateStatus::InvalidLength, 0xff, bytes[8], 0};

        for (std::size_t i = 4; i <= 9U + dataSize; ++i) {
            if (bytes[i] > 0x7f)
                return {MultiPartUpdateStatus::InvalidValue, 0xff, bytes[8], 0};
        }

        // XG checksum: Byte Count + Start Address + Data + Checksum == 0 mod 128.
        std::uint32_t sum = 0;
        for (std::size_t i = 4; i <= 9U + dataSize; ++i)
            sum += bytes[i];
        if ((sum & 0x7fU) != 0)
            return {MultiPartUpdateStatus::InvalidChecksum, 0xff, bytes[8], 0};

        const auto updated = effect1_.applyParameterChange(
            bytes[8], bytes.data() + 9, dataSize);
        return {updated.status, 0xff, bytes[8], updated.bytesWritten};
    }

    if (bytes[6] != kMultiPartAddressHigh ||
        (bytes[8] != 0x00 && bytes[8] != MultiPartState::extendedOffset))
        return {MultiPartUpdateStatus::UnsupportedAddress, 0xff, bytes[8], 0};

    const bool baseBlock = bytes[8] == 0x00 &&
                           dataSize == MultiPartState::rawSize;
    const bool extendedBlock = bytes[8] == MultiPartState::extendedOffset &&
                               dataSize == MultiPartState::extendedRawSize;
    if ((!baseBlock && !extendedBlock) || bytes.size() != dataSize + 11U)
        return {MultiPartUpdateStatus::InvalidLength, 0xff, bytes[8], 0};

    for (std::size_t i = 4; i <= 9U + dataSize; ++i) {
        if (bytes[i] > 0x7f)
            return {MultiPartUpdateStatus::InvalidValue, 0xff, bytes[8], 0};
    }

    const auto partIndex = bytes[7];
    if (partIndex >= partCount)
        return {MultiPartUpdateStatus::InvalidPart, partIndex, bytes[8], 0};

    // Yamaha XG checksum: Byte Count + Start Address + Data + Checksum == 0 mod 128.
    std::uint32_t sum = 0;
    for (std::size_t i = 4; i <= 9U + dataSize; ++i)
        sum += bytes[i];
    if ((sum & 0x7fU) != 0)
        return {MultiPartUpdateStatus::InvalidChecksum, partIndex, bytes[8], 0};

    if (baseBlock) {
        std::size_t otherReserves = 0;
        for (std::size_t i = 0; i < partCount; ++i) {
            if (i != partIndex)
                otherReserves += parts_[i].elementReserve();
        }
        if (bytes[9] > 32U - std::min<std::size_t>(32U, otherReserves))
            return {MultiPartUpdateStatus::InvalidValue, partIndex, 0x00, 0};
    }

    const auto updated = baseBlock
        ? parts_[partIndex].replaceFromBulkData(bytes.data() + 9, dataSize)
        : parts_[partIndex].replaceExtendedFromBulkData(bytes.data() + 9, dataSize);
    return {updated.status, partIndex, bytes[8], updated.bytesWritten};
}

MultiPartMidiUpdateResult MultiModeState::applyMidiControlChange(
    std::uint8_t midiChannel, std::uint8_t controller, std::uint8_t value) noexcept {
    MultiPartMidiUpdateResult result;
    result.midiChannel = midiChannel;
    result.controller = controller;
    result.value = value;

    if (midiChannel > 15) {
        result.status = MultiPartMidiUpdateStatus::InvalidMidiChannel;
        return result;
    }
    if (value > 127) {
        result.status = MultiPartMidiUpdateStatus::InvalidValue;
        return result;
    }

    // CS1x MIDI Data Format: Reset All Controllers is a channel-mode message.
    // It resets live controllers regardless of the ordinary Rcv Control Change
    // switch, but leaves Program/Bank, Volume, Pan, Effect Sends and Pitch Bend
    // Sensitivity untouched.
    if (controller == 121) {
        if (value != 0) {
            result.status = MultiPartMidiUpdateStatus::InvalidValue;
            return result;
        }

        for (auto& part : parts_) {
            if (!receivesOnMidiChannel(part, midiChannel))
                continue;

            const auto footController = part.liveControllers_.footController;
            const auto portamentoTime = part.liveControllers_.portamentoTime;
            const auto portamentoTimeReceived = part.liveControllers_.portamentoTimeReceived;
            const auto fineTune = part.liveControllers_.rpnFineTune14;
            const auto coarseTune = part.liveControllers_.rpnCoarseTuneSemitones;
            part.liveControllers_ = MultiPartLiveControllerState{};
            // The CS1x Data List's Multi Mode table explicitly says Foot
            // Controller and Portamento Time are NOT reset. Portamento Switch
            // turns off, and Portamento Control's source-key latch is cleared.
            part.liveControllers_.footController = footController;
            part.liveControllers_.portamentoTime = portamentoTime;
            part.liveControllers_.portamentoTimeReceived = portamentoTimeReceived;
            part.liveControllers_.rpnFineTune14 = fineTune;
            part.liveControllers_.rpnCoarseTuneSemitones = coarseTune;
            part.extendedRaw_[0x67 - MultiPartState::extendedOffset] = 0x00;
            ++result.updatedPartCount;
        }

        result.status = result.updatedPartCount != 0
            ? MultiPartMidiUpdateStatus::Applied
            : MultiPartMidiUpdateStatus::NoMatchingParts;
        return result;
    }

    // CS1x Channel Mode Mono/Poly is mirrored by each matching Multi
    // Part's documented Mono/Poly Data List byte (offset 05). The Channel
    // Mode command also causes All Sounds Off; the sample-accurate renderer
    // performs that immediate envelope operation before/alongside this state
    // update. CS1x only accepts Mono Number 0..16 and Poly data 00.
    if (controller == 126 || controller == 127) {
        if ((controller == 126 && value > 16) ||
            (controller == 127 && value != 0)) {
            result.status = MultiPartMidiUpdateStatus::InvalidValue;
            return result;
        }
        const std::uint8_t monoPoly = controller == 126 ? 0x00 : 0x01;
        for (auto& part : parts_) {
            if (!receivesOnMidiChannel(part, midiChannel))
                continue;
            const auto updated = part.applyParameterChange(0x05, &monoPoly, 1);
            if (updated.applied())
                ++result.updatedPartCount;
        }
        result.status = result.updatedPartCount != 0
            ? MultiPartMidiUpdateStatus::Applied
            : MultiPartMidiUpdateStatus::NoMatchingParts;
        return result;
    }

    // XG RPN/NRPN message family. These are not ordinary assignable CCs:
    // each Part has separate Rcv RPN (offset 36) and Rcv NRPN (offset 37)
    // switches, and the selected parameter state is held per Part.
    const bool rpnSelector = controller == 100 || controller == 101;
    const bool nrpnSelector = controller == 98 || controller == 99;
    const bool dataEntry = controller == 6 || controller == 38;
    const bool dataStep = controller == 96 || controller == 97;
    if (rpnSelector || nrpnSelector || dataEntry || dataStep) {
        bool matchedChannel = false;
        bool matchedReceiveSwitch = false;
        bool anyReceiveSwitch = false;
        bool selectedParameterReceiveEnabled = false;
        bool unsupportedSelectedParameter = false;
        bool activeParameterSelection = false;

        for (auto& part : parts_) {
            if (!receivesOnMidiChannel(part, midiChannel))
                continue;
            matchedChannel = true;
            anyReceiveSwitch = anyReceiveSwitch ||
                part.receivesRpn() || part.receivesNrpn();

            if (rpnSelector) {
                if (!part.receivesRpn())
                    continue;
                matchedReceiveSwitch = true;
                if (controller == 101) {
                    part.liveControllers_.rpnMsb = value;
                } else {
                    part.liveControllers_.rpnLsb = value;
                }
                // Selecting RPN cancels the active NRPN selector. 7F/7F is
                // the documented null selection; it does not alter values.
                part.liveControllers_.nrpnMsb = 0x7f;
                part.liveControllers_.nrpnLsb = 0x7f;
                ++result.updatedPartCount;
                continue;
            }

            if (nrpnSelector) {
                if (!part.receivesNrpn())
                    continue;
                matchedReceiveSwitch = true;
                if (controller == 99) {
                    part.liveControllers_.nrpnMsb = value;
                } else {
                    part.liveControllers_.nrpnLsb = value;
                }
                // Selecting NRPN cancels the active RPN selector.
                part.liveControllers_.rpnMsb = 0x7f;
                part.liveControllers_.rpnLsb = 0x7f;
                ++result.updatedPartCount;
                continue;
            }

            const auto& live = part.liveControllers_;
            const bool selectedRpn =
                live.rpnMsb != 0x7f || live.rpnLsb != 0x7f;
            const bool selectedNrpn =
                live.nrpnMsb != 0x7f || live.nrpnLsb != 0x7f;
            activeParameterSelection =
                activeParameterSelection || selectedRpn || selectedNrpn;

            if (selectedRpn && part.receivesRpn()) {
                matchedReceiveSwitch = true;
                selectedParameterReceiveEnabled = true;
                if (live.rpnMsb == 0x00 && live.rpnLsb == 0x00) {
                    // Pitch Bend Sensitivity: 0..24 semitones -> Part
                    // Bend Pitch Control 40h..58h.
                    if (controller == 6) {
                        if (value > 24) {
                            result.status = MultiPartMidiUpdateStatus::InvalidValue;
                            return result;
                        }
                        const auto bendPitchControl =
                            static_cast<std::uint8_t>(0x40U + value);
                        const auto updated = part.applyParameterChange(
                            0x23, &bendPitchControl, 1);
                        if (updated.applied()) {
                            ++result.updatedPartCount;
                            result.pitchStateChanged = true;
                        }
                    } else if (controller == 38) {
                        // No Data Entry LSB is defined for Bend Sensitivity.
                        ++result.updatedPartCount;
                    } else {
                        const int current =
                            static_cast<int>(part.raw()[0x23]) - 0x40;
                        const int next = std::clamp(
                            current + (controller == 96 ? 1 : -1), 0, 24);
                        const auto bendPitchControl =
                            static_cast<std::uint8_t>(0x40 + next);
                        const auto updated = part.applyParameterChange(
                            0x23, &bendPitchControl, 1);
                        if (updated.applied()) {
                            ++result.updatedPartCount;
                            result.pitchStateChanged = true;
                        }
                    }
                } else if (live.rpnMsb == 0x00 && live.rpnLsb == 0x01) {
                    // Fine Tune is 14-bit MSB:LSB. Center 40:00 (0x2000);
                    // each integer step is exactly 100/8192 cent.
                    auto& fineTune = part.liveControllers_.rpnFineTune14;
                    if (controller == 6) {
                        fineTune = static_cast<std::uint16_t>(
                            (static_cast<std::uint16_t>(value) << 7U) |
                            (fineTune & 0x7fU));
                    } else if (controller == 38) {
                        fineTune = static_cast<std::uint16_t>(
                            (fineTune & 0x3f80U) | value);
                    } else {
                        const int next = std::clamp(
                            static_cast<int>(fineTune) +
                                (controller == 96 ? 1 : -1),
                            0, 0x3fff);
                        fineTune = static_cast<std::uint16_t>(next);
                    }
                    ++result.updatedPartCount;
                    result.pitchStateChanged = true;
                } else if (live.rpnMsb == 0x00 && live.rpnLsb == 0x02) {
                    // Coarse Tune is signed semitone data 28h..58h,
                    // centered at 40h. LSB is not defined.
                    auto& coarse = part.liveControllers_.rpnCoarseTuneSemitones;
                    if (controller == 6) {
                        if (value < 0x28 || value > 0x58) {
                            result.status = MultiPartMidiUpdateStatus::InvalidValue;
                            return result;
                        }
                        coarse = static_cast<std::int8_t>(
                            static_cast<int>(value) - 0x40);
                    } else if (controller == 38) {
                        ++result.updatedPartCount;
                        continue;
                    } else {
                        const int next = std::clamp(
                            static_cast<int>(coarse) +
                                (controller == 96 ? 1 : -1),
                            -24, 24);
                        coarse = static_cast<std::int8_t>(next);
                    }
                    ++result.updatedPartCount;
                    result.pitchStateChanged = true;
                } else {
                    unsupportedSelectedParameter = true;
                }
                continue;
            }

            if (selectedNrpn && part.receivesNrpn()) {
                matchedReceiveSwitch = true;
                selectedParameterReceiveEnabled = true;

                // The CS1x also defines note-addressed Drum NRPNs. Their
                // NRPN LSB is the MIDI note number, and the parameter belongs
                // to Drum1 (Part Mode 02 / Setup 0) or Drum2
                // (Part Mode 03 / Setup 1), not to the melodic Part record.
                if (live.nrpnMsb >= 0x14 && live.nrpnMsb <= 0x1f) {
                    std::uint8_t drumParameterOffset = 0xff;
                    switch (live.nrpnMsb) {
                    case 0x14: drumParameterOffset = 0x0b; break; // Filter Cutoff
                    case 0x15: drumParameterOffset = 0x0c; break; // Filter Resonance
                    case 0x16: drumParameterOffset = 0x0d; break; // EG Attack
                    case 0x17: drumParameterOffset = 0x0e; break; // EG Decay1 + Decay2
                    case 0x18: drumParameterOffset = 0x00; break; // Pitch Coarse
                    case 0x19: drumParameterOffset = 0x01; break; // Pitch Fine
                    case 0x1a: drumParameterOffset = 0x02; break; // Level
                    case 0x1c: drumParameterOffset = 0x04; break; // Pan
                    case 0x1d: drumParameterOffset = 0x05; break; // Reverb Send
                    case 0x1e: drumParameterOffset = 0x06; break; // Chorus Send
                    case 0x1f: drumParameterOffset = 0x07; break; // Variation Send
                    default: break; // 0x1b is not assigned by the CS1x table
                    }
                    if (drumParameterOffset == 0xff ||
                        (part.partModeRaw() != 0x02 &&
                         part.partModeRaw() != 0x03)) {
                        unsupportedSelectedParameter = true;
                        continue;
                    }

                    const auto drumNote = live.nrpnLsb;
                    if (drumNote < XgDrumSetupState::minNoteNumber ||
                        drumNote > XgDrumSetupState::maxNoteNumber) {
                        result.status = MultiPartMidiUpdateStatus::InvalidValue;
                        return result;
                    }
                    const auto setupIndex = static_cast<std::uint8_t>(
                        part.partModeRaw() - 0x02);

                    // These Drum NRPNs are single-byte Data List parameters;
                    // CC38 has no second byte. Do not manufacture a default
                    // for Increment/Decrement when that per-key byte is absent.
                    if (controller == 38) {
                        ++result.updatedPartCount;
                        continue;
                    }

                    std::uint8_t drumValue = value;
                    if (dataStep) {
                        if (!drumSetups_.hasValue(
                                setupIndex, drumNote, drumParameterOffset)) {
                            unsupportedSelectedParameter = true;
                            continue;
                        }
                        const int current = drumSetups_.value(
                            setupIndex, drumNote, drumParameterOffset);
                        const int next = std::clamp(
                            current + (controller == 96 ? 1 : -1), 0, 127);
                        drumValue = static_cast<std::uint8_t>(next);
                    } else if (controller != 6) {
                        unsupportedSelectedParameter = true;
                        continue;
                    }

                    if (live.nrpnMsb == 0x17) {
                        // The CS1x maps Drum EG Decay NRPN to both native
                        // per-key stages (Decay1 0E and Decay2 0F).
                        const std::array<std::uint8_t, 2> decayValues{{
                            drumValue, drumValue
                        }};
                        const auto updated = drumSetups_.applyParameterChange(
                            setupIndex, drumNote, 0x0e,
                            decayValues.data(), decayValues.size());
                        if (!updated.applied()) {
                            result.status = updated.status ==
                                MultiPartUpdateStatus::InvalidValue
                                ? MultiPartMidiUpdateStatus::InvalidValue
                                : MultiPartMidiUpdateStatus::UnsupportedController;
                            return result;
                        }
                    } else {
                        const auto updated = drumSetups_.applyParameterChange(
                            setupIndex, drumNote, drumParameterOffset,
                            &drumValue, 1);
                        if (!updated.applied()) {
                            result.status = updated.status ==
                                MultiPartUpdateStatus::InvalidValue
                                ? MultiPartMidiUpdateStatus::InvalidValue
                                : MultiPartMidiUpdateStatus::UnsupportedController;
                            return result;
                        }
                    }

                    ++result.updatedPartCount;
                    ++result.updatedDrumNoteCount;
                    if (live.nrpnMsb == 0x18 || live.nrpnMsb == 0x19)
                        result.pitchStateChanged = true;
                    if (live.nrpnMsb == 0x1a || live.nrpnMsb == 0x1c ||
                        live.nrpnMsb == 0x1d || live.nrpnMsb == 0x1e ||
                        live.nrpnMsb == 0x1f)
                        ++result.updatedDrumMixerNoteCount;
                    continue;
                }

                if (live.nrpnMsb != 0x01) {
                    unsupportedSelectedParameter = true;
                    continue;
                }
                std::uint8_t parameterOffset = 0xff;
                switch (live.nrpnLsb) {
                case 0x08: parameterOffset = 0x15; break; // Vibrato Rate
                case 0x09: parameterOffset = 0x16; break; // Vibrato Depth
                case 0x0a: parameterOffset = 0x17; break; // Vibrato Delay
                case 0x20: parameterOffset = 0x18; break; // Filter Cutoff
                case 0x21: parameterOffset = 0x19; break; // Filter Resonance
                case 0x63: parameterOffset = 0x1a; break; // EG Attack
                case 0x64: parameterOffset = 0x1b; break; // EG Decay
                case 0x66: parameterOffset = 0x1c; break; // EG Release
                default: break;
                }
                if (parameterOffset == 0xff) {
                    unsupportedSelectedParameter = true;
                    continue;
                }
                if (controller == 38) {
                    // The published CS1x NRPN entries use Data Entry MSB
                    // only; no LSB is defined for these parameters.
                    ++result.updatedPartCount;
                    continue;
                }
                if (controller != 6) {
                    unsupportedSelectedParameter = true;
                    continue;
                }
                const auto updated = part.applyParameterChange(
                    parameterOffset, &value, 1);
                if (updated.applied())
                    ++result.updatedPartCount;
                continue;
            }
        }

        if (result.updatedPartCount != 0) {
            result.status = MultiPartMidiUpdateStatus::Applied;
        } else if (activeParameterSelection &&
                   !selectedParameterReceiveEnabled) {
            result.status = MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch;
        } else if (unsupportedSelectedParameter) {
            result.status = MultiPartMidiUpdateStatus::UnsupportedController;
        } else if (matchedChannel && !activeParameterSelection &&
                   anyReceiveSwitch && (dataEntry || dataStep)) {
            result.status = MultiPartMidiUpdateStatus::IgnoredNoParameterSelected;
        } else {
            result.status = matchedChannel
                ? (matchedReceiveSwitch
                    ? MultiPartMidiUpdateStatus::UnsupportedController
                    : MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch)
                : MultiPartMidiUpdateStatus::NoMatchingParts;
        }
        return result;
    }

    std::uint8_t receiveSwitchOffset = 0xff;
    bool generalReceiveControlChangeOnly = false;
    switch (controller) {
    case 0: case 32: receiveSwitchOffset = 0x40; break; // Bank Select
    case 1: receiveSwitchOffset = 0x38; break;          // Modulation
    case 16: receiveSwitchOffset = 0x33; break;         // CS1x Foot Controller (general CC receive)
    case 5: case 65: case 84: receiveSwitchOffset = 0x3d; break; // Portamento
    case 7: receiveSwitchOffset = 0x39; break;          // Volume
    case 10: receiveSwitchOffset = 0x3a; break;         // Pan
    case 11: receiveSwitchOffset = 0x3b; break;         // Expression
    case 64: receiveSwitchOffset = 0x3c; break;         // Hold 1
    case 66: receiveSwitchOffset = 0x3e; break;         // Sostenuto
    case 67: receiveSwitchOffset = 0x3f; break;         // Soft pedal
    case 91: case 93: case 94:
        // CS1x documents no dedicated receive switches for effect-depth CCs;
        // the general Rcv Control Change switch gates them.
        generalReceiveControlChangeOnly = true;
        break;
    default:
        result.status = MultiPartMidiUpdateStatus::UnsupportedController;
        return result;
    }

    bool matchedChannel = false;
    bool matchedReceiveControlChange = false;
    bool ignoredByEffectMode = false;
    for (auto& part : parts_) {
        if (!receivesOnMidiChannel(part, midiChannel))
            continue;
        matchedChannel = true;

        // XG has a general Rcv Control Change switch and dedicated receive
        // switches for several controller families. Effect-depth CC91/93/94
        // are gated only by the general switch in the CS1x receive table.
        if (!part.receivesControlChange())
            continue;
        matchedReceiveControlChange = true;
        if (!generalReceiveControlChangeOnly &&
            part.extendedRaw()[receiveSwitchOffset - MultiPartState::extendedOffset] == 0)
            continue;

        if (controller == 94 && !effect1_.variationIsSystemEffect()) {
            ignoredByEffectMode = true;
            continue; // CC94 is ineffective while Variation is an Insertion effect.
        }

        MultiPartUpdateResult updated;
        switch (controller) {
        case 0: case 32: {
            const auto parameterOffset = static_cast<std::uint8_t>(
                controller == 0 ? 0x01 : 0x02);
            updated = part.applyParameterChange(parameterOffset, &value, 1);
            break;
        }
        case 1: case 11: case 16: case 64: case 66: case 67: case 84:
            part.setLiveController(controller, value);
            updated = {MultiPartUpdateStatus::Applied, 0xff, 0xff, 1};
            break;
        case 5:
            updated = part.applyParameterChange(0x68, &value, 1);
            if (updated.applied())
                part.setLiveController(controller, value);
            break;
        case 65: {
            const std::uint8_t enabled = value >= 64 ? 0x01 : 0x00;
            updated = part.applyParameterChange(0x67, &enabled, 1);
            if (updated.applied())
                part.setLiveController(controller, enabled);
            break;
        }
        case 7:
            updated = part.applyParameterChange(0x0b, &value, 1);
            break;
        case 10:
            updated = part.applyParameterChange(0x0e, &value, 1);
            break;
        case 91:
            updated = part.applyParameterChange(0x13, &value, 1); // Reverb Send
            break;
        case 93:
            updated = part.applyParameterChange(0x12, &value, 1); // Chorus Send
            break;
        case 94:
            updated = part.applyParameterChange(0x14, &value, 1); // Variation Send (System only)
            break;
        default:
            break;
        }
        if (updated.applied())
            ++result.updatedPartCount;
    }

    if (result.updatedPartCount != 0) {
        result.status = MultiPartMidiUpdateStatus::Applied;
    } else if (ignoredByEffectMode && matchedReceiveControlChange) {
        result.status = MultiPartMidiUpdateStatus::IgnoredByEffectMode;
    } else {
        result.status = matchedChannel
            ? MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch
            : MultiPartMidiUpdateStatus::NoMatchingParts;
    }
    return result;
}

namespace {
int roundedRatio(int value, int numerator, int denominator) noexcept {
    const int product = value * numerator;
    return product >= 0
        ? (product + denominator / 2) / denominator
        : (product - denominator / 2) / denominator;
}
} // namespace

std::int16_t MultiPartState::pitchModulationCentsForNote(
    std::uint8_t note) const noexcept {
    int cents = 0;
    if (receivesPitchBend()) {
        const int bendRangeSemitones = static_cast<int>(raw_[0x23]) - 0x40;
        const int bipolarBend = static_cast<int>(liveControllers_.pitchBend) - 8192;
        cents += roundedRatio(bendRangeSemitones * 100, bipolarBend, 8192);
    }
    if (receivesChannelAftertouch()) {
        const int pitchRangeSemitones =
            static_cast<int>(extendedRaw_[0x4d - extendedOffset]) - 0x40;
        cents += roundedRatio(pitchRangeSemitones * 100,
                              liveControllers_.channelAftertouch, 127);
    }
    if (receivesKeyAftertouch()) {
        const int pitchRangeSemitones =
            static_cast<int>(extendedRaw_[0x53 - extendedOffset]) - 0x40;
        cents += roundedRatio(pitchRangeSemitones * 100,
                              liveControllers_.keyAftertouch[note], 127);
    }
    return static_cast<std::int16_t>(std::clamp(cents, -7200, 7200));
}

MultiPartMidiUpdateResult MultiModeState::applyMidiPitchBend(
    std::uint8_t midiChannel, std::uint8_t lsb, std::uint8_t msb) noexcept {
    MultiPartMidiUpdateResult result;
    result.midiChannel = midiChannel;
    result.controller = 0xe0;
    result.value = msb;
    result.valueLsb = lsb;
    result.pitchBend = true;

    if (midiChannel > 15) {
        result.status = MultiPartMidiUpdateStatus::InvalidMidiChannel;
        return result;
    }
    if (lsb > 127 || msb > 127) {
        result.status = MultiPartMidiUpdateStatus::InvalidValue;
        return result;
    }
    result.value14 = static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(msb) << 7U) | lsb);

    bool matchedChannel = false;
    for (auto& part : parts_) {
        if (!receivesOnMidiChannel(part, midiChannel))
            continue;
        matchedChannel = true;
        if (!part.receivesPitchBend())
            continue;
        part.liveControllers_.pitchBend = result.value14;
        ++result.updatedPartCount;
    }

    result.status = result.updatedPartCount != 0
        ? MultiPartMidiUpdateStatus::Applied
        : (matchedChannel ? MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch
                          : MultiPartMidiUpdateStatus::NoMatchingParts);
    return result;
}

MultiPartMidiUpdateResult MultiModeState::applyMidiChannelAftertouch(
    std::uint8_t midiChannel, std::uint8_t pressure) noexcept {
    MultiPartMidiUpdateResult result;
    result.midiChannel = midiChannel;
    result.controller = 0xd0;
    result.value = pressure;
    result.aftertouch = true;

    if (midiChannel > 15) {
        result.status = MultiPartMidiUpdateStatus::InvalidMidiChannel;
        return result;
    }
    if (pressure > 127) {
        result.status = MultiPartMidiUpdateStatus::InvalidValue;
        return result;
    }

    bool matchedChannel = false;
    for (auto& part : parts_) {
        if (!receivesOnMidiChannel(part, midiChannel))
            continue;
        matchedChannel = true;
        if (!part.receivesChannelAftertouch())
            continue;
        part.liveControllers_.channelAftertouch = pressure;
        ++result.updatedPartCount;
    }

    result.status = result.updatedPartCount != 0
        ? MultiPartMidiUpdateStatus::Applied
        : (matchedChannel ? MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch
                          : MultiPartMidiUpdateStatus::NoMatchingParts);
    return result;
}

MultiPartMidiUpdateResult MultiModeState::applyMidiKeyAftertouch(
    std::uint8_t midiChannel, std::uint8_t note, std::uint8_t pressure) noexcept {
    MultiPartMidiUpdateResult result;
    result.midiChannel = midiChannel;
    result.controller = 0xa0;
    result.value = pressure;
    result.aftertouch = true;

    if (midiChannel > 15) {
        result.status = MultiPartMidiUpdateStatus::InvalidMidiChannel;
        return result;
    }
    if (note > 127 || pressure > 127) {
        result.status = MultiPartMidiUpdateStatus::InvalidValue;
        return result;
    }

    bool matchedChannel = false;
    for (auto& part : parts_) {
        if (!receivesOnMidiChannel(part, midiChannel))
            continue;
        matchedChannel = true;
        if (!part.receivesKeyAftertouch())
            continue;
        part.liveControllers_.keyAftertouch[note] = pressure;
        ++result.updatedPartCount;
    }

    result.status = result.updatedPartCount != 0
        ? MultiPartMidiUpdateStatus::Applied
        : (matchedChannel ? MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch
                          : MultiPartMidiUpdateStatus::NoMatchingParts);
    return result;
}

MultiPartMidiUpdateResult MultiModeState::applyMidiProgramChange(
    std::uint8_t midiChannel, std::uint8_t program) noexcept {
    MultiPartMidiUpdateResult result;
    result.midiChannel = midiChannel;
    result.value = program;
    result.programChange = true;

    if (midiChannel > 15) {
        result.status = MultiPartMidiUpdateStatus::InvalidMidiChannel;
        return result;
    }
    if (program > 127) {
        result.status = MultiPartMidiUpdateStatus::InvalidValue;
        return result;
    }

    bool matchedChannel = false;
    for (auto& part : parts_) {
        if (!receivesOnMidiChannel(part, midiChannel))
            continue;
        matchedChannel = true;
        if (!part.receivesProgramChange())
            continue;

        const auto updated = part.applyParameterChange(0x03, &program, 1);
        if (updated.applied())
            ++result.updatedPartCount;
    }

    if (result.updatedPartCount != 0)
        result.status = MultiPartMidiUpdateStatus::Applied;
    else
        result.status = matchedChannel
            ? MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch
            : MultiPartMidiUpdateStatus::NoMatchingParts;
    return result;
}

MultiPartNoteRouteResult MultiModeState::routeNoteOn(
    std::uint8_t midiChannel, std::uint8_t note, std::uint8_t velocity) const noexcept {
    MultiPartNoteRouteResult result;
    result.midiChannel = midiChannel;
    result.note = note;
    result.velocity = velocity;

    if (midiChannel > 15) {
        result.status = MultiPartNoteRouteStatus::InvalidMidiChannel;
        return result;
    }
    if (note > 127) {
        result.status = MultiPartNoteRouteStatus::InvalidNote;
        return result;
    }
    if (velocity == 0 || velocity > 127) {
        result.status = MultiPartNoteRouteStatus::InvalidVelocity;
        return result;
    }

    for (std::size_t index = 0; index < parts_.size(); ++index) {
        const auto& part = parts_[index];
        if (!receivesOnMidiChannel(part, midiChannel))
            continue;
        if (!part.receivesNoteMessages())
            continue;

        // Drum Thru / Drum 1 / Drum 2 require the separate Drum Setup path;
        // never misroute them through a melodic AWM2 voice map.
        if (part.partModeRaw() != 0) {
            ++result.unsupportedPartModeCount;
            continue;
        }

        if (part.noteLimitLow() > part.noteLimitHigh() ||
            note < part.noteLimitLow() || note > part.noteLimitHigh() ||
            part.velocityLimitLow() > part.velocityLimitHigh() ||
            velocity < part.velocityLimitLow() || velocity > part.velocityLimitHigh())
            continue;

        const int shifted = static_cast<int>(note) +
                            static_cast<int>(part.raw()[0x08]) - 0x40;
        if (shifted < 0 || shifted > 127) {
            ++result.shiftedOutOfRangeCount;
            continue;
        }

        MultiPartNoteRequest request;
        request.partIndex = static_cast<std::uint8_t>(index);
        request.midiChannel = midiChannel;
        request.inputNote = note;
        request.outputNote = static_cast<std::uint8_t>(shifted);
        request.velocity = velocity;
        request.outputVelocity = part.applyVelocitySensitivity(velocity);
        request.pitchModulationCents = part.pitchModulationCentsForNote(note);
        request.rpnFineTuneDelta = part.rpnFineTuneDelta();
        request.rpnCoarseTuneSemitones = part.rpnCoarseTuneSemitones();
        // CC65 is normalized to the CS1x Part switch byte 0/1 before
        // storage; the live flag records that the switch was explicitly set.
        request.portamentoEnabled = part.liveControllers().portamentoSwitchReceived &&
                                    part.liveControllers().portamento != 0;
        request.portamentoTime = part.liveControllers().portamentoTime;
        request.portamentoSourceNote = part.liveControllers().portamentoSourceNote;
        request.bankMsb = part.bankMsb();
        request.bankLsb = part.bankLsb();
        request.programNumberRaw = part.programNumberRaw();
        request.programNumberOneBased = part.programNumberOneBased();
        request.elementReserve = part.elementReserve();
        request.volume = part.volume();
        request.panRaw = part.panRaw();
        request.liveControllers = part.liveControllers();
        request.receivesHold1 = part.receivesHold1();
        request.hold1Down = request.receivesHold1 && part.liveControllers().hold1 >= 64;
        request.detuneRaw = {{part.raw()[0x09], part.raw()[0x0a]}};
        request.detuneTenthsHz = static_cast<std::int16_t>(
            decodeCs1xDetuneTenthsHz(request.detuneRaw));
        request.rawParameters = part.raw();
        request.extendedParameters = part.extendedRaw();
        result.requests[result.requestCount++] = request;
    }

    result.status = result.requestCount != 0
        ? MultiPartNoteRouteStatus::Routed
        : MultiPartNoteRouteStatus::NoMatchingParts;
    return result;
}

XgDrumNoteRouteResult MultiModeState::routeDrumNoteOn(
    std::uint8_t midiChannel, std::uint8_t note,
    std::uint8_t velocity) const noexcept {
    XgDrumNoteRouteResult result;
    result.midiChannel = midiChannel;
    result.note = note;
    result.velocity = velocity;

    if (midiChannel > 15) {
        result.status = XgDrumNoteRouteStatus::InvalidMidiChannel;
        return result;
    }
    if (note < XgDrumSetupState::minNoteNumber ||
        note > XgDrumSetupState::maxNoteNumber) {
        result.status = XgDrumNoteRouteStatus::InvalidNote;
        return result;
    }
    if (velocity == 0 || velocity > 127) {
        result.status = XgDrumNoteRouteStatus::InvalidVelocity;
        return result;
    }

    for (std::size_t index = 0; index < parts_.size(); ++index) {
        const auto& part = parts_[index];
        if (!receivesOnMidiChannel(part, midiChannel))
            continue;
        if (!part.receivesNoteMessages()) {
            ++result.skippedByReceiveNoteMessage;
            continue;
        }

        const auto mode = part.partModeRaw();
        if (mode == 0x01) {
            // Drum Thru forwards MIDI outside the internal drum generator;
            // it is not a Drum Setup voice request.
            ++result.skippedNonDrumParts;
            continue;
        }
        if (mode != 0x02 && mode != 0x03) {
            ++result.skippedNonDrumParts;
            continue;
        }

        if (note < part.noteLimitLow() || note > part.noteLimitHigh() ||
            velocity < part.velocityLimitLow() ||
            velocity > part.velocityLimitHigh())
            continue;

        const auto setupIndex = static_cast<std::uint8_t>(mode - 0x02);
        const auto* raw = drumSetups_.noteData(setupIndex, note);
        if (!raw)
            continue;

        XgDrumNoteRequest request;
        request.partIndex = static_cast<std::uint8_t>(index);
        request.midiChannel = midiChannel;
        request.setupIndex = setupIndex;
        request.inputNote = note;
        request.bankMsb = part.bankMsb();
        request.bankLsb = part.bankLsb();
        request.programNumberRaw = part.programNumberRaw();
        request.programNumberOneBased = part.programNumberOneBased();
        request.partVolume = part.volume();
        request.partPanRaw = part.panRaw();
        request.receivedVelocity = velocity;
        request.outputVelocity = part.applyVelocitySensitivity(velocity);
        request.parameterOverrides = *raw;
        for (std::size_t parameter = 0;
             parameter < XgDrumSetupState::parameterCount; ++parameter) {
            request.parameterPresent[parameter] = drumSetups_.hasValue(
                setupIndex, note, static_cast<std::uint8_t>(parameter));
        }

        // An absent per-note Rcv Note On byte is not treated as zero: the
        // underlying drum voice/kit default is not bundled or reconstructed.
        if (!request.receivesNoteOn()) {
            ++result.skippedByDrumReceiveSwitch;
            continue;
        }
        result.requests[result.requestCount++] = request;
    }

    result.status = result.requestCount != 0
        ? XgDrumNoteRouteStatus::Routed
        : XgDrumNoteRouteStatus::NoMatchingParts;
    return result;
}

XgDrumNoteRouteResult MultiModeState::routeDrumNoteOff(
    std::uint8_t midiChannel, std::uint8_t note) const noexcept {
    XgDrumNoteRouteResult result;
    result.midiChannel = midiChannel;
    result.note = note;

    if (midiChannel > 15) {
        result.status = XgDrumNoteRouteStatus::InvalidMidiChannel;
        return result;
    }
    if (note < XgDrumSetupState::minNoteNumber ||
        note > XgDrumSetupState::maxNoteNumber) {
        result.status = XgDrumNoteRouteStatus::InvalidNote;
        return result;
    }

    for (std::size_t index = 0; index < parts_.size(); ++index) {
        const auto& part = parts_[index];
        if (!receivesOnMidiChannel(part, midiChannel))
            continue;
        if (!part.receivesNoteMessages()) {
            ++result.skippedByReceiveNoteMessage;
            continue;
        }

        const auto mode = part.partModeRaw();
        if (mode == 0x01) {
            ++result.skippedNonDrumParts;
            continue;
        }
        if (mode != 0x02 && mode != 0x03) {
            ++result.skippedNonDrumParts;
            continue;
        }
        if (note < part.noteLimitLow() || note > part.noteLimitHigh())
            continue;

        const auto setupIndex = static_cast<std::uint8_t>(mode - 0x02);
        const auto* raw = drumSetups_.noteData(setupIndex, note);
        if (!raw)
            continue;

        XgDrumNoteRequest request;
        request.partIndex = static_cast<std::uint8_t>(index);
        request.midiChannel = midiChannel;
        request.setupIndex = setupIndex;
        request.inputNote = note;
        request.bankMsb = part.bankMsb();
        request.bankLsb = part.bankLsb();
        request.programNumberRaw = part.programNumberRaw();
        request.programNumberOneBased = part.programNumberOneBased();
        request.partVolume = part.volume();
        request.partPanRaw = part.panRaw();
        request.parameterOverrides = *raw;
        for (std::size_t parameter = 0;
             parameter < XgDrumSetupState::parameterCount; ++parameter) {
            request.parameterPresent[parameter] = drumSetups_.hasValue(
                setupIndex, note, static_cast<std::uint8_t>(parameter));
        }

        // Rcv Note Off defaults remain unknown without the underlying drum
        // voice data; only an explicit zero suppresses this event.
        if (!request.receivesNoteOff()) {
            ++result.skippedByDrumReceiveSwitch;
            continue;
        }
        result.requests[result.requestCount++] = request;
    }

    result.status = result.requestCount != 0
        ? XgDrumNoteRouteStatus::Routed
        : XgDrumNoteRouteStatus::NoMatchingParts;
    return result;
}

const MultiPartState* MultiModeState::findPart(std::size_t index) const noexcept {
    return index < parts_.size() ? &parts_[index] : nullptr;
}

MultiPartState* MultiModeState::findPart(std::size_t index) noexcept {
    return index < parts_.size() ? &parts_[index] : nullptr;
}

} // namespace cs1x
