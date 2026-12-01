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

cs1x::SysExMessage xgEffect(std::uint8_t offset,
                            std::initializer_list<std::uint8_t> data) {
    cs1x::SysExMessage message;
    message.bytes = {0xf0, 0x43, 0x10, 0x4c, 0x02, 0x01, offset};
    message.bytes.insert(message.bytes.end(), data.begin(), data.end());
    message.bytes.push_back(0xf7);
    return message;
}

cs1x::SysExMessage xgEffectBulk(
    std::uint8_t offset,
    std::initializer_list<std::uint8_t> data) {
    cs1x::SysExMessage message;
    message.bytes = {0xf0, 0x43, 0x00, 0x4c, 0x00,
                     static_cast<std::uint8_t>(data.size()),
                     0x02, 0x01, offset};
    message.bytes.insert(message.bytes.end(), data.begin(), data.end());
    std::uint32_t sum = 0;
    for (std::size_t i = 4; i < message.bytes.size(); ++i)
        sum += message.bytes[i];
    message.bytes.push_back(static_cast<std::uint8_t>((0U - sum) & 0x7fU));
    message.bytes.push_back(0xf7);
    return message;
}

cs1x::SysExMessage xgDrumSetup(
    std::uint8_t setup, std::uint8_t note, std::uint8_t offset,
    std::initializer_list<std::uint8_t> data) {
    cs1x::SysExMessage message;
    message.bytes = {0xf0, 0x43, 0x10, 0x4c,
                     static_cast<std::uint8_t>(0x30U + setup), note, offset};
    message.bytes.insert(message.bytes.end(), data.begin(), data.end());
    message.bytes.push_back(0xf7);
    return message;
}

cs1x::SysExMessage xgDrumBulk(
    std::uint8_t setup, std::uint8_t note,
    const std::array<std::uint8_t, cs1x::XgDrumSetupState::parameterCount>& data) {
    cs1x::SysExMessage message;
    message.bytes = {0xf0, 0x43, 0x00, 0x4c, 0x00,
                     static_cast<std::uint8_t>(data.size()),
                     static_cast<std::uint8_t>(0x30U + setup), note, 0x00};
    message.bytes.insert(message.bytes.end(), data.begin(), data.end());
    std::uint32_t sum = 0;
    for (std::size_t i = 4; i < message.bytes.size(); ++i)
        sum += message.bytes[i];
    message.bytes.push_back(static_cast<std::uint8_t>((0U - sum) & 0x7fU));
    message.bytes.push_back(0xf7);
    return message;
}

cs1x::SysExMessage xgBulk(
    std::uint8_t part,
    const std::array<std::uint8_t, cs1x::MultiPartState::rawSize>& data,
    std::uint8_t addressLow = 0x00) {
    cs1x::SysExMessage message;
    message.bytes = {0xf0, 0x43, 0x00, 0x4c, 0x00,
                     static_cast<std::uint8_t>(data.size()),
                     0x08, part, addressLow};
    message.bytes.insert(message.bytes.end(), data.begin(), data.end());
    std::uint32_t sum = 0;
    for (std::size_t i = 4; i < message.bytes.size(); ++i)
        sum += message.bytes[i];
    message.bytes.push_back(static_cast<std::uint8_t>((0U - sum) & 0x7fU));
    message.bytes.push_back(0xf7);
    return message;
}

