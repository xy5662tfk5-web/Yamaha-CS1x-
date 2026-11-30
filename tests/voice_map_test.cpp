#include "cs1x/voice_map.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>

int main() {
    // PRE00: all 128 program numbers, with the official name catalog currently
    // transcribed for the complete first bank.
    auto pre00first = cs1x::resolveVoice(63, 0, 1);
    assert(pre00first.status == cs1x::VoiceResolveStatus::ResolvedWithName);
    assert(pre00first.bankLabel == "PRE00");
    assert(pre00first.bankGroup == "Preset Performance");
    assert(pre00first.categoryCode == "Dr");
    assert(pre00first.voiceName == "umTrx1 A");
    assert(pre00first.programNumber == 1 && pre00first.programChange == 0);

    auto pre00last = cs1x::resolveVoice(63, 0, 128);
    assert(pre00last.status == cs1x::VoiceResolveStatus::ResolvedWithName);
    assert(pre00last.voiceName == "Elctrc A");
    assert(pre00last.programChange == 127);

    // PRE01..PRE11 names/categories transcribed from the official Data List.
    auto pre01 = cs1x::resolveVoice(63, 1, 13);
    assert(pre01.status == cs1x::VoiceResolveStatus::ResolvedWithName);
    assert(pre01.bankLabel == "PRE01");
    assert(pre01.bankGroup == "Preset Performance");
    assert(pre01.categoryCode == "Sc");
    assert(pre01.voiceName == "Rezlne B");

    auto pre04 = cs1x::resolveVoice(63, 4, 65);
    assert(pre04.status == cs1x::VoiceResolveStatus::ResolvedWithName);
    assert(pre04.bankLabel == "PRE04");
    assert(pre04.bankGroup == "User Performance");
    assert(pre04.categoryCode == "Pf");
    assert(pre04.voiceName == "70'sClavA");

    auto pre08 = cs1x::resolveVoice(63, 8, 128);
    assert(pre08.status == cs1x::VoiceResolveStatus::ResolvedWithName);
    assert(pre08.bankLabel == "PRE08");
    assert(pre08.bankGroup == "Additions");
    assert(pre08.categoryCode == "Dr");
    assert(pre08.voiceName == "LfiAna A");

    auto pre11 = cs1x::resolveVoice(63, 11, 127);
    assert(pre11.status == cs1x::VoiceResolveStatus::ResolvedWithName);
    assert(pre11.bankLabel == "PRE11");
    assert(pre11.voiceName == "HipSet D");

    // Program cells left blank in Yamaha's table stay valid but unnamed.
    assert(cs1x::resolveVoice(63, 2, 65).status ==
           cs1x::VoiceResolveStatus::ValidBankNameNotCatalogued);

    // PRE12 is the six-entry performance drum-kit bank.
    const auto pre12first = cs1x::resolveVoice(63, 12, 1);
    const auto pre12last = cs1x::resolveVoice(63, 12, 6);
    assert(pre12first.status == cs1x::VoiceResolveStatus::ResolvedWithName);
    assert(pre12first.voiceName == "TechKt A");
    assert(pre12last.voiceName == "9o9Kit A");
    assert(cs1x::resolveVoice(63, 12, 7).status ==
           cs1x::VoiceResolveStatus::ProgramOutOfRange);

    // CS1x's published XG normal-bank list and SFX selector.
    for (const auto bank : {0,1,3,6,8,12,14,16,17,18,19,20,24,25,27,28,32,33,34,35,36,37,38,39,40,41,42,43,45,64,65,66,67,68,69,70,71,72,96,97,98,99,100,101})
        assert(cs1x::isCs1xXgNormalBank(static_cast<std::uint8_t>(bank)));
    assert(!cs1x::isCs1xXgNormalBank(2));
    assert(!cs1x::isCs1xXgNormalBank(127));

    const auto xgFirst = cs1x::resolveVoice(0, 0, 1);
    assert(xgFirst.kind == cs1x::VoiceBankKind::XgNormal);
    assert(xgFirst.status == cs1x::VoiceResolveStatus::ResolvedWithName);
    assert(xgFirst.categoryCode == "Piano" && xgFirst.voiceName == "GrandPno");
    assert(xgFirst.programChange == 0);
    const auto xgLast = cs1x::resolveVoice(0, 0, 128);
    assert(xgLast.status == cs1x::VoiceResolveStatus::ResolvedWithName);
    assert(xgLast.categoryCode == "Sound Effects" && xgLast.voiceName == "Gunshot");

    const auto xgAlt = cs1x::resolveVoice(0, 12, 40);
    assert(xgAlt.kind == cs1x::VoiceBankKind::XgNormal);
    assert(xgAlt.status == cs1x::VoiceResolveStatus::ResolvedWithName);
    assert(xgAlt.voiceName == "Seq Bass");
    assert(xgAlt.programChange == 39);
    const auto xgStillPending = cs1x::resolveVoice(0, 12, 113);
    assert(xgStillPending.status == cs1x::VoiceResolveStatus::ValidBankNameNotCatalogued);
    const auto sfx = cs1x::resolveVoice(64, 0, 3);
    assert(sfx.kind == cs1x::VoiceBankKind::XgSfx);
    assert(sfx.status == cs1x::VoiceResolveStatus::ValidBankNameNotCatalogued);

    assert(cs1x::resolveVoice(63, 13, 1).status == cs1x::VoiceResolveStatus::UnsupportedBank);
    assert(cs1x::resolveVoice(127, 0, 1).status == cs1x::VoiceResolveStatus::UnsupportedBank);

    std::cout << "CS1x Performance voice-bank catalog tests passed.\n";
    return 0;
}
