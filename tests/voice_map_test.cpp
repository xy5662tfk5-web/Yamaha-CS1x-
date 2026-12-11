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

    // Factory Preset bank voice selectors omitted from the earlier transcription.
    // These entries are listed in Yamaha CS1x Data List pp.12-13 and are used
    // by active layers in the recovered 128-slot Preset Performance bank.
    struct PreFactoryLayerVoice {
        std::uint8_t bankLsb;
        std::uint8_t program;
        std::string_view category;
        std::string_view name;
    };
    constexpr std::array<PreFactoryLayerVoice, 7> preFactoryLayerVoices{{
        {1, 24, "Sc", "Minora B"},
        {2, 24, "Sc", "Minora C"},
        {1, 27, "Sc", "Quadra B"},
        {1, 28, "Sc", "DstArp B"},
        {1, 68, "Ld", "OldMni B"},
        {1, 85, "Pf", "Hard B"},
        {2, 93, "Pd", "AnglSt C"},
    }};
    for (const auto& expected : preFactoryLayerVoices) {
        const auto voice = cs1x::resolveVoice(63, expected.bankLsb, expected.program);
        assert(voice.status == cs1x::VoiceResolveStatus::ResolvedWithName);
        assert(voice.categoryCode == expected.category);
        assert(voice.voiceName == expected.name);
    }

    const auto pre01Angel = cs1x::resolveVoice(63, 1, 93);
    assert(pre01Angel.status == cs1x::VoiceResolveStatus::ResolvedWithName);
    assert(pre01Angel.categoryCode == "Pd");
    assert(pre01Angel.voiceName == "AnglSt B");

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

    // Data List cells explicitly marked No Sound remain valid selectors but are known silent.
    const auto silentPre01 = cs1x::resolveVoice(63, 1, 1);
    assert(silentPre01.status == cs1x::VoiceResolveStatus::NoSound);
    assert(silentPre01.programValid() && silentPre01.isKnownNoSound());
    assert(!silentPre01.hasVoiceName());
    assert(cs1x::voiceResolveStatusName(silentPre01.status) == "no-sound");
    assert(cs1x::resolveVoice(63, 2, 65).status == cs1x::VoiceResolveStatus::NoSound);
    assert(cs1x::resolveVoice(63, 3, 103).status == cs1x::VoiceResolveStatus::NoSound);

    // These populated PRE04/PRE05 cells were missing from the earlier transcription.
    const auto sweepRunA = cs1x::resolveVoice(63, 4, 21);
    const auto sweepRunB = cs1x::resolveVoice(63, 5, 21);
    assert(sweepRunA.status == cs1x::VoiceResolveStatus::ResolvedWithName);
    assert(sweepRunB.status == cs1x::VoiceResolveStatus::ResolvedWithName);
    assert(sweepRunA.categoryCode == "Fx" && sweepRunA.voiceName == "SwepnRn A");
    assert(sweepRunB.categoryCode == "Fx" && sweepRunB.voiceName == "SwepnRn B");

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

    // PRE performance selector lists publish layer/voice metadata, not the
    // XG EL field. Keep PRE element counts unknown rather than inheriting Bank 0.
    assert(!cs1x::resolveVoice(63, 0, 1).hasElementCount());
    assert(!cs1x::resolveVoice(63, 4, 65).hasElementCount());

    // Every named alternative cell currently present in the catalog has its
    // own EL count transcribed from the matching Yamaha Data List bank column.
    struct AlternativeElementExpectation {
        std::uint8_t bank;
        std::uint8_t program;
        std::uint8_t elements;
    };
    constexpr std::array<AlternativeElementExpectation, 90> expectedAlternativeElements{{
        {1, 1, 1},
        {1, 2, 1},
        {1, 3, 2},
        {1, 4, 2},
        {1, 5, 1},
        {1, 6, 1},
        {1, 7, 1},
        {1, 8, 1},
        {1, 12, 1},
        {1, 13, 1},
        {3, 49, 2},
        {3, 50, 2},
        {3, 53, 2},
        {6, 40, 1},
        {6, 61, 2},
        {6, 81, 1},
        {6, 82, 1},
        {8, 41, 1},
        {8, 45, 1},
        {8, 49, 1},
        {8, 50, 2},
        {8, 81, 2},
        {8, 82, 2},
        {8, 103, 2},
        {12, 40, 2},
        {12, 63, 2},
        {12, 99, 2},
        {14, 99, 2},
        {14, 103, 2},
        {16, 25, 1},
        {16, 26, 1},
        {16, 53, 2},
        {16, 57, 1},
        {16, 59, 1},
        {16, 89, 2},
        {17, 57, 2},
        {17, 90, 2},
        {18, 5, 2},
        {18, 27, 1},
        {18, 34, 2},
        {18, 39, 1},
        {18, 40, 2},
        {18, 58, 2},
        {18, 64, 2},
        {18, 81, 1},
        {18, 90, 2},
        {18, 99, 2},
        {18, 100, 2},
        {19, 40, 1},
        {19, 81, 2},
        {19, 82, 2},
        {19, 100, 2},
        {20, 39, 1},
        {20, 63, 2},
        {20, 82, 2},
        {20, 96, 2},
        {24, 18, 2},
        {24, 39, 1},
        {24, 49, 2},
        {24, 63, 2},
        {24, 82, 2},
        {24, 86, 2},
        {40, 1, 2},
        {40, 3, 2},
        {40, 5, 2},
        {40, 6, 2},
        {40, 17, 2},
        {40, 20, 2},
        {40, 21, 2},
        {40, 25, 2},
        {40, 29, 2},
        {40, 31, 2},
        {40, 33, 2},
        {40, 34, 2},
        {40, 39, 2},
        {40, 40, 2},
        {40, 45, 2},
        {40, 47, 2},
        {40, 49, 2},
        {40, 50, 2},
        {40, 53, 2},
        {40, 55, 2},
        {40, 57, 2},
        {40, 62, 2},
        {40, 64, 2},
        {40, 66, 2},
        {40, 67, 2},
        {40, 82, 2},
        {40, 99, 2},
        {40, 100, 2},
    }};
    for (const auto& expected : expectedAlternativeElements) {
        const auto voice = cs1x::resolveVoice(0, expected.bank, expected.program);
        assert(voice.status == cs1x::VoiceResolveStatus::ResolvedWithName);
        assert(voice.hasElementCount());
        assert(voice.elementCount == expected.elements);
    }
    assert(!cs1x::resolveVoice(0, 1, 54).hasElementCount());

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
