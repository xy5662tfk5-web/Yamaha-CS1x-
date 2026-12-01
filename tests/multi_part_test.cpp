#include "cs1x/multi.hpp"

#include <cassert>
#include <cstdint>
#include <initializer_list>
#include <iostream>

namespace {

cs1x::SysExMessage xgPart(std::uint8_t part, std::uint8_t offset,
                          std::initializer_list<std::uint8_t> data) {
    cs1x::SysExMessage message;
    message.bytes = {0xf0, 0x43, 0x10, 0x4c, 0x08, part, offset};
    message.bytes.insert(message.bytes.end(), data.begin(), data.end());
    message.bytes.push_back(0xf7);
    return message;
}

} // namespace

int main() {
    using namespace cs1x;

    MultiModeState multi;
    const auto* part1 = multi.findPart(0);
    const auto* part10 = multi.findPart(9);
    const auto* part16 = multi.findPart(15);
    assert(part1 && part10 && part16);
    assert(part1->bankMsb() == 0x00);
    assert(part10->bankMsb() == 0x7f);
    assert(part10->partModeRaw() == 0x01);
    assert(part1->programNumberOneBased() == 1);
    assert(part1->volume() == 0x64);
    assert(part16->receiveChannelRaw() == 15);
    assert(multi.findPart(16) == nullptr);

    // XG Parameter Change: address 08 00 01 sets Part 1 bank MSB.
    auto bank = multi.applyXgParameterChange(xgPart(0, 0x01, {0x3f}));
    assert(bank.applied());
    assert(bank.partIndex == 0 && bank.parameterOffset == 0x01);
    assert(multi.findPart(0)->bankMsb() == 0x3f);
    assert(multi.findPart(1)->bankMsb() == 0x00);

    // Program Change data is zero-based MIDI PC; Data List display is 1..128.
    auto program = multi.applyXgParameterChange(xgPart(0, 0x03, {0x04}));
    assert(program.applied());
    assert(multi.findPart(0)->programNumberRaw() == 4);
    assert(multi.findPart(0)->programNumberOneBased() == 5);

    // Detune is one 2-byte parameter at offset 09; preserve both 7-bit bytes.
    auto detune = multi.applyXgParameterChange(xgPart(3, 0x09, {0x08, 0x00}));
    assert(detune.applied());
    assert(multi.findPart(3)->raw()[0x09] == 0x08);
    assert(multi.findPart(3)->raw()[0x0a] == 0x00);

    auto shift = multi.applyXgParameterChange(xgPart(3, 0x08, {0x58}));
    assert(shift.applied());
    int shiftSemitones = 0;
    assert(multi.findPart(3)->centeredOffset(0x08, shiftSemitones));
    assert(shiftSemitones == 24);

    auto volume = multi.applyXgParameterChange(xgPart(3, 0x0b, {0x55}));
    assert(volume.applied());
    assert(multi.findPart(3)->volume() == 0x55);

    const auto previousBank = multi.findPart(3)->bankMsb();
    auto badPart = multi.applyXgParameterChange(xgPart(16, 0x01, {0x01}));
    assert(badPart.status == MultiPartUpdateStatus::InvalidPart);
    assert(multi.findPart(3)->bankMsb() == previousBank);

    auto badAddress = xgPart(0, 0x01, {0x01});
    badAddress.bytes[4] = 0x09;
    assert(multi.applyXgParameterChange(badAddress).status ==
           MultiPartUpdateStatus::UnsupportedAddress);

    auto badModel = xgPart(0, 0x01, {0x01});
    badModel.bytes[3] = 0x4b; // CS1x native, not XG model ID
    assert(multi.applyXgParameterChange(badModel).status ==
           MultiPartUpdateStatus::NotXgParameterChange);

    auto badDetuneLength = multi.applyXgParameterChange(xgPart(0, 0x09, {0x08}));
    assert(badDetuneLength.status == MultiPartUpdateStatus::InvalidLength);
    auto badOffset = multi.applyXgParameterChange(xgPart(0, 0x0a, {0x00}));
    assert(badOffset.status == MultiPartUpdateStatus::InvalidParameter);
    auto badValue = multi.applyXgParameterChange(xgPart(0, 0x05, {0x7f}));
    assert(badValue.status == MultiPartUpdateStatus::InvalidValue);
    auto badMidiData = multi.applyXgParameterChange(xgPart(0, 0x0b, {0x80}));
    assert(badMidiData.status == MultiPartUpdateStatus::InvalidValue);

    std::cout << "CS1x XG Multi Part tests passed.\n";
    return 0;
}