cs1x::SysExMessage xgExtendedBulk(
    std::uint8_t part,
    const std::array<std::uint8_t, cs1x::MultiPartState::extendedRawSize>& data) {
    cs1x::SysExMessage message;
    message.bytes = {0xf0, 0x43, 0x00, 0x4c, 0x00,
                     static_cast<std::uint8_t>(data.size()),
                     0x08, part, cs1x::MultiPartState::extendedOffset};
    message.bytes.insert(message.bytes.end(), data.begin(), data.end());
    std::uint32_t sum = 0;
    for (std::size_t i = 4; i < message.bytes.size(); ++i)
        sum += message.bytes[i];
    message.bytes.push_back(static_cast<std::uint8_t>((0U - sum) & 0x7fU));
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
    assert(part1->elementReserve() == 2);
    assert(part10->elementReserve() == 0);
    assert(part16->elementReserve() == 2);
    assert(part10->bankMsb() == 0x7f);
    assert(part10->partModeRaw() == 0x01);
    assert(part1->programNumberOneBased() == 1);
    assert(part1->volume() == 0x64);
    assert(part16->receiveChannelRaw() == 15);
    assert(part1->velocityLimitLow() == 1);
    assert(part1->velocityLimitHigh() == 127);
    assert(part1->receivesNoteMessages());
    assert(part1->extendedRaw()[0x37 - 0x30] == 1); // XG receives NRPN by default
    assert(multi.findPart(16) == nullptr);

    // Element Reserve is a shared 32-element budget. The defaults use 30:
    // 2 for Parts 1-9 and 11-16, 0 for Part 10.
    MultiModeState reserveBudget;
    assert(reserveBudget.applyXgParameterChange(xgPart(0, 0x00, {0x04})).applied());
    assert(reserveBudget.findPart(0)->elementReserve() == 4);
    assert(reserveBudget.applyXgParameterChange(xgPart(0, 0x00, {0x05})).status ==
           MultiPartUpdateStatus::InvalidValue); // other Parts already reserve 28
    assert(reserveBudget.findPart(0)->elementReserve() == 4);
    assert(reserveBudget.applyXgParameterChange(xgPart(9, 0x00, {0x02})).status ==
           MultiPartUpdateStatus::InvalidValue); // Part 1 now uses the remaining reserve

    MultiModeState reserveDrum;
    assert(reserveDrum.applyXgParameterChange(xgPart(9, 0x00, {0x02})).applied());
    assert(reserveDrum.findPart(9)->elementReserve() == 2);
    assert(reserveDrum.applyXgParameterChange(xgPart(9, 0x00, {0x03})).status ==
           MultiPartUpdateStatus::InvalidValue); // all other Parts already reserve 30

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
    auto badReceiveChannel = multi.applyXgParameterChange(xgPart(0, 0x04, {0x20}));
    assert(badReceiveChannel.status == MultiPartUpdateStatus::InvalidValue);

    // The second Data List block is addressed separately at 08 pp 30 and is 63 bytes.
    auto receiveNoteOff = multi.applyXgParameterChange(xgPart(0, 0x35, {0x00}));
    assert(receiveNoteOff.applied());
    assert(!multi.findPart(0)->receivesNoteMessages());
    auto receiveNoteInvalid = multi.applyXgParameterChange(xgPart(0, 0x35, {0x02}));
    assert(receiveNoteInvalid.status == MultiPartUpdateStatus::InvalidValue);
    auto scaleTune = multi.applyXgParameterChange(xgPart(0, 0x41, {0x7f}));
    assert(scaleTune.applied());
    int scaleCents = 0;
    assert(multi.findPart(0)->centeredOffset(0x41, scaleCents));
    assert(scaleCents == 63);
    auto invalidController = multi.applyXgParameterChange(xgPart(0, 0x60, {0x60}));
    assert(invalidController.status == MultiPartUpdateStatus::InvalidValue);

    // Incoming MIDI Bank Select and Program Change update only parts whose
    // corresponding XG receive switches are enabled.
    MultiModeState midiState;
    const auto bankMsb = midiState.applyMidiControlChange(0, 0, 63);
    assert(bankMsb.applied() && bankMsb.updatedPartCount == 1);
    const auto bankLsb = midiState.applyMidiControlChange(0, 32, 12);
    assert(bankLsb.applied() && bankLsb.updatedPartCount == 1);
    const auto programChange = midiState.applyMidiProgramChange(0, 42);
    assert(programChange.applied() && programChange.programChange);
    assert(programChange.updatedPartCount == 1);
    const auto selected = midiState.routeNoteOn(0, 60, 100);
    assert(selected.routed() && selected.requestCount == 1);
    assert(selected.requests[0].bankMsb == 63);
    assert(selected.requests[0].bankLsb == 12);
    assert(selected.requests[0].programNumberRaw == 42);
    assert(selected.requests[0].programNumberOneBased == 43);

    assert(midiState.applyXgParameterChange(xgPart(0, 0x40, {0x00})).applied());
    const auto bankSelectBlocked = midiState.applyMidiControlChange(0, 0, 1);
    assert(bankSelectBlocked.status == MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch);
    assert(midiState.findPart(0)->bankMsb() == 63);
    assert(midiState.applyXgParameterChange(xgPart(0, 0x32, {0x00})).applied());
    const auto programBlocked = midiState.applyMidiProgramChange(0, 100);
    assert(programBlocked.status == MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch);
    assert(midiState.findPart(0)->programNumberRaw() == 42);
    assert(midiState.applyMidiControlChange(0, 2, 64).status ==
           MultiPartMidiUpdateStatus::UnsupportedController); // Breath Controller not mapped yet
    assert(midiState.applyMidiControlChange(0, 0, 128).status ==
           MultiPartMidiUpdateStatus::InvalidValue);
    assert(midiState.applyMidiProgramChange(16, 1).status ==
           MultiPartMidiUpdateStatus::InvalidMidiChannel);
    assert(midiState.applyMidiProgramChange(0, 128).status ==
           MultiPartMidiUpdateStatus::InvalidValue);

    MultiModeState controllerState;
    assert(controllerState.applyMidiControlChange(0, 4, 77).status ==
           MultiPartMidiUpdateStatus::UnsupportedController); // Generic MIDI Foot Controller is not CS1x CC16
    assert(controllerState.applyMidiControlChange(0, 16, 77).applied()); // CS1x Foot Controller
    assert(controllerState.applyMidiControlChange(0, 1, 88).applied()); // Modulation
    assert(controllerState.applyMidiControlChange(0, 7, 92).applied()); // Volume
    assert(controllerState.applyMidiControlChange(0, 10, 24).applied()); // Pan
    assert(controllerState.applyMidiControlChange(0, 11, 111).applied()); // Expression
    assert(controllerState.applyMidiControlChange(0, 5, 47).applied()); // Portamento time
    assert(controllerState.applyMidiControlChange(0, 65, 127).applied()); // Portamento on
    assert(controllerState.applyMidiControlChange(0, 64, 127).applied()); // Hold 1
    assert(controllerState.applyMidiControlChange(0, 66, 63).applied()); // Sostenuto off
    assert(controllerState.applyMidiControlChange(0, 67, 127).applied()); // Soft pedal
    const auto liveControlRoute = controllerState.routeNoteOn(0, 60, 100);
    assert(liveControlRoute.routed() && liveControlRoute.requestCount == 1);
    const auto& livePart = liveControlRoute.requests[0];
    assert(livePart.volume == 92);
    assert(livePart.panRaw == 24);
    assert(livePart.liveControllers.modulation == 88);
    assert(livePart.liveControllers.expression == 111);
    assert(livePart.liveControllers.portamento == 1);
    assert(livePart.liveControllers.portamentoTime == 47);
    assert(livePart.liveControllers.hold1 == 127);
    assert(livePart.liveControllers.sostenuto == 63);
    assert(livePart.liveControllers.softPedal == 127);
    assert(livePart.liveControllers.footController == 77);
    assert(controllerState.findPart(0)->extendedRaw()[0x67 - 0x30] == 1);
    assert(controllerState.findPart(0)->extendedRaw()[0x68 - 0x30] == 47);

    // CS1x Channel Mode Mono/Poly changes the matching Multi Part's
    // Data List offset 05, independently of the ordinary Receive CC switch.
    MultiModeState monoPolyState;
    assert(monoPolyState.findPart(0)->monoPolyRaw() == 0x01);
    assert(!monoPolyState.findPart(0)->isMonoMode());
    assert(monoPolyState.applyXgParameterChange(
        xgPart(0, 0x33, {0x00})).applied());
    assert(monoPolyState.applyMidiControlChange(0, 126, 0).applied());
    assert(monoPolyState.findPart(0)->monoPolyRaw() == 0x00);
    assert(monoPolyState.findPart(0)->isMonoMode());
    assert(monoPolyState.applyMidiControlChange(0, 126, 16).applied());
    assert(monoPolyState.findPart(0)->monoPolyRaw() == 0x00);
    assert(monoPolyState.applyMidiControlChange(0, 126, 17).status ==
           MultiPartMidiUpdateStatus::InvalidValue);
    assert(monoPolyState.findPart(0)->isMonoMode());
    assert(monoPolyState.applyMidiControlChange(0, 127, 1).status ==
           MultiPartMidiUpdateStatus::InvalidValue);
    assert(monoPolyState.findPart(0)->isMonoMode());
    assert(monoPolyState.applyMidiControlChange(0, 127, 0).applied());
    assert(monoPolyState.findPart(0)->monoPolyRaw() == 0x01);
    assert(!monoPolyState.findPart(0)->isMonoMode());

    // Mono/Poly state changes only the Parts assigned to the source MIDI
    // channel; unrelated channel Parts retain their own mode.
    MultiModeState channelScopedMonoPoly;
    assert(channelScopedMonoPoly.applyMidiControlChange(0, 126, 1).applied());
    assert(channelScopedMonoPoly.findPart(0)->isMonoMode());
    assert(!channelScopedMonoPoly.findPart(1)->isMonoMode());

    // XG effect-depth controllers are part-level data updates. CC91 maps
    // to Reverb Send, CC93 to Chorus Send, and CC94 to Variation Send only
    // while the global Variation connection is set to System effect.
    MultiModeState effectDepthState;
    assert(effectDepthState.applyMidiControlChange(0, 91, 77).applied());
    assert(effectDepthState.findPart(0)->raw()[0x13] == 77);
    assert(effectDepthState.applyMidiControlChange(0, 93, 88).applied());
    assert(effectDepthState.findPart(0)->raw()[0x12] == 88);
    const auto insertionVariationDepth =
        effectDepthState.applyMidiControlChange(0, 94, 99);
    assert(insertionVariationDepth.status ==
           MultiPartMidiUpdateStatus::IgnoredByEffectMode);
    assert(effectDepthState.findPart(0)->raw()[0x14] == 0);
    assert(effectDepthState.applyXgParameterChange(
        xgEffect(0x5a, {0x01})).applied()); // Variation -> System effect
    assert(effectDepthState.effect1().variationIsSystemEffect());
    assert(effectDepthState.applyMidiControlChange(0, 94, 99).applied());
    assert(effectDepthState.findPart(0)->raw()[0x14] == 99);

    // All three effect-depth CCs are gated by the general Rcv Control Change
    // switch; the Data List defines no per-effect receive switch.
    assert(effectDepthState.applyXgParameterChange(
        xgPart(0, 0x33, {0x00})).applied());
    assert(effectDepthState.applyMidiControlChange(0, 91, 12).status ==
           MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch);
    assert(effectDepthState.findPart(0)->raw()[0x13] == 77);
    assert(effectDepthState.applyMidiControlChange(0, 93, 13).status ==
           MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch);
    assert(effectDepthState.findPart(0)->raw()[0x12] == 88);
    assert(effectDepthState.applyMidiControlChange(0, 94, 14).status ==
           MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch);
    assert(effectDepthState.findPart(0)->raw()[0x14] == 99);

    // CS1x RPN/NRPN selectors are per Part and use the dedicated Rcv
    // RPN/Rcv NRPN switches, independently of the general Rcv CC switch.
    MultiModeState rpnNrpnState;
    const auto rpnDefault = rpnNrpnState.findPart(0)->liveControllers();
    assert(rpnDefault.rpnMsb == 0x7f && rpnDefault.rpnLsb == 0x7f);
    assert(rpnDefault.nrpnMsb == 0x7f && rpnDefault.nrpnLsb == 0x7f);

    assert(rpnNrpnState.applyMidiControlChange(0, 101, 0).applied()); // RPN MSB
    assert(rpnNrpnState.applyMidiControlChange(0, 100, 0).applied()); // RPN LSB
    assert(rpnNrpnState.findPart(0)->liveControllers().rpnMsb == 0);
    assert(rpnNrpnState.findPart(0)->liveControllers().rpnLsb == 0);
    assert(rpnNrpnState.findPart(0)->liveControllers().nrpnMsb == 0x7f);
    assert(rpnNrpnState.applyMidiControlChange(0, 6, 24).applied());
    assert(rpnNrpnState.findPart(0)->raw()[0x23] == 0x58);
    assert(rpnNrpnState.applyMidiPitchBend(0, 0x7f, 0x7f).applied());
    auto rpnPitchRoute = rpnNrpnState.routeNoteOn(0, 60, 100);
    assert(rpnPitchRoute.routed());
    assert(rpnPitchRoute.requests[0].pitchModulationCents == 2400);
    assert(rpnNrpnState.applyMidiControlChange(0, 6, 12).applied());
    assert(rpnNrpnState.findPart(0)->raw()[0x23] == 0x4c);
    rpnPitchRoute = rpnNrpnState.routeNoteOn(0, 60, 100);
    assert(rpnPitchRoute.requests[0].pitchModulationCents == 1200);
    assert(rpnNrpnState.applyMidiControlChange(0, 96, 0).applied()); // Increment ignores data
    assert(rpnNrpnState.findPart(0)->raw()[0x23] == 0x4d);
    assert(rpnNrpnState.applyMidiControlChange(0, 97, 127).applied()); // Decrement ignores data
    assert(rpnNrpnState.findPart(0)->raw()[0x23] == 0x4c);
    assert(rpnNrpnState.applyMidiControlChange(0, 6, 25).status ==
           MultiPartMidiUpdateStatus::InvalidValue);

    // RPN 00/01 Fine Tune uses two 7-bit Data Entry bytes. Its 14-bit
    // center is 40:00; each step is exactly 100/8192 cent.
    assert(rpnNrpnState.applyMidiControlChange(0, 101, 0).applied());
    assert(rpnNrpnState.applyMidiControlChange(0, 100, 1).applied());
    assert(rpnNrpnState.applyMidiControlChange(0, 6, 0x7f).applied());
    assert(rpnNrpnState.applyMidiControlChange(0, 38, 0x7f).applied());
    assert(rpnNrpnState.findPart(0)->rpnFineTuneDelta() == 8191);
    assert(rpnNrpnState.findPart(0)->liveControllers().rpnFineTune14 == 0x3fff);
    assert(rpnNrpnState.applyMidiControlChange(0, 96, 0x00).applied());
    assert(rpnNrpnState.findPart(0)->liveControllers().rpnFineTune14 == 0x3fff);
    assert(rpnNrpnState.applyMidiControlChange(0, 97, 0x7f).applied());
    assert(rpnNrpnState.findPart(0)->liveControllers().rpnFineTune14 == 0x3ffe);
    assert(rpnNrpnState.applyMidiControlChange(0, 6, 0x00).applied());
    assert(rpnNrpnState.applyMidiControlChange(0, 38, 0x00).applied());
    assert(rpnNrpnState.findPart(0)->rpnFineTuneDelta() == -8192);
    assert(rpnNrpnState.findPart(0)->liveControllers().rpnFineTune14 == 0x0000);

    // RPN 00/02 Coarse Tune maps 28..58 around 40 to -24..+24 semitones.
    assert(rpnNrpnState.applyMidiControlChange(0, 101, 0).applied());
    assert(rpnNrpnState.applyMidiControlChange(0, 100, 2).applied());
    assert(rpnNrpnState.applyMidiControlChange(0, 6, 0x45).applied());
    assert(rpnNrpnState.findPart(0)->rpnCoarseTuneSemitones() == 5);
    assert(rpnNrpnState.applyMidiControlChange(0, 96, 0x7f).applied());
    assert(rpnNrpnState.findPart(0)->rpnCoarseTuneSemitones() == 6);
    assert(rpnNrpnState.applyMidiControlChange(0, 97, 0x00).applied());
    assert(rpnNrpnState.findPart(0)->rpnCoarseTuneSemitones() == 5);
    assert(rpnNrpnState.applyMidiControlChange(0, 6, 0x28).applied());
    assert(rpnNrpnState.findPart(0)->rpnCoarseTuneSemitones() == -24);
    assert(rpnNrpnState.applyMidiControlChange(0, 6, 0x58).applied());
    assert(rpnNrpnState.findPart(0)->rpnCoarseTuneSemitones() == 24);
    assert(rpnNrpnState.applyMidiControlChange(0, 6, 0x27).status ==
           MultiPartMidiUpdateStatus::InvalidValue);
    assert(rpnNrpnState.applyMidiControlChange(0, 6, 0x59).status ==
           MultiPartMidiUpdateStatus::InvalidValue);

    // RPN 7F/7F is Null: it cancels parameter selection but leaves the
    // underlying Part Bend Pitch Control unchanged.
    assert(rpnNrpnState.applyMidiControlChange(0, 101, 0x7f).applied());
    assert(rpnNrpnState.applyMidiControlChange(0, 100, 0x7f).applied());
    assert(rpnNrpnState.findPart(0)->liveControllers().rpnMsb == 0x7f);
    assert(rpnNrpnState.findPart(0)->liveControllers().rpnLsb == 0x7f);
    assert(rpnNrpnState.applyMidiControlChange(0, 6, 8).status ==
           MultiPartMidiUpdateStatus::IgnoredNoParameterSelected);
    assert(rpnNrpnState.findPart(0)->raw()[0x23] == 0x4c);

    // NRPN 01:08..0A, 20..21 and 63..66 map exactly to the CS1x Multi Part
    // vibrato/filter/EG parameter offsets 15..1C.
    assert(rpnNrpnState.applyMidiControlChange(0, 99, 0x01).applied());
    assert(rpnNrpnState.applyMidiControlChange(0, 98, 0x08).applied());
    assert(rpnNrpnState.applyMidiControlChange(0, 6, 0x55).applied());
    assert(rpnNrpnState.findPart(0)->raw()[0x15] == 0x55);
    assert(rpnNrpnState.applyMidiControlChange(0, 98, 0x09).applied());
    assert(rpnNrpnState.applyMidiControlChange(0, 6, 0x56).applied());
    assert(rpnNrpnState.findPart(0)->raw()[0x16] == 0x56);
    assert(rpnNrpnState.applyMidiControlChange(0, 98, 0x0a).applied());
    assert(rpnNrpnState.applyMidiControlChange(0, 6, 0x57).applied());
    assert(rpnNrpnState.findPart(0)->raw()[0x17] == 0x57);
    assert(rpnNrpnState.applyMidiControlChange(0, 98, 0x20).applied());
    assert(rpnNrpnState.applyMidiControlChange(0, 6, 0x58).applied());
    assert(rpnNrpnState.findPart(0)->raw()[0x18] == 0x58);
    assert(rpnNrpnState.applyMidiControlChange(0, 98, 0x21).applied());
    assert(rpnNrpnState.applyMidiControlChange(0, 6, 0x59).applied());
    assert(rpnNrpnState.findPart(0)->raw()[0x19] == 0x59);
    assert(rpnNrpnState.applyMidiControlChange(0, 98, 0x63).applied());
    assert(rpnNrpnState.applyMidiControlChange(0, 6, 0x5a).applied());
    assert(rpnNrpnState.findPart(0)->raw()[0x1a] == 0x5a);
    assert(rpnNrpnState.applyMidiControlChange(0, 98, 0x64).applied());
    assert(rpnNrpnState.applyMidiControlChange(0, 6, 0x5b).applied());
    assert(rpnNrpnState.findPart(0)->raw()[0x1b] == 0x5b);
    assert(rpnNrpnState.applyMidiControlChange(0, 98, 0x66).applied());
    assert(rpnNrpnState.applyMidiControlChange(0, 6, 0x5c).applied());
    assert(rpnNrpnState.findPart(0)->raw()[0x1c] == 0x5c);

    // NRPN Null 7F/7F cancels the selected NRPN without erasing its Part data.
    assert(rpnNrpnState.applyMidiControlChange(0, 99, 0x7f).applied());
    assert(rpnNrpnState.applyMidiControlChange(0, 98, 0x7f).applied());
    assert(rpnNrpnState.findPart(0)->liveControllers().nrpnMsb == 0x7f);
    assert(rpnNrpnState.findPart(0)->liveControllers().nrpnLsb == 0x7f);
    assert(rpnNrpnState.applyMidiControlChange(0, 6, 0).status ==
           MultiPartMidiUpdateStatus::IgnoredNoParameterSelected);
    assert(rpnNrpnState.findPart(0)->raw()[0x15] == 0x55);

    // Dedicated receive switches independently block RPN and NRPN.
    assert(rpnNrpnState.applyXgParameterChange(xgPart(0, 0x36, {0x00})).applied());
    assert(rpnNrpnState.applyMidiControlChange(0, 101, 0).status ==
           MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch);
    assert(rpnNrpnState.applyMidiControlChange(0, 100, 0).status ==
           MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch);
    assert(rpnNrpnState.applyXgParameterChange(xgPart(0, 0x37, {0x00})).applied());
    assert(rpnNrpnState.applyMidiControlChange(0, 99, 1).status ==
           MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch);
    assert(rpnNrpnState.applyMidiControlChange(0, 98, 8).status ==
           MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch);
    assert(rpnNrpnState.applyMidiControlChange(0, 6, 0x7f).status ==
           MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch);

    // If a parameter is selected and its dedicated receive switch is
    // subsequently turned off, Data Entry is ignored rather than reported
    // as an unsupported parameter merely because the other selector is on.
    MultiModeState selectedReceiveOff;
    assert(selectedReceiveOff.applyMidiControlChange(0, 101, 0).applied());
    assert(selectedReceiveOff.applyMidiControlChange(0, 100, 0).applied());
    assert(selectedReceiveOff.applyXgParameterChange(
        xgPart(0, 0x36, {0x00})).applied());
    assert(selectedReceiveOff.applyXgParameterChange(
        xgPart(0, 0x37, {0x01})).applied());
    assert(selectedReceiveOff.applyMidiControlChange(0, 6, 12).status ==
           MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch);
    assert(selectedReceiveOff.findPart(0)->raw()[0x23] == 0x42);

    MultiModeState selectedNrpnReceiveOff;
    assert(selectedNrpnReceiveOff.applyMidiControlChange(0, 99, 1).applied());
    assert(selectedNrpnReceiveOff.applyMidiControlChange(0, 98, 0x20).applied());
    assert(selectedNrpnReceiveOff.applyXgParameterChange(
        xgPart(0, 0x37, {0x00})).applied());
    assert(selectedNrpnReceiveOff.applyXgParameterChange(
        xgPart(0, 0x36, {0x01})).applied());
    assert(selectedNrpnReceiveOff.applyMidiControlChange(0, 6, 0x55).status ==
           MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch);
    assert(selectedNrpnReceiveOff.findPart(0)->raw()[0x18] == 0x40);

    // CC121 clears the selected parameter numbers but retains the values
    // stored in the Multi Part parameter record.
    assert(rpnNrpnState.applyXgParameterChange(xgPart(0, 0x36, {0x01})).applied());
    assert(rpnNrpnState.applyXgParameterChange(xgPart(0, 0x37, {0x01})).applied());
    assert(rpnNrpnState.applyMidiControlChange(0, 99, 1).applied());
    assert(rpnNrpnState.applyMidiControlChange(0, 98, 0x20).applied());
    assert(rpnNrpnState.applyMidiControlChange(0, 6, 0x50).applied());
    assert(rpnNrpnState.applyMidiControlChange(0, 121, 0).applied());
    const auto& resetRpnNrpn = rpnNrpnState.findPart(0)->liveControllers();
    assert(resetRpnNrpn.rpnMsb == 0x7f && resetRpnNrpn.rpnLsb == 0x7f);
    assert(resetRpnNrpn.nrpnMsb == 0x7f && resetRpnNrpn.nrpnLsb == 0x7f);
    assert(rpnNrpnState.findPart(0)->raw()[0x18] == 0x50);
    assert(rpnNrpnState.findPart(0)->rpnFineTuneDelta() == -8192);
    assert(rpnNrpnState.findPart(0)->rpnCoarseTuneSemitones() == 24);

    // General Receive Control Change gates all CCs; a dedicated receive
    // switch can further disable one controller family.
    assert(controllerState.applyXgParameterChange(xgPart(0, 0x33, {0x00})).applied());
    const auto allCcBlocked = controllerState.applyMidiControlChange(0, 7, 10);
    assert(allCcBlocked.status == MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch);
    assert(controllerState.findPart(0)->volume() == 92);
    // Program Change is independently gated and still works while CC is off.
    assert(controllerState.applyMidiProgramChange(0, 9).applied());
    assert(controllerState.findPart(0)->programNumberRaw() == 9);
    assert(controllerState.applyXgParameterChange(xgPart(0, 0x33, {0x01})).applied());
    assert(controllerState.applyXgParameterChange(xgPart(0, 0x39, {0x00})).applied());
    const auto volumeBlocked = controllerState.applyMidiControlChange(0, 7, 10);
    assert(volumeBlocked.status == MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch);
    assert(controllerState.findPart(0)->volume() == 92);
    assert(controllerState.applyMidiControlChange(0, 10, 64).applied());

    // CS1x Reset All Controllers (CC121) resets live controllers even when
    // Receive Control Change is off, but leaves bank/program and tone/mixer data.
    MultiModeState resetState;
    assert(resetState.applyMidiControlChange(0, 0, 12).applied());
    assert(resetState.applyMidiControlChange(0, 32, 34).applied());
    assert(resetState.applyMidiProgramChange(0, 9).applied());
    assert(resetState.applyMidiControlChange(0, 7, 92).applied());
    assert(resetState.applyMidiControlChange(0, 10, 24).applied());
    assert(resetState.applyMidiControlChange(0, 1, 88).applied());
    assert(resetState.applyMidiControlChange(0, 16, 77).applied());
    assert(resetState.applyMidiControlChange(0, 11, 64).applied());
    assert(resetState.applyMidiControlChange(0, 5, 41).applied());
    assert(resetState.applyMidiControlChange(0, 65, 127).applied());
    assert(resetState.applyMidiControlChange(0, 84, 60).applied());
    assert(resetState.applyMidiControlChange(0, 64, 127).applied());
    assert(resetState.applyMidiControlChange(0, 66, 127).applied());
    assert(resetState.applyMidiControlChange(0, 67, 99).applied());
    assert(resetState.applyXgParameterChange(
        xgEffect(0x5a, {0x01})).applied()); // Variation System effect
    assert(resetState.applyMidiControlChange(0, 93, 0x23).applied());
    assert(resetState.applyMidiControlChange(0, 91, 0x34).applied());
    assert(resetState.applyMidiControlChange(0, 94, 0x45).applied());
    assert(resetState.applyMidiPitchBend(0, 0x7f, 0x7f).applied());
    assert(resetState.applyMidiChannelAftertouch(0, 81).applied());
    assert(resetState.applyMidiKeyAftertouch(0, 60, 91).applied());
    assert(resetState.applyXgParameterChange(xgPart(0, 0x12, {0x23})).applied());
    assert(resetState.applyXgParameterChange(xgPart(0, 0x13, {0x34})).applied());
    assert(resetState.applyXgParameterChange(xgPart(0, 0x14, {0x45})).applied());

    const auto* resetPartBefore = resetState.findPart(0);
    const auto rawBeforeReset = resetPartBefore->raw();
    const auto extBeforeReset = resetPartBefore->extendedRaw();
    const auto bankBeforeReset = resetPartBefore->bankMsb();
    const auto bankLsbBeforeReset = resetPartBefore->bankLsb();
    const auto programBeforeReset = resetPartBefore->programNumberRaw();
    const auto volumeBeforeReset = resetPartBefore->volume();
    const auto panBeforeReset = resetPartBefore->panRaw();
    const auto footControllerBeforeReset = resetPartBefore->liveControllers().footController;
    const auto portamentoTimeBeforeReset = resetPartBefore->liveControllers().portamentoTime;
    const auto bendSensitivityBeforeReset = resetPartBefore->raw()[0x23];
    const auto chorusBeforeReset = resetPartBefore->raw()[0x12];
    const auto reverbBeforeReset = resetPartBefore->raw()[0x13];
    const auto variationBeforeReset = resetPartBefore->raw()[0x14];

    // Channel-mode reset ignores the ordinary Rcv Control Change switch.
    assert(resetState.applyXgParameterChange(xgPart(0, 0x33, {0x00})).applied());
    const auto resetControllers = resetState.applyMidiControlChange(0, 121, 0);
    assert(resetControllers.applied());
    assert(resetControllers.updatedPartCount == 1);
    const auto* resetPartAfter = resetState.findPart(0);
    assert(resetPartAfter->liveControllers().pitchBend == 8192);
    assert(resetPartAfter->liveControllers().channelAftertouch == 0);
    assert(resetPartAfter->liveControllers().keyAftertouch[60] == 0);
    assert(resetPartAfter->liveControllers().modulation == 0);
    assert(resetPartAfter->liveControllers().footController == footControllerBeforeReset);
    assert(resetPartAfter->liveControllers().expression == 127);
    assert(resetPartAfter->liveControllers().hold1 == 0);
    assert(resetPartAfter->liveControllers().portamento == 0);
    assert(resetPartAfter->liveControllers().portamentoTime == portamentoTimeBeforeReset);
    assert(resetPartAfter->liveControllers().portamentoSourceNote == 0xff);
    assert(resetPartAfter->liveControllers().sostenuto == 0);
    assert(resetPartAfter->liveControllers().softPedal == 0);
    assert(resetPartAfter->extendedRaw()[0x67 - 0x30] == 0);
    assert(resetPartAfter->extendedRaw()[0x68 - 0x30] == extBeforeReset[0x68 - 0x30]);
    assert(resetPartAfter->bankMsb() == bankBeforeReset);
    assert(resetPartAfter->bankLsb() == bankLsbBeforeReset);
    assert(resetPartAfter->programNumberRaw() == programBeforeReset);
    assert(resetPartAfter->volume() == volumeBeforeReset);
    assert(resetPartAfter->panRaw() == panBeforeReset);
    assert(resetPartAfter->raw()[0x23] == bendSensitivityBeforeReset);
    assert(resetPartAfter->raw()[0x12] == chorusBeforeReset);
    assert(resetPartAfter->raw()[0x13] == reverbBeforeReset);
    assert(resetPartAfter->raw()[0x14] == variationBeforeReset);
    assert(resetPartAfter->raw() == rawBeforeReset);
    assert(resetState.effect1().variationIsSystemEffect()); // CC121 does not reset global effect mode
    auto expectedExtendedAfterReset = extBeforeReset;
    expectedExtendedAfterReset[0x33 - 0x30] = 0; // Rcv Control Change was disabled above.
    expectedExtendedAfterReset[0x67 - 0x30] = 0;
    assert(resetPartAfter->extendedRaw() == expectedExtendedAfterReset);
    assert(resetState.applyMidiControlChange(0, 121, 1).status ==
           MultiPartMidiUpdateStatus::InvalidValue);
    assert(resetState.applyMidiControlChange(16, 121, 0).status ==
           MultiPartMidiUpdateStatus::InvalidMidiChannel);

    // XG Velocity Sensitivity: Depth=64 / Offset=64 is transparent;
    // Depth controls slope, Offset moves the curve in two velocity units per
    // setting step. Result is clamped to the MIDI Note On range 1..127.
    MultiModeState velocityState;
    const auto velocityDefault = velocityState.routeNoteOn(0, 60, 64);
    assert(velocityDefault.routed());
    assert(velocityDefault.requests[0].velocity == 64);
    assert(velocityDefault.requests[0].outputVelocity == 64);
    assert(velocityState.findPart(0)->applyVelocitySensitivity(1) == 1);
    assert(velocityState.findPart(0)->applyVelocitySensitivity(127) == 127);

    assert(velocityState.applyXgParameterChange(xgPart(0, 0x0c, {0x20})).applied());
    const auto halfDepth = velocityState.routeNoteOn(0, 60, 127);
    assert(halfDepth.requests[0].velocity == 127);
    assert(halfDepth.requests[0].outputVelocity == 64);
    assert(velocityState.findPart(0)->applyVelocitySensitivity(65) == 33);

    // Depth zero produces a fixed velocity determined by Offset.
    assert(velocityState.applyXgParameterChange(xgPart(0, 0x0c, {0x00})).applied());
    assert(velocityState.applyXgParameterChange(xgPart(0, 0x0d, {0x70})).applied());
    assert(velocityState.findPart(0)->applyVelocitySensitivity(1) == 97);
    assert(velocityState.findPart(0)->applyVelocitySensitivity(127) == 97);
    assert(velocityState.applyXgParameterChange(xgPart(0, 0x0d, {0x40})).applied());
    assert(velocityState.findPart(0)->applyVelocitySensitivity(127) == 1);
    assert(velocityState.applyXgParameterChange(xgPart(0, 0x0d, {0x7f})).applied());
    assert(velocityState.findPart(0)->applyVelocitySensitivity(1) == 127);

    // Offset below 64 attenuates/clips the lower portion; above 64 raises it.
    assert(velocityState.applyXgParameterChange(xgPart(0, 0x0c, {0x40})).applied());
    assert(velocityState.applyXgParameterChange(xgPart(0, 0x0d, {0x20})).applied());
    assert(velocityState.findPart(0)->applyVelocitySensitivity(64) == 1);
    assert(velocityState.findPart(0)->applyVelocitySensitivity(127) == 63);
    assert(velocityState.applyXgParameterChange(xgPart(0, 0x0d, {0x60})).applied());
    assert(velocityState.findPart(0)->applyVelocitySensitivity(1) == 65);
    assert(velocityState.findPart(0)->applyVelocitySensitivity(64) == 127);

    // Velocity Limit is tested against the received MIDI velocity before the
    // Part sensitivity curve: an offset cannot make an out-of-range note play.
    assert(velocityState.applyXgParameterChange(xgPart(0, 0x6d, {90})).applied());
    assert(velocityState.applyXgParameterChange(xgPart(0, 0x6e, {127})).applied());
    assert(velocityState.applyXgParameterChange(xgPart(0, 0x0c, {0x00})).applied());
    assert(velocityState.applyXgParameterChange(xgPart(0, 0x0d, {0x7f})).applied());
    assert(velocityState.routeNoteOn(0, 60, 89).status ==
           MultiPartNoteRouteStatus::NoMatchingParts);
    const auto velocityLimitBoundary = velocityState.routeNoteOn(0, 60, 90);
    assert(velocityLimitBoundary.routed());
    assert(velocityLimitBoundary.requests[0].velocity == 90);
    assert(velocityLimitBoundary.requests[0].outputVelocity == 127);

    // Pitch Bend and both Aftertouch classes are receive-switch filtered
    // independently for each XG Part. Default Bend Pitch Control is +2 semitones.
    MultiModeState pitchState;
    auto pitchCentered = pitchState.routeNoteOn(0, 60, 100);
    assert(pitchCentered.routed());
    assert(pitchCentered.requests[0].pitchModulationCents == 0);

    const auto bendUp = pitchState.applyMidiPitchBend(0, 0x7f, 0x7f);
    assert(bendUp.applied() && bendUp.pitchBend);
    assert(bendUp.value14 == 16383);
    assert(bendUp.updatedPartCount == 1);
    auto bendUpRoute = pitchState.routeNoteOn(0, 60, 100);
    assert(bendUpRoute.requests[0].pitchModulationCents == 200);

    const auto bendDown = pitchState.applyMidiPitchBend(0, 0x00, 0x00);
    assert(bendDown.applied() && bendDown.value14 == 0);
    auto bendDownRoute = pitchState.routeNoteOn(0, 60, 100);
    assert(bendDownRoute.requests[0].pitchModulationCents == -200);

    assert(pitchState.applyXgParameterChange(xgPart(0, 0x30, {0x00})).applied());
    const auto bendIgnored = pitchState.applyMidiPitchBend(0, 0x7f, 0x7f);
    assert(bendIgnored.status == MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch);
    assert(pitchState.routeNoteOn(0, 60, 100).requests[0].pitchModulationCents == 0);

    // Channel Aftertouch pitch control = +1 semitone; Key Aftertouch = -1.
    assert(pitchState.applyXgParameterChange(xgPart(0, 0x4d, {0x41})).applied());
    assert(pitchState.applyXgParameterChange(xgPart(0, 0x53, {0x3f})).applied());
    const auto channelAt = pitchState.applyMidiChannelAftertouch(0, 127);
    assert(channelAt.applied() && channelAt.aftertouch);
    auto channelAtRoute = pitchState.routeNoteOn(0, 60, 100);
    assert(channelAtRoute.requests[0].pitchModulationCents == 100);

    const auto keyAt = pitchState.applyMidiKeyAftertouch(0, 60, 127);
    assert(keyAt.applied() && keyAt.aftertouch);
    auto combinedAtRoute = pitchState.routeNoteOn(0, 60, 100);
    assert(combinedAtRoute.requests[0].pitchModulationCents == 0);
    assert(pitchState.routeNoteOn(0, 61, 100).requests[0].pitchModulationCents == 100);

    assert(pitchState.applyXgParameterChange(xgPart(0, 0x31, {0x00})).applied());
    const auto channelAtIgnored = pitchState.applyMidiChannelAftertouch(0, 0);
    assert(channelAtIgnored.status == MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch);
    assert(pitchState.routeNoteOn(0, 61, 100).requests[0].pitchModulationCents == 0);
    assert(pitchState.applyXgParameterChange(xgPart(0, 0x34, {0x00})).applied());
    const auto keyAtIgnored = pitchState.applyMidiKeyAftertouch(0, 60, 0);
    assert(keyAtIgnored.status == MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch);
    assert(pitchState.routeNoteOn(0, 60, 100).requests[0].pitchModulationCents == 0);
    assert(pitchState.applyMidiPitchBend(0, 128, 0).status ==
           MultiPartMidiUpdateStatus::InvalidValue);
    assert(pitchState.applyMidiChannelAftertouch(16, 10).status ==
           MultiPartMidiUpdateStatus::InvalidMidiChannel);
    assert(pitchState.applyMidiKeyAftertouch(0, 128, 10).status ==
           MultiPartMidiUpdateStatus::InvalidValue);

    MultiModeState broadcast;
    assert(broadcast.applyXgParameterChange(xgPart(1, 0x04, {0x10})).applied());
    const auto omniProgram = broadcast.applyMidiProgramChange(0, 7);
    assert(omniProgram.applied() && omniProgram.updatedPartCount == 2);
    assert(broadcast.findPart(0)->programNumberRaw() == 7);
    assert(broadcast.findPart(1)->programNumberRaw() == 7);

    // XG bulk dump: 14-bit byte count, address 08 pp 00, 41 bytes and checksum.
    auto bulkPayload = multi.findPart(0)->raw();
    bulkPayload[0x01] = 0x62;
    bulkPayload[0x03] = 0x22;
    bulkPayload[0x0b] = 0x55;
    auto bulk = multi.applyXgBulkDump(xgBulk(5, bulkPayload));
    assert(bulk.applied());
    assert(bulk.partIndex == 5 && bulk.bytesWritten == MultiPartState::rawSize);
    assert(multi.findPart(5)->bankMsb() == 0x62);
    assert(multi.findPart(5)->programNumberOneBased() == 0x23);
    assert(multi.findPart(5)->volume() == 0x55);

    auto badBulkChecksum = xgBulk(6, bulkPayload);
    badBulkChecksum.bytes[12] ^= 0x01;
    assert(multi.applyXgBulkDump(badBulkChecksum).status ==
           MultiPartUpdateStatus::InvalidChecksum);
    assert(multi.findPart(6)->bankMsb() == 0x00);

    auto badBulkData = xgBulk(7, bulkPayload);
    badBulkData.bytes[15] = 0x80;
    assert(multi.applyXgBulkDump(badBulkData).status == MultiPartUpdateStatus::InvalidValue);
    assert(multi.findPart(7)->bankMsb() == 0x00);

    auto badBulkPart = xgBulk(16, bulkPayload);
    assert(multi.applyXgBulkDump(badBulkPart).status == MultiPartUpdateStatus::InvalidPart);
    auto badBulkModel = xgBulk(0, bulkPayload);
    badBulkModel.bytes[3] = 0x4b;
    assert(multi.applyXgBulkDump(badBulkModel).status ==
           MultiPartUpdateStatus::NotXgBulkDump);

    auto overBudgetBase = multi.findPart(0)->raw();
    overBudgetBase[0x00] = 0x05;
    assert(multi.applyXgBulkDump(xgBulk(0, overBudgetBase)).status ==
           MultiPartUpdateStatus::InvalidValue);
    assert(multi.findPart(0)->elementReserve() == 2);

    auto extendedPayload = multi.findPart(0)->extendedRaw();
    extendedPayload[0x35 - 0x30] = 0x00;
    extendedPayload[0x6d - 0x30] = 0x20;
    extendedPayload[0x6e - 0x30] = 0x60;
    auto extendedBulk = multi.applyXgBulkDump(xgExtendedBulk(8, extendedPayload));
    assert(extendedBulk.applied());
    assert(extendedBulk.partIndex == 8);
    assert(extendedBulk.parameterOffset == 0x30);
    assert(extendedBulk.bytesWritten == MultiPartState::extendedRawSize);
    assert(!multi.findPart(8)->receivesNoteMessages());
    assert(multi.findPart(8)->velocityLimitLow() == 0x20);
    assert(multi.findPart(8)->velocityLimitHigh() == 0x60);

    auto badExtendedChecksum = xgExtendedBulk(7, extendedPayload);
    badExtendedChecksum.bytes[15] ^= 0x01;
    assert(multi.applyXgBulkDump(badExtendedChecksum).status ==
           MultiPartUpdateStatus::InvalidChecksum);
    auto badExtendedPayload = extendedPayload;
    badExtendedPayload[0x35 - 0x30] = 0x02;
    assert(multi.applyXgBulkDump(xgExtendedBulk(6, badExtendedPayload)).status ==
           MultiPartUpdateStatus::InvalidValue);
    assert(multi.findPart(6)->receivesNoteMessages());

    // Multi Part Note On routes only matching melodic parts, with XG receive
    // channel, note/velocity windows, Note Shift and Note Message switch.
    MultiModeState routing;
    auto defaultRoute = routing.routeNoteOn(0, 60, 100);
    assert(defaultRoute.routed());
    assert(defaultRoute.requestCount == 1);
    assert(defaultRoute.requests[0].partIndex == 0);
    assert(defaultRoute.requests[0].programNumberOneBased == 1);
    assert(defaultRoute.requests[0].elementReserve == 2);
    assert(defaultRoute.requests[0].detuneTenthsHz == 0);

    assert(routing.applyXgParameterChange(xgPart(1, 0x04, {0x00})).applied());
    assert(routing.applyXgParameterChange(xgPart(1, 0x08, {0x42})).applied());
    assert(routing.applyXgParameterChange(xgPart(1, 0x0f, {60})).applied());
    assert(routing.applyXgParameterChange(xgPart(1, 0x10, {60})).applied());
    assert(routing.applyXgParameterChange(xgPart(1, 0x6d, {90})).applied());
    assert(routing.applyXgParameterChange(xgPart(1, 0x6e, {110})).applied());
    auto twoParts = routing.routeNoteOn(0, 60, 100);
    assert(twoParts.routed());
    assert(twoParts.requestCount == 2);
    assert(twoParts.requests[1].partIndex == 1);
    assert(twoParts.requests[1].outputNote == 62);
    assert(twoParts.requests[1].velocity == 100);
    assert(twoParts.requests[1].volume == 100);
    assert(twoParts.requests[1].rawParameters[0x08] == 0x42);
    auto belowVelocity = routing.routeNoteOn(0, 60, 89);
    assert(belowVelocity.requestCount == 1);
    auto aboveVelocity = routing.routeNoteOn(0, 60, 111);
    assert(aboveVelocity.requestCount == 1);

    assert(routing.applyXgParameterChange(xgPart(0, 0x35, {0x00})).applied());
    auto noteSwitchOff = routing.routeNoteOn(0, 60, 100);
    assert(noteSwitchOff.requestCount == 1);
    assert(noteSwitchOff.requests[0].partIndex == 1);
    assert(routing.applyXgParameterChange(xgPart(1, 0x04, {0x7f})).applied());
    assert(routing.routeNoteOn(0, 60, 100).status ==
           MultiPartNoteRouteStatus::NoMatchingParts);

    MultiModeState omni;
    assert(omni.applyXgParameterChange(xgPart(3, 0x04, {0x10})).applied());
    const auto omniRoute = omni.routeNoteOn(5, 64, 100);
    assert(omniRoute.routed());
    bool foundOmniPart = false;
    for (std::size_t i = 0; i < omniRoute.requestCount; ++i)
        foundOmniPart = foundOmniPart || omniRoute.requests[i].partIndex == 3;
    assert(foundOmniPart);

    const auto drumRoute = routing.routeNoteOn(9, 60, 100);
    assert(drumRoute.status == MultiPartNoteRouteStatus::NoMatchingParts);
    assert(drumRoute.unsupportedPartModeCount == 1);
    assert(routing.routeNoteOn(16, 60, 100).status ==
           MultiPartNoteRouteStatus::InvalidMidiChannel);
    assert(routing.routeNoteOn(0, 128, 100).status ==
           MultiPartNoteRouteStatus::InvalidNote);
    assert(routing.routeNoteOn(0, 60, 0).status ==
           MultiPartNoteRouteStatus::InvalidVelocity);

    MultiModeState shiftedOutOfRange;
    assert(shiftedOutOfRange.applyXgParameterChange(xgPart(0, 0x08, {0x28})).applied());
    const auto underflowRoute = shiftedOutOfRange.routeNoteOn(0, 0, 100);
    assert(underflowRoute.status == MultiPartNoteRouteStatus::NoMatchingParts);
    assert(underflowRoute.shiftedOutOfRangeCount == 1);

    // XG System On resets the complete 16-part state to documented defaults.
    SysExMessage xgSystemOn;
    xgSystemOn.bytes = {0xf0, 0x43, 0x10, 0x4c, 0x00, 0x00, 0x7e, 0x00, 0xf7};
    const auto reset = multi.applyXgParameterChange(xgSystemOn);
    assert(reset.applied());
    assert(reset.parameterOffset == 0x7e);
    assert(multi.findPart(0)->bankMsb() == 0x00);
    assert(multi.findPart(0)->volume() == 0x64);
    assert(multi.findPart(0)->receivesNoteMessages());
    assert(multi.findPart(0)->velocityLimitLow() == 1);
    assert(multi.findPart(0)->velocityLimitHigh() == 127);
    assert(multi.findPart(0)->extendedRaw()[0x41 - 0x30] == 0x40);
    assert(multi.findPart(9)->bankMsb() == 0x7f);
    assert(multi.findPart(9)->partModeRaw() == 0x01);

    // CS1x exposes two XG Drum Setups. Each setup stores independent
    // 16-byte records for MIDI notes 0D..5B; missing base-kit values remain
    // absent rather than being replaced with synthetic XG Drum1 bytes.
    MultiModeState drumState;
    assert(!drumState.drumSetups().hasValue(0, 60, 0x00));
    assert(!drumState.drumSetups().hasValue(1, 60, 0x02));
    assert(drumState.drumSetups().noteData(0, 60) != nullptr);
    assert(drumState.drumSetups().noteData(0, 0x0c) == nullptr);
    assert(drumState.drumSetups().noteData(0, 0x0d) != nullptr);
    assert(drumState.drumSetups().noteData(2, 60) == nullptr);
    assert(!drumState.drumSetups().hasValue(0, 0x0c, 0x00));

    const auto drumPitch = drumState.applyXgParameterChange(
        xgDrumSetup(0, 60, 0x00, {0x42, 0x41}));
    assert(drumPitch.applied() && drumPitch.partIndex == 0);
    assert(drumPitch.parameterOffset == 0x00 && drumPitch.bytesWritten == 2);
    assert(drumState.drumSetups().value(0, 60, 0x00) == 0x42);
    assert(drumState.drumSetups().value(0, 60, 0x01) == 0x41);
    assert(drumState.drumSetups().hasValue(0, 60, 0x00));
    assert(!drumState.drumSetups().hasValue(1, 60, 0x00));

    assert(drumState.applyXgParameterChange(
        xgDrumSetup(1, 36, 0x02, {100, 12, 64, 30, 40, 50, 0x01, 0x01, 0x00})).applied());
    assert(drumState.drumSetups().value(1, 36, 0x02) == 100);
    assert(drumState.drumSetups().value(1, 36, 0x08) == 0x01);
    assert(drumState.drumSetups().value(1, 36, 0x09) == 0x01);
    assert(drumState.drumSetups().value(1, 36, 0x0a) == 0x00);

    // MIDI notes 0D and 5B are valid; 0C and 5C are outside the Drum Setup map.
    assert(drumState.applyXgParameterChange(
        xgDrumSetup(0, 0x0d, 0x0b, {0x40})).applied());
    assert(drumState.applyXgParameterChange(
        xgDrumSetup(0, 0x0c, 0x0b, {0x40})).status ==
        MultiPartUpdateStatus::InvalidValue);
    assert(drumState.applyXgParameterChange(
        xgDrumSetup(0, 0x5b, 0x0f, {0x40})).applied());
    assert(drumState.applyXgParameterChange(
        xgDrumSetup(0, 0x5c, 0x00, {0x40})).status ==
        MultiPartUpdateStatus::InvalidValue);
    assert(drumState.applyXgParameterChange(
        xgDrumSetup(2, 60, 0x00, {0x40})).status ==
        MultiPartUpdateStatus::UnsupportedAddress);

    // Key Assign, Receive Note Off and Receive Note On are Boolean fields.
    const auto beforeBadDrum = *drumState.drumSetups().noteData(0, 60);
    assert(drumState.applyXgParameterChange(
        xgDrumSetup(0, 60, 0x08, {0x02})).status ==
        MultiPartUpdateStatus::InvalidValue);
    assert(drumState.applyXgParameterChange(
        xgDrumSetup(0, 60, 0x09, {0x00,0x02})).status ==
        MultiPartUpdateStatus::InvalidValue);
    assert(drumState.applyXgParameterChange(
        xgDrumSetup(0, 60, 0x10, {0x00})).status ==
        MultiPartUpdateStatus::InvalidLength);
    assert(drumState.applyXgParameterChange(
        xgDrumSetup(0, 60, 0x0f, {0x80})).status ==
        MultiPartUpdateStatus::InvalidValue);
    assert(*drumState.drumSetups().noteData(0, 60) == beforeBadDrum);

    std::array<std::uint8_t, XgDrumSetupState::parameterCount> drumRecord{{
        0x41,0x42,100,12,64,30,40,50,1,1,0,0x20,0x21,0x22,0x23,0x24
    }};
    const auto drumBulk = drumState.applyXgBulkDump(xgDrumBulk(1, 38, drumRecord));
    assert(drumBulk.applied());
    assert(drumBulk.partIndex == 1 && drumBulk.parameterOffset == 38);
    assert(drumBulk.bytesWritten == XgDrumSetupState::parameterCount);
    assert(drumState.drumSetups().value(1, 38, 0x0e) == 0x23);
    assert(drumState.drumSetups().value(1, 38, 0x0f) == 0x24);

    const auto beforeBadDrumBulk = *drumState.drumSetups().noteData(1, 38);
    auto badDrumChecksum = xgDrumBulk(1, 38, drumRecord);
    badDrumChecksum.bytes[12] ^= 1;
    assert(drumState.applyXgBulkDump(badDrumChecksum).status ==
           MultiPartUpdateStatus::InvalidChecksum);
    assert(drumState.applyXgBulkDump(xgDrumBulk(1, 38, drumRecord)).applied());
    auto badDrumSetupNote = xgDrumBulk(1, 0x5c, drumRecord);
    assert(drumState.applyXgBulkDump(badDrumSetupNote).status ==
           MultiPartUpdateStatus::InvalidValue);
    auto badLowDrumSetupNote = xgDrumBulk(1, 0x0c, drumRecord);
    assert(drumState.applyXgBulkDump(badLowDrumSetupNote).status ==
           MultiPartUpdateStatus::InvalidValue);
    auto badDrumSetupOffset = xgDrumBulk(1, 38, drumRecord);
    badDrumSetupOffset.bytes[8] = 0x01;
    assert(drumState.applyXgBulkDump(badDrumSetupOffset).status ==
           MultiPartUpdateStatus::UnsupportedAddress);
    assert(*drumState.drumSetups().noteData(1, 38) == beforeBadDrumBulk);

    // Drum Setup Reset is scoped: resetting setup 1 does not erase setup 2.
    SysExMessage resetDrumSetup1;
    resetDrumSetup1.bytes = {0xf0,0x43,0x10,0x4c,0x00,0x00,0x7d,0x00,0xf7};
    assert(drumState.applyXgParameterChange(resetDrumSetup1).applied());
    assert(!drumState.drumSetups().hasValue(0, 60, 0x00));
    assert(drumState.drumSetups().hasValue(1, 38, 0x02));
    SysExMessage resetDrumSetupInvalid;
    resetDrumSetupInvalid.bytes = {0xf0,0x43,0x10,0x4c,0x00,0x00,0x7d,0x02,0xf7};
    assert(drumState.applyXgParameterChange(resetDrumSetupInvalid).status ==
           MultiPartUpdateStatus::InvalidValue);

    // XG System On and All Parameter Reset clear both drum setups.
    SysExMessage resetAllParameters;
    resetAllParameters.bytes = {0xf0,0x43,0x10,0x4c,0x00,0x00,0x7f,0x00,0xf7};
    assert(drumState.applyXgParameterChange(resetAllParameters).applied());
    assert(!drumState.drumSetups().hasValue(1, 38, 0x02));

    // CS1x note-addressed Drum NRPNs (MSB 14..1F, LSB = MIDI note)
    // write the existing per-key Drum1/Drum2 override records. The parameter
    // addresses come directly from the CS1x Owner's Manual table.
    MultiModeState drumNrpn;
    assert(drumNrpn.applyXgParameterChange(xgPart(9, 0x04, {0x09})).applied());
    assert(drumNrpn.applyXgParameterChange(xgPart(9, 0x07, {0x02})).applied()); // Drum1 -> Setup 0
    assert(drumNrpn.applyXgParameterChange(xgPart(9, 0x35, {0x01})).applied());
    assert(drumNrpn.applyXgParameterChange(xgPart(9, 0x37, {0x01})).applied()); // Rcv NRPN
    assert(drumNrpn.applyXgParameterChange(xgPart(9, 0x33, {0x00})).applied()); // general Rcv CC off

    const std::array<std::array<std::uint8_t, 2>, 11> drumNrpnMap{{
        {{0x14,0x0b}}, {{0x15,0x0c}}, {{0x16,0x0d}}, {{0x17,0x0e}},
        {{0x18,0x00}}, {{0x19,0x01}}, {{0x1a,0x02}}, {{0x1c,0x04}},
        {{0x1d,0x05}}, {{0x1e,0x06}}, {{0x1f,0x07}}
    }};
    for (const auto mapping : drumNrpnMap) {
        assert(drumNrpn.applyMidiControlChange(9, 99, mapping[0]).applied());
        assert(drumNrpn.applyMidiControlChange(9, 98, 36).applied());
        const auto drumDataEntry = drumNrpn.applyMidiControlChange(9, 6, 0x55);
        assert(drumDataEntry.applied());
        assert(drumDataEntry.updatedPartCount == 1);
        assert(drumDataEntry.updatedDrumNoteCount == 1);
        assert(drumNrpn.drumSetups().hasValue(0, 36, mapping[1]));
        assert(drumNrpn.drumSetups().value(0, 36, mapping[1]) == 0x55);
    }
    // One Drum EG Decay NRPN updates both native per-key decay stages.
    assert(drumNrpn.drumSetups().value(0, 36, 0x0e) == 0x55);
    assert(drumNrpn.drumSetups().value(0, 36, 0x0f) == 0x55);

    // Data Increment/Decrement changes an explicitly configured drum field;
    // an absent per-key field is not assigned an invented kit default.
    assert(drumNrpn.applyMidiControlChange(9, 99, 0x18).applied());
    assert(drumNrpn.applyMidiControlChange(9, 98, 36).applied());
    assert(drumNrpn.applyMidiControlChange(9, 6, 0x50).applied());
    assert(drumNrpn.applyMidiControlChange(9, 96, 0x7f).applied());
    assert(drumNrpn.drumSetups().value(0, 36, 0x00) == 0x51);
    assert(drumNrpn.applyMidiControlChange(9, 97, 0x00).applied());
    assert(drumNrpn.drumSetups().value(0, 36, 0x00) == 0x50);
    assert(drumNrpn.applyMidiControlChange(9, 38, 0x7f).applied());
    assert(drumNrpn.drumSetups().value(0, 36, 0x00) == 0x50);

    // Drum NRPN LSB is a note number, not a general parameter index. The
    // CS1x-supported per-key note range remains 0D..5B.
    assert(drumNrpn.applyMidiControlChange(9, 99, 0x14).applied());
    assert(drumNrpn.applyMidiControlChange(9, 98, 0x0c).applied());
    assert(drumNrpn.applyMidiControlChange(9, 6, 0x40).status ==
           MultiPartMidiUpdateStatus::InvalidValue);

    // Drum2 uses its own NRPN setup and remains isolated from Drum1.
    assert(drumNrpn.applyXgParameterChange(xgPart(10, 0x04, {0x0a})).applied());
    assert(drumNrpn.applyXgParameterChange(xgPart(10, 0x07, {0x03})).applied()); // Drum2 -> Setup 1
    assert(drumNrpn.applyMidiControlChange(10, 99, 0x1f).applied());
    assert(drumNrpn.applyMidiControlChange(10, 98, 38).applied());
    const auto drum2Variation = drumNrpn.applyMidiControlChange(10, 6, 0x62);
    assert(drum2Variation.applied());
    assert(drum2Variation.updatedDrumNoteCount == 1);
    assert(drumNrpn.drumSetups().value(1, 38, 0x07) == 0x62);
    assert(!drumNrpn.drumSetups().hasValue(0, 38, 0x07));

    // Rcv NRPN on the Drum Part gates its own drum-note parameter family.
    assert(drumNrpn.applyXgParameterChange(xgPart(9, 0x37, {0x00})).applied());
    assert(drumNrpn.applyMidiControlChange(9, 99, 0x14).status ==
           MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch);
    assert(drumNrpn.applyMidiControlChange(9, 98, 36).status ==
           MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch);
    assert(drumNrpn.applyMidiControlChange(9, 6, 0x40).status ==
           MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch);
    assert(drumNrpn.drumSetups().value(0, 36, 0x0b) == 0x55);
    assert(drumNrpn.drumSetups().value(0, 36, 0x0c) == 0x55);

    // The new Drum NRPN values are surfaced by the existing Drum note router.
    assert(drumNrpn.applyXgParameterChange(
        xgDrumSetup(0, 36, 0x0a, {0x01})).applied());
    const auto drumNrpnRoute = drumNrpn.routeDrumNoteOn(9, 36, 100);
    assert(drumNrpnRoute.routed() && drumNrpnRoute.requestCount == 1);
    assert(drumNrpnRoute.requests[0].setupIndex == 0);
    assert(drumNrpnRoute.requests[0].parameterPresent[0x0b]);
    assert(drumNrpnRoute.requests[0].parameterOverrides[0x0b] == 0x55);
    assert(drumNrpnRoute.requests[0].parameterPresent[0x00]);
    assert(drumNrpnRoute.requests[0].parameterOverrides[0x00] == 0x50);

    // Drum1 / Drum2 note routing is independent of the melodic voice
    // router. Part mode 2 selects Drum Setup 1; mode 3 selects Setup 2.
    MultiModeState drumRouting;
    assert(drumRouting.applyXgParameterChange(xgPart(0, 0x04, {0x00})).applied());
    assert(drumRouting.applyXgParameterChange(xgPart(0, 0x07, {0x02})).applied());
    assert(drumRouting.applyXgParameterChange(xgPart(0, 0x01, {0x7f})).applied());
    assert(drumRouting.applyXgParameterChange(xgPart(0, 0x02, {0x07})).applied());
    assert(drumRouting.applyXgParameterChange(xgPart(0, 0x03, {0x03})).applied());
    assert(drumRouting.applyXgParameterChange(xgPart(0, 0x0b, {0x66})).applied());
    assert(drumRouting.applyXgParameterChange(xgPart(0, 0x0e, {0x20})).applied());
    assert(drumRouting.applyXgParameterChange(xgPart(1, 0x04, {0x00})).applied());
    assert(drumRouting.applyXgParameterChange(xgPart(1, 0x07, {0x03})).applied());
    assert(drumRouting.applyXgParameterChange(xgPart(1, 0x01, {0x7f})).applied());
    assert(drumRouting.applyXgParameterChange(xgPart(1, 0x02, {0x01})).applied());
    assert(drumRouting.applyXgParameterChange(xgPart(1, 0x03, {0x09})).applied());
    assert(drumRouting.applyXgParameterChange(xgPart(2, 0x04, {0x00})).applied());
    assert(drumRouting.applyXgParameterChange(xgPart(2, 0x07, {0x01})).applied()); // Drum Thru

    // Explicit Setup 1 Receive Note On off excludes only Part 1. Setup 2
    // still routes the same input key and preserves its own parameters.
    assert(drumRouting.applyXgParameterChange(
        xgDrumSetup(0, 38, 0x08, {0x01})).applied()); // Key Assign
    assert(drumRouting.applyXgParameterChange(
        xgDrumSetup(0, 38, 0x0a, {0x00})).applied()); // Rcv Note On off
    assert(drumRouting.applyXgParameterChange(
        xgDrumSetup(0, 38, 0x09, {0x01})).applied()); // Rcv Note Off on
    assert(drumRouting.applyXgParameterChange(
        xgDrumSetup(1, 38, 0x08, {0x00})).applied()); // Key Assign off
    assert(drumRouting.applyXgParameterChange(
        xgDrumSetup(1, 38, 0x09, {0x00})).applied()); // Rcv Note Off off
    assert(drumRouting.applyXgParameterChange(
        xgDrumSetup(1, 38, 0x0a, {0x01})).applied()); // Rcv Note On on
    assert(drumRouting.applyXgParameterChange(
        xgPart(1, 0x0c, {0x20})).applied()); // Part velocity depth = 32

    const auto drumOneOff = drumRouting.routeDrumNoteOn(0, 38, 100);
    assert(drumOneOff.routed());
    assert(drumOneOff.requestCount == 1);
    assert(drumOneOff.skippedByDrumReceiveSwitch == 1);
    assert(drumOneOff.skippedNonDrumParts == 1);
    assert(drumOneOff.requests[0].partIndex == 1);
    assert(drumOneOff.requests[0].setupIndex == 1);
    assert(drumOneOff.requests[0].inputNote == 38);
    assert(drumOneOff.requests[0].bankMsb == 0x7f);
    assert(drumOneOff.requests[0].bankLsb == 0x01);
    assert(drumOneOff.requests[0].programNumberRaw == 0x09);
    assert(drumOneOff.requests[0].programNumberOneBased == 10);
    assert(drumOneOff.requests[0].partVolume == 100);
    assert(drumOneOff.requests[0].partPanRaw == 0x40);
    assert(drumOneOff.requests[0].receivedVelocity == 100);
    assert(drumOneOff.requests[0].outputVelocity == 50);
    assert(drumOneOff.requests[0].parameterPresent[0x08]);
    assert(drumOneOff.requests[0].parameterOverrides[0x08] == 0);
    assert(!drumOneOff.requests[0].keyAssignEnabled());
    assert(drumOneOff.requests[0].receivesNoteOn());
    assert(!drumOneOff.requests[0].receivesNoteOff());

    const auto drumOff = drumRouting.routeDrumNoteOff(0, 38);
    assert(drumOff.routed());
    assert(drumOff.requestCount == 1);
    assert(drumOff.requests[0].partIndex == 0);
    assert(drumOff.requests[0].setupIndex == 0);
    assert(drumOff.requests[0].receivesNoteOff());
    assert(!drumOff.requests[0].receivesNoteOn());

    // Turning Setup 1 Receive Note On back on admits both drum Parts, but
    // the mode=Drum Thru Part remains outside the internal drum voice route.
    assert(drumRouting.applyXgParameterChange(
        xgDrumSetup(0, 38, 0x0a, {0x01})).applied());
    const auto bothDrums = drumRouting.routeDrumNoteOn(0, 38, 100);
    assert(bothDrums.routed() && bothDrums.requestCount == 2);
    assert(bothDrums.requests[0].partIndex == 0);
    assert(bothDrums.requests[0].setupIndex == 0);
    assert(bothDrums.requests[0].programNumberOneBased == 4);
    assert(bothDrums.requests[0].partVolume == 0x66);
    assert(bothDrums.requests[0].partPanRaw == 0x20);
    assert(bothDrums.requests[1].partIndex == 1);
    assert(bothDrums.requests[1].setupIndex == 1);
    assert(bothDrums.requests[1].programNumberOneBased == 10);
    assert(bothDrums.requests[0].outputVelocity == 100);
    assert(bothDrums.requests[1].outputVelocity == 50);

    // Per-Part Receive Note Message and receive-channel match are applied
    // before any Drum Setup lookup.
    assert(drumRouting.applyXgParameterChange(xgPart(0, 0x35, {0x00})).applied());
    const auto noteMessageOff = drumRouting.routeDrumNoteOn(0, 38, 100);
    assert(noteMessageOff.requestCount == 1);
    assert(noteMessageOff.requests[0].partIndex == 1);
    assert(noteMessageOff.skippedByReceiveNoteMessage == 1);
    assert(drumRouting.routeDrumNoteOn(1, 38, 100).status ==
           XgDrumNoteRouteStatus::NoMatchingParts);
    assert(drumRouting.routeDrumNoteOn(0, 0x0c, 100).status ==
           XgDrumNoteRouteStatus::InvalidNote);
    assert(drumRouting.routeDrumNoteOn(0, 0x5c, 100).status ==
           XgDrumNoteRouteStatus::InvalidNote);
    assert(drumRouting.routeDrumNoteOn(16, 38, 100).status ==
           XgDrumNoteRouteStatus::InvalidMidiChannel);
    assert(drumRouting.routeDrumNoteOn(0, 38, 0).status ==
           XgDrumNoteRouteStatus::InvalidVelocity);
    assert(drumRouting.routeDrumNoteOff(0, 0x0c).status ==
           XgDrumNoteRouteStatus::InvalidNote);

    // With no per-note override, Receive Note On/Off defaults are unknown,
    // so the router carries an unconfigured request rather than treating it
    // as a false switch. The underlying XG Drum voice map will supply defaults.
    MultiModeState drumDefaultsUnknown;
    assert(drumDefaultsUnknown.applyXgParameterChange(
        xgPart(0, 0x04, {0x00})).applied());
    assert(drumDefaultsUnknown.applyXgParameterChange(
        xgPart(0, 0x07, {0x02})).applied());
    const auto unknownDrumDefault = drumDefaultsUnknown.routeDrumNoteOn(
        0, 60, 100);
    assert(unknownDrumDefault.routed());
    assert(unknownDrumDefault.requestCount == 1);
    assert(!unknownDrumDefault.requests[0].parameterPresent[0x0a]);
    assert(unknownDrumDefault.requests[0].receivesNoteOn());
    assert(!unknownDrumDefault.requests[0].parameterPresent[0x09]);
    assert(unknownDrumDefault.requests[0].receivesNoteOff());

    // XG EFFECT1 is global at 02 01 xx. Its defaults include known
    // type/return/pan/routing fields, while algorithm-specific parameter
    // defaults stay absent until supplied by an effect parameter change/dump.
    MultiModeState effectState;
    const auto& defaultEffects = effectState.effect1();
    assert(defaultEffects.hasValue(0x00) && defaultEffects.value(0x00) == 0x01);
    assert(defaultEffects.hasValue(0x01) && defaultEffects.value(0x01) == 0x00);
    assert(defaultEffects.hasValue(0x0c) && defaultEffects.value(0x0c) == 0x60);
    assert(defaultEffects.hasValue(0x0d) && defaultEffects.value(0x0d) == 0x40);
    assert(!defaultEffects.hasValue(0x02)); // Reverb algorithm parameter default is type-dependent
    assert(defaultEffects.hasValue(0x20) && defaultEffects.value(0x20) == 0x41);
    assert(defaultEffects.hasValue(0x2e) && defaultEffects.value(0x2e) == 0x00);
    assert(defaultEffects.hasValue(0x40) && defaultEffects.value(0x40) == 0x05);
    assert(defaultEffects.hasValue(0x5b) && defaultEffects.value(0x5b) == 0x7f);
    assert(defaultEffects.typeName(XgEffectSlot::Reverb) == "Hall1");
    assert(defaultEffects.typeName(XgEffectSlot::Chorus) == "Chorus1");
    assert(defaultEffects.typeName(XgEffectSlot::Variation) == "Delay L,C,R");
    assert(xgEffectTypeName(XgEffectSlot::Reverb, 0x02, 0x02) == "Room3");
    assert(xgEffectTypeName(XgEffectSlot::Reverb, 0x05, 0x00) == "No Effect");
    assert(xgEffectTypeName(XgEffectSlot::Reverb, 0x7f, 0x00) == "No Effect");
    assert(xgEffectTypeName(XgEffectSlot::Reverb, 0x7f, 0x01).empty());
    assert(xgEffectTypeName(XgEffectSlot::Chorus, 0x42, 0x08) == "Celeste");
    assert(xgEffectTypeName(XgEffectSlot::Chorus, 0x43, 0x08) == "Flanger3");
    assert(xgEffectTypeName(XgEffectSlot::Chorus, 0x40, 0x00) == "No Effect");
    assert(xgEffectTypeName(XgEffectSlot::Chorus, 0x7f, 0x00) == "No Effect");
    assert(xgEffectTypeName(XgEffectSlot::Chorus, 0x7f, 0x01).empty());
    assert(xgEffectTypeName(XgEffectSlot::Variation, 0x20, 0x00) ==
           "No Effect (system) / THRU (insertion)");
    assert(xgEffectTypeName(XgEffectSlot::Variation, 0x4a, 0x00) == "Overdrive");
    assert(xgEffectTypeName(XgEffectSlot::Variation, 0x40, 0x00) == "THRU");
    assert(xgEffectTypeName(XgEffectSlot::Variation, 0x7f, 0x00) == "THRU");
    assert(xgEffectTypeName(XgEffectSlot::Variation, 0x7f, 0x7f).empty());

    // Reverb: type is a two-byte parameter, followed by ten main parameters,
    // return/pan, then a separate six-byte block for parameters 11..16.
    assert(effectState.applyXgParameterChange(
        xgEffect(0x00, {0x0d, 0x00})).applied());
    const auto reverbParams = effectState.applyXgParameterChange(
        xgEffect(0x02, {1,2,3,4,5,6,7,8,9,10,0x60,0x41}));
    assert(reverbParams.applied() && reverbParams.bytesWritten == 12);
    assert(effectState.effect1().value(0x02) == 1);
    assert(effectState.effect1().value(0x0b) == 10);
    assert(effectState.effect1().value(0x0c) == 0x60);
    assert(effectState.effect1().value(0x0d) == 0x41);
    assert(effectState.applyXgParameterChange(
        xgEffect(0x10, {11,12,13,14,15,16})).applied());
    assert(effectState.effect1().value(0x15) == 16);

    // Chorus: ten main parameters, return, pan and Chorus->Reverb send;
    // parameters 11..16 live in the separate 30..35 block.
    assert(effectState.applyXgParameterChange(
        xgEffect(0x20, {0x41,0x00})).applied());
    assert(effectState.applyXgParameterChange(
        xgEffect(0x22, {10,20,30,40,50,60,70,80,90,100,0x60,0x40,0x20})).applied());
    assert(effectState.effect1().value(0x2a) == 90);
    assert(effectState.effect1().value(0x2b) == 100);
    assert(effectState.effect1().value(0x2c) == 0x60);
    assert(effectState.effect1().value(0x2d) == 0x40);
    assert(effectState.effect1().value(0x2e) == 0x20);
    assert(effectState.applyXgParameterChange(
        xgEffect(0x30, {0x11,0x12,0x13,0x14,0x15,0x16})).applied());
    assert(effectState.effect1().value(0x35) == 0x16);

    // Variation: type + ten 14-bit parameter pairs, then return, pan,
    // sends, insertion/system connection, part assignment and control depths.
    assert(effectState.applyXgParameterChange(
        xgEffect(0x40, {0x05,0x00})).applied());
    assert(effectState.applyXgParameterChange(
        xgEffect(0x42, {
            0x00,0x01, 0x00,0x02, 0x00,0x03, 0x00,0x04, 0x00,0x05,
            0x00,0x06, 0x00,0x07, 0x00,0x08, 0x00,0x09, 0x00,0x0a
        })).applied());
    assert(effectState.effect1().value(0x42) == 0);
    assert(effectState.effect1().value(0x43) == 1);
    assert(effectState.effect1().value(0x54) == 0);
    assert(effectState.effect1().value(0x55) == 0x0a);
    assert(effectState.applyXgParameterChange(
        xgEffect(0x56, {
            0x60,0x40,0x10,0x20,0x01,0x03,
            0x40,0x41,0x42,0x43,0x44
        })).applied());
    assert(effectState.effect1().value(0x56) == 0x60);
    assert(effectState.effect1().value(0x57) == 0x40);
    assert(effectState.effect1().value(0x58) == 0x10);
    assert(effectState.effect1().value(0x59) == 0x20);
    assert(effectState.effect1().value(0x5a) == 0x01);
    assert(effectState.effect1().value(0x5b) == 0x03);
    assert(effectState.effect1().value(0x60) == 0x44);
    assert(effectState.applyXgParameterChange(
        xgEffect(0x70, {0x21,0x22,0x23,0x24,0x25,0x26})).applied());
    assert(effectState.effect1().value(0x75) == 0x26);

    // XG Bulk Dump carries each Effect1 data group as an independent
    // block with its own byte count, address and checksum.
    MultiModeState bulkEffects;
    const auto reverbBulk = bulkEffects.applyXgBulkDump(xgEffectBulk(
        0x00, {
            0x01,0x00, 1,2,3,4,5,6,7,8,9,10, 0x60,0x40
        }));
    assert(reverbBulk.applied());
    assert(reverbBulk.parameterOffset == 0x00);
    assert(reverbBulk.bytesWritten == 0x0e);
    assert(bulkEffects.effect1().typeName(XgEffectSlot::Reverb) == "Hall1");
    assert(bulkEffects.effect1().value(0x0b) == 10);
    assert(bulkEffects.effect1().value(0x0c) == 0x60);
    assert(bulkEffects.effect1().value(0x0d) == 0x40);
    assert(bulkEffects.applyXgBulkDump(xgEffectBulk(
        0x10, {11,12,13,14,15,16})).applied());
    assert(bulkEffects.effect1().value(0x15) == 16);

    const auto chorusBulk = bulkEffects.applyXgBulkDump(xgEffectBulk(
        0x20, {
            0x41,0x00, 10,20,30,40,50,60,70,80,90,100,
            0x60,0x40,0x20
        }));
    assert(chorusBulk.applied());
    assert(chorusBulk.bytesWritten == 0x0f);
    assert(bulkEffects.effect1().typeName(XgEffectSlot::Chorus) == "Chorus1");
    assert(bulkEffects.effect1().value(0x2b) == 100);
    assert(bulkEffects.effect1().value(0x2e) == 0x20);
    assert(bulkEffects.applyXgBulkDump(xgEffectBulk(
        0x30, {0x11,0x12,0x13,0x14,0x15,0x16})).applied());
    assert(bulkEffects.effect1().value(0x35) == 0x16);

    const auto variationBulk = bulkEffects.applyXgBulkDump(xgEffectBulk(
        0x40, {
            0x05,0x00,
            0x00,0x01, 0x00,0x02, 0x00,0x03, 0x00,0x04, 0x00,0x05,
            0x00,0x06, 0x00,0x07, 0x00,0x08, 0x00,0x09, 0x00,0x0a,
            0x60,0x40,0x10,0x20,0x01,0x03,0x40,0x41,0x42,0x43,0x44
        }));
    assert(variationBulk.applied());
    assert(variationBulk.bytesWritten == 0x21);
    assert(bulkEffects.effect1().typeName(XgEffectSlot::Variation) == "Delay L,C,R");
    assert(bulkEffects.effect1().value(0x43) == 0x01);
    assert(bulkEffects.effect1().value(0x55) == 0x0a);
    assert(bulkEffects.effect1().value(0x5a) == 0x01);
    assert(bulkEffects.effect1().value(0x5b) == 0x03);
    assert(bulkEffects.applyXgBulkDump(xgEffectBulk(
        0x70, {0x21,0x22,0x23,0x24,0x25,0x26})).applied());
    assert(bulkEffects.effect1().value(0x75) == 0x26);

    // All six exact block sizes are mandatory. A bad checksum, unsupported
    // address, 7-bit violation or truncated two-byte pair is atomic.
    const auto beforeBadBulk = bulkEffects.effect1().raw();
    auto badEffectBulkChecksum = xgEffectBulk(0x00, {
        0x01,0x00, 1,2,3,4,5,6,7,8,9,10, 0x60,0x40
    });
    badEffectBulkChecksum.bytes[12] ^= 0x01;
    assert(bulkEffects.applyXgBulkDump(badEffectBulkChecksum).status ==
           MultiPartUpdateStatus::InvalidChecksum);
    assert(bulkEffects.applyXgBulkDump(xgEffectBulk(
        0x00, {0x01,0x00})).status == MultiPartUpdateStatus::InvalidLength);
    assert(bulkEffects.applyXgBulkDump(xgEffectBulk(
        0x0e, {0x00})).status == MultiPartUpdateStatus::UnsupportedAddress);
    assert(bulkEffects.effect1().raw() == beforeBadBulk);

    auto badEffectBulkData = xgEffectBulk(0x20, {
        0x41,0x00, 10,20,30,40,50,60,70,80,90,100,0x60,0x40,0x20
    });
    badEffectBulkData.bytes[9] = 0x80;
    std::uint32_t invalidSum = 0;
    for (std::size_t i = 4; i + 2 < badEffectBulkData.bytes.size(); ++i)
        invalidSum += badEffectBulkData.bytes[i];
    badEffectBulkData.bytes[badEffectBulkData.bytes.size() - 2] =
        static_cast<std::uint8_t>((0U - invalidSum) & 0x7fU);
    assert(bulkEffects.applyXgBulkDump(badEffectBulkData).status ==
           MultiPartUpdateStatus::InvalidValue);
    assert(bulkEffects.effect1().raw() == beforeBadBulk);

    // Data List parameter sizes and reserved gaps are strict. Type/Variation
    // MSB+LSB pairs cannot be written as a lone byte or starting at the LSB.
    const auto beforeBadEffect = effectState.effect1().raw();
    assert(effectState.applyXgParameterChange(
        xgEffect(0x00, {0x01})).status == MultiPartUpdateStatus::InvalidLength);
    assert(effectState.applyXgParameterChange(
        xgEffect(0x01, {0x00})).status == MultiPartUpdateStatus::InvalidParameter);
    assert(effectState.applyXgParameterChange(
        xgEffect(0x43, {0x01})).status == MultiPartUpdateStatus::InvalidParameter);
    assert(effectState.applyXgParameterChange(
        xgEffect(0x0e, {0x00})).status == MultiPartUpdateStatus::InvalidParameter);
    assert(effectState.applyXgParameterChange(
        xgEffect(0x2f, {0x00})).status == MultiPartUpdateStatus::InvalidParameter);
    assert(effectState.applyXgParameterChange(
        xgEffect(0x61, {0x00})).status == MultiPartUpdateStatus::InvalidParameter);
    assert(effectState.applyXgParameterChange(
        xgEffect(0x75, {0x01,0x02})).status == MultiPartUpdateStatus::InvalidLength);
    assert(effectState.applyXgParameterChange(
        xgEffect(0x0d, {0x00})).status == MultiPartUpdateStatus::InvalidValue);
    assert(effectState.applyXgParameterChange(
        xgEffect(0x5a, {0x02})).status == MultiPartUpdateStatus::InvalidValue);
    assert(effectState.applyXgParameterChange(
        xgEffect(0x5b, {0x20})).status == MultiPartUpdateStatus::InvalidValue);
    assert(effectState.applyXgParameterChange(
        xgEffect(0x5c, {0x00})).status == MultiPartUpdateStatus::InvalidValue);
    assert(effectState.applyXgParameterChange(
        xgEffect(0x02, {0x80})).status == MultiPartUpdateStatus::InvalidValue);
    assert(effectState.effect1().raw() == beforeBadEffect);

    auto badEffectFamily = xgEffect(0x00, {0x01,0x00});
    badEffectFamily.bytes[5] = 0x02; // EFFECT base must be 02 01, not 02 02
    assert(effectState.applyXgParameterChange(badEffectFamily).status ==
           MultiPartUpdateStatus::UnsupportedAddress);

    // XG System On restores the documented global effect type/return/pan/
    // routing defaults and makes type-dependent parameters unknown again.
    SysExMessage effectSystemOn;
    effectSystemOn.bytes = {0xf0,0x43,0x10,0x4c,0x00,0x00,0x7e,0x00,0xf7};
    assert(effectState.applyXgParameterChange(
        xgEffect(0x0c, {0x11})).applied());
    assert(effectState.effect1().value(0x0c) == 0x11);
    assert(effectState.applyXgParameterChange(effectSystemOn).applied());
    assert(effectState.effect1().value(0x00) == 0x01);
    assert(effectState.effect1().value(0x20) == 0x41);
    assert(effectState.effect1().value(0x40) == 0x05);
    assert(effectState.effect1().value(0x0c) == 0x60);
    assert(!effectState.effect1().hasValue(0x02));
    assert(!effectState.effect1().hasValue(0x70));

    std::cout << "CS1x XG Multi Part tests passed.\n";
    return 0;
}
