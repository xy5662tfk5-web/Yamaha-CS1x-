#include "cs1x/swp00_meg_effect_calibration.hpp"
#include "cs1x/swp00_voice_dispatcher.hpp"

#include "cs1x/awm2_sample_map.hpp"
#include "cs1x/awm2_voice_map.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <string>

int main() {
    using namespace cs1x;

    MultiModeState multi;
    XgEffect1State effect1 = multi.effect1();
    Swp00MegEffectImage image;
    image.control = 0xc0; // Reverb/Room-Stages native datapath (test fixture).
    for (std::size_t i = 0; i < image.offsetBytes.size(); ++i)
        image.offsetBytes[i] = static_cast<std::uint8_t>((i * 7U + 3U) & 0xffU);
    for (std::size_t i = 0; i < image.constantBytes.size(); ++i)
        image.constantBytes[i] = static_cast<std::uint8_t>((i * 13U + 5U) & 0xffU);

    Swp00MegEffectCalibration calibration;
    std::string error;

    assert(!calibration.addProfile(
        effect1, image, WaveMapEvidence::Hypothesis,
        "hypothesis-only effect mapping", &error));
    assert(!error.empty());
    assert(calibration.profileCount() == 0);

    assert(!calibration.addProfile(
        effect1, image, WaveMapEvidence::SchematicVerified,
        "schematic confirms register bus only", &error));
    assert(calibration.profileCount() == 0);

    assert(!calibration.addProfile(
        effect1, image, WaveMapEvidence::DumpVerified,
        "   ", &error));
    assert(calibration.profileCount() == 0);

    // This synthetic image verifies byte addressing and provenance gates only;
    // it is not an authentic Yamaha CS1x Effect1 coefficient capture.
    assert(calibration.addProfile(
        effect1, image, WaveMapEvidence::DumpVerified,
        "synthetic unit-test MEG image; not authentic CS1x coefficients", &error));
    assert(calibration.profileCount() == 1);
    assert(calibration.find(effect1) != nullptr);
    assert(calibration.sourceNote(effect1) ==
           "synthetic unit-test MEG image; not authentic CS1x coefficients");

    Swp00 swp;
    swp.write_register(0x180, 0xaa);
    swp.write_register(0x1ff, 0xbb);
    swp.write_register(0x200, 0xcc);
    swp.write_register(0x37f, 0xdd);
    swp.write_register(0x04, 0x00);

    assert(calibration.apply(effect1, swp, &error));
    assert(error.empty());
    assert(swp.read_register(0x04) == image.control);

    // The real host-facing entry point uses MultiModeState::effect1() and the
    // same exact calibration guard. No match must leave the running MEG alone.
    Awm2SampleMap samples;
    Awm2VoiceMap voices;
    Swp00WaveBusMap bus;
    Swp00VoiceDispatcher dispatcher(swp, voices, samples, bus);
    assert(dispatcher.applyMultiPartSystemEffect1(multi, calibration, &error));
    assert(swp.read_register(0x04) == image.control);
    const auto beforeDispatcherMismatch = swp.read_register(0x180 + 9);
    const std::uint8_t unknownParameter = 0x22;
    assert(multi.effect1().applyParameterChange(
        0x02, &unknownParameter, 1).applied());
    assert(!dispatcher.applyMultiPartSystemEffect1(multi, calibration, &error));
    assert(!error.empty());
    assert(swp.read_register(0x04) == image.control);
    assert(swp.read_register(0x180 + 9) == beforeDispatcherMismatch);

    for (std::size_t i : {std::size_t{0}, std::size_t{1},
                          std::size_t{62}, std::size_t{63},
                          std::size_t{126}, std::size_t{127}}) {
        assert(swp.read_register(static_cast<std::uint16_t>(0x180U + i)) ==
               image.offsetBytes[i]);
    }
    for (std::size_t i : {std::size_t{0}, std::size_t{1},
                          std::size_t{190}, std::size_t{191},
                          std::size_t{382}, std::size_t{383}}) {
        assert(swp.read_register(static_cast<std::uint16_t>(0x200U + i)) ==
               image.constantBytes[i]);
    }

    // Exact snapshot match includes presence state as well as the raw value.
    // Offset 0x02 starts absent and default raw zero; an explicit write of
    // zero leaves the bytes identical but makes the state different.
    XgEffect1State sameRawDifferentPresence = effect1;
    const std::uint8_t explicitZero = 0;
    assert(sameRawDifferentPresence.applyParameterChange(
        0x02, &explicitZero, 1).applied());
    assert(sameRawDifferentPresence.raw() == effect1.raw());
    assert(!effect1.hasValue(0x02));
    assert(sameRawDifferentPresence.hasValue(0x02));
    assert(calibration.find(sameRawDifferentPresence) == nullptr);

    const auto beforeMismatchControl = swp.read_register(0x04);
    const auto beforeMismatchOffset = swp.read_register(0x180);
    assert(!calibration.apply(sameRawDifferentPresence, swp, &error));
    assert(!error.empty());
    assert(swp.read_register(0x04) == beforeMismatchControl);
    assert(swp.read_register(0x180) == beforeMismatchOffset);

    // A real Effect1 edit changes the complete key and cannot reuse stale MEG
    // coefficients from the previous state.
    XgEffect1State changedEffect = effect1;
    const std::uint8_t changedReturn = 0x31;
    assert(changedEffect.applyParameterChange(
        0x0c, &changedReturn, 1).applied());
    assert(calibration.find(changedEffect) == nullptr);

    Swp00MegEffectImage changedImage = image;
    changedImage.control = 0x40;
    changedImage.offsetBytes[17] ^= 0x55;
    assert(calibration.addProfile(
        changedEffect, changedImage, WaveMapEvidence::DumpVerified,
        "synthetic changed-state MEG image; test fixture only", &error));
    assert(calibration.profileCount() == 2);
    assert(calibration.apply(changedEffect, swp, &error));
    assert(swp.read_register(0x04) == 0x40);
    assert(swp.read_register(0x180 + 17) == changedImage.offsetBytes[17]);

    // Replacing an identical key updates the record in-place, never creating
    // two ambiguous programs for the same Effect1 state.
    changedImage.control = 0x80;
    assert(calibration.addProfile(
        changedEffect, changedImage, WaveMapEvidence::DumpVerified,
        "replacement synthetic image", &error));
    assert(calibration.profileCount() == 2);
    assert(calibration.apply(changedEffect, swp, &error));
    assert(swp.read_register(0x04) == 0x80);

    calibration.clear();
    assert(calibration.profileCount() == 0);
    assert(calibration.find(effect1) == nullptr);
    assert(!calibration.apply(effect1, swp, &error));
    assert(swp.read_register(0x04) == 0x80);

    std::cout << "SWP00 MEG effect calibration tests passed.\n";
    return 0;
}
