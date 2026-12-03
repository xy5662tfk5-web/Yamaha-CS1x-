#include "cs1x/voice_map.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <string_view>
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
    assert(xgFirst.hasElementCount() && xgFirst.elementCount == 1);
    const auto xgGrand = cs1x::resolveVoice(0, 0, 3);
    assert(xgGrand.voiceName == "E.Grand");
    assert(xgGrand.elementCount == 2);

    constexpr std::array<std::uint8_t, 128> expectedBank0Elements{{
1, 1, 2, 2, 2, 2, 1, 2, 1, 1, 2, 1, 1, 1, 1, 1,
1, 1, 2, 2, 1, 2, 1, 2, 1, 1, 1, 1, 1, 1, 1, 1,
1, 1, 1, 1, 1, 1, 1, 2, 1, 1, 1, 1, 1, 1, 1, 1,
1, 1, 2, 2, 1, 1, 1, 2, 1, 1, 1, 1, 2, 1, 2, 1,
1, 1, 1, 1, 2, 1, 1, 1, 1, 1, 1, 1, 2, 2, 1, 1,
2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
2, 2, 2, 2, 2, 2, 2, 2, 1, 1, 1, 1, 1, 2, 1, 1,
2, 2, 2, 1, 1, 2, 1, 1, 2, 2, 2, 2, 1, 1, 1, 1
    }};
    std::size_t oneElementVoices = 0;
    std::size_t twoElementVoices = 0;
    for (std::size_t index = 0; index < expectedBank0Elements.size(); ++index) {
        const auto voice = cs1x::resolveVoice(
            0, 0, static_cast<std::uint8_t>(index + 1));
        assert(voice.status == cs1x::VoiceResolveStatus::ResolvedWithName);
        assert(voice.hasElementCount());
        assert(voice.elementCount == expectedBank0Elements[index]);
        if (voice.elementCount == 1) ++oneElementVoices;
        else if (voice.elementCount == 2) ++twoElementVoices;
        else assert(false);
    }
    assert(oneElementVoices == 76);
    assert(twoElementVoices == 52);

    // PRE and alternative banks remain unknown until their own EL columns
    // are transcribed; do not inherit an element count from Bank 0.
    assert(!cs1x::resolveVoice(63, 0, 1).hasElementCount());
    assert(!cs1x::resolveVoice(0, 1, 1).hasElementCount());

    const auto xgLast = cs1x::resolveVoice(0, 0, 128);
    assert(xgLast.status == cs1x::VoiceResolveStatus::ResolvedWithName);
    assert(xgLast.categoryCode == "Sound Effects" && xgLast.voiceName == "Gunshot");

    const auto xgAlt = cs1x::resolveVoice(0, 12, 40);
    assert(xgAlt.kind == cs1x::VoiceBankKind::XgNormal);
    assert(xgAlt.status == cs1x::VoiceResolveStatus::ResolvedWithName);
    assert(xgAlt.voiceName == "Seq Bass");
    assert(xgAlt.programChange == 39);
    // XG Bank 40 alternatives transcribed from the CS1x Data List.
    struct Bank40VoiceExpectation {
        std::uint8_t program;
        std::string_view category;
        std::string_view name;
    };
    constexpr std::array<Bank40VoiceExpectation, 28> bank40Voices{{
        {1, "Piano", "PianoStr"},
        {3, "Piano", "ElGrPno1"},
        {5, "Piano", "HardEl.P"},
        {6, "Piano", "DX Phase"},
        {17, "Organ", "16+2'2/3"},
        {20, "Organ", "NotreDam"},
        {21, "Organ", "Puff Org"},
        {25, "Guitar", "Nyln&Stl"},
        {29, "Guitar", "FunkGtr"},
        {31, "Guitar", "FeedbkGt"},
        {33, "Bass", "JazzRthm"},
        {34, "Bass", "Ba&DstEG"},
        {39, "Bass", "TeknoBa"},
        {40, "Bass", "ModulrBa"},
        {45, "Strings", "Susp Str"},
        {47, "Strings", "YangChin"},
        {49, "Ensemble", "Orchestr"},
        {50, "Ensemble", "Warm Str"},
        {53, "Ensemble", "ChoirStr"},
        {55, "Ensemble", "SynVox2"},
        {57, "Brass", "WarmTrp"},
        {62, "Brass", "BrssSec2"},
        {64, "Brass", "SynBras4"},
        {66, "Reed", "Sax Sect"},
        {67, "Reed", "BrthTnSx"},
        {82, "Synth Lead", "PulseSaw"},
        {99, "Synth Effects", "GlockChi"},
        {100, "Synth Effects", "NylonEP"},
    }};
    for (const auto& expected : bank40Voices) {
        const auto voice = cs1x::resolveVoice(0, 40, expected.program);
        assert(voice.kind == cs1x::VoiceBankKind::XgNormal);
        assert(voice.status == cs1x::VoiceResolveStatus::ResolvedWithName);
        assert(voice.categoryCode == expected.category);
        assert(voice.voiceName == expected.name);
    }

    const auto jarreChoir = cs1x::resolveVoice(0, 40, 53);
    assert(jarreChoir.status == cs1x::VoiceResolveStatus::ResolvedWithName);
    assert(jarreChoir.voiceName == "ChoirStr");
    assert(jarreChoir.programChange == 52);

    // Unpopulated Data List cells stay unresolved rather than inheriting a guessed name.
    assert(cs1x::resolveVoice(0, 40, 54).status ==
           cs1x::VoiceResolveStatus::ValidBankNameNotCatalogued);
    assert(cs1x::resolveVoice(0, 1, 54).status ==
           cs1x::VoiceResolveStatus::ValidBankNameNotCatalogued);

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
