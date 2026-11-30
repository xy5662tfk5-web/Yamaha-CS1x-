#include "cs1x/voice_map.hpp"

#include <array>
#include <cstddef>

namespace cs1x {
namespace {

struct VoiceName {
    std::string_view category;
    std::string_view name;
};

constexpr std::array<VoiceName, 128> kPre00Names{{
    {"Dr","umTrx1 A"},
    {"Sq","SnArp A"},
    {"Sq","Kirmes A"},
    {"Sq","Clasic A"},
    {"Sq","Seqnza A"},
    {"Sq","RtyFld A"},
    {"Sq","B-Luva A"},
    {"Sq","ObieSq A"},
    {"Sq","Strobe A"},
    {"Sq","Fly A"},
    {"Sq","Vivldi A"},
    {"Sq","Dorian A"},
    {"Sc","Rezlne A"},
    {"Sc","Todd A"},
    {"Sc","Thick A"},
    {"Sc","Thin A"},
    {"Sc","CutGls A"},
    {"Sc","Unvrse A"},
    {"Sc","Crispy A"},
    {"Sc","FatAn A"},
    {"Sc","Brassy A"},
    {"Sc","TheWrks A"},
    {"Sc","PlsMoD6A"},
    {"Sc","Minora A"},
    {"Sc","NbleQ A"},
    {"Sc","TexSas A"},
    {"Sc","Quadra A"},
    {"Sc","DstArp A"},
    {"Sc","Digitz A"},
    {"Sc","Odysey A"},
    {"Sc","Doves A"},
    {"Fx","Airy A"},
    {"Fx","Pardse A"},
    {"Fx","Indies A"},
    {"Fx","CSpace A"},
    {"Fx","Eerie A"},
    {"Fx","Ambint A"},
    {"Fx","Morng A"},
    {"Fx","CSphre A"},
    {"Fx","MagpcD A"},
    {"Fx","Tintpa A"},
    {"Fx","FlwrArp A"},
    {"Fx","K.Scpe A"},
    {"Fx","Orient A"},
    {"Fx","Omniv A"},
    {"Fx","Whelez A"},
    {"Ba","Baslne A"},
    {"Ba","Basln2 A"},
    {"Ba","Super A"},
    {"Ba","Unison A"},
    {"Ba","SQ-Bas A"},
    {"Ba","80sSynBA"},
    {"Ba","Pulsbs A"},
    {"Ba","SawBas A"},
    {"Ba","Fsh303 A"},
    {"Ba","SawnOf A"},
    {"Ba","CS 01 A"},
    {"Ba","Mogue A"},
    {"Ba","LeeDa A"},
    {"Ba","Howler A"},
    {"Ba","KickBs A"},
    {"Ba","Sub A"},
    {"Ld","Wasp A"},
    {"Ld","E-no A"},
    {"Ld","Fifths A"},
    {"Ld","TalkBx A"},
    {"Ld","Midrt A"},
    {"Ld","OldMni A"},
    {"Ld","NuSync A"},
    {"Ld","Clangr A"},
    {"Ld","OldRso A"},
    {"Ld","Sync A"},
    {"Ld","Croma A"},
    {"Ld","BgM'up A"},
    {"Ld","Human A"},
    {"Ld","BigBob A"},
    {"Gt","First A"},
    {"Gt","Sevila A"},
    {"Pf","CP80 A"},
    {"Pf","Woltz1 A"},
    {"Pf","Tina A"},
    {"Pf","DX-Cls A"},
    {"Pf","AmbiEp A"},
    {"Pf","HipRds A"},
    {"Pf","Hard A"},
    {"Cp","BelEnd A"},
    {"Or","Compct A"},
    {"Or","Ensemble A"},
    {"Or","Gospel A"},
    {"Or","Drwbrs A"},
    {"Or","Missu A"},
    {"Or","GlsOrgnA"},
    {"Or","AnglSt A"},
    {"Pd","IceFld A"},
    {"Pd","Memory A"},
    {"Pd","SckWve A"},
    {"Pd","Sprite A"},
    {"Pd","Trance A"},
    {"Pd","White A"},
    {"Pd","AirCls A"},
    {"Pd","Carpet A"},
    {"St","Detrot A"},
    {"St","Baroge A"},
    {"St","Octava A"},
    {"St","Jupitr A"},
    {"St","Strwmn A"},
    {"St","Strynx A"},
    {"Br","Jump A"},
    {"Br","Bronze A"},
    {"Br","Xpandr A"},
    {"Br","HansUp A"},
    {"Br","Prophy A"},
    {"Br","Matrix A"},
    {"Se","Union A"},
    {"Se","Vulcan A"},
    {"Se","WStatn A"},
    {"Se","Ghost A"},
    {"Vo","Choir A"},
    {"Vo","Fragile A"},
    {"Co","Haendl A"},
    {"Co","WshUha A"},
    {"Co","Transt A"},
    {"Dr","KtB900 A"},
    {"Dr","Kit909 A"},
    {"Dr","Kit808 A"},
    {"Dr","HipHop A"},
    {"Dr","Jungly A"},
    {"Dr","Elctrc A"}
}};

constexpr std::array<VoiceName, 6> kPre12DrumNames{{
    {"Dr","TechKt A"},
    {"Dr","ElctrKtA"},
    {"Dr","JnglKt A"},
    {"Dr","HpHpKt A"},
    {"Dr","8o8Kit A"},
    {"Dr","9o9Kit A"}
}};

constexpr std::array<std::uint8_t, 43> kXgNormalBankLsbs{{
    0,1,3,6,8,12,14,16,17,18,19,20,24,25,27,28,
    32,33,34,35,36,37,38,39,40,41,42,43,45,
    64,65,66,67,68,69,70,71,72,96,97,98,99,100,101
}};

VoiceResolution baseResult(std::uint8_t msb, std::uint8_t lsb, std::uint8_t program) noexcept {
    VoiceResolution result;
    result.bankMsb = msb;
    result.bankLsb = lsb;
    result.programNumber = program;
    result.programChange = program >= 1 ? static_cast<std::uint8_t>(program - 1) : 0;
    return result;
}

} // namespace

bool isCs1xXgNormalBank(std::uint8_t bankLsb) noexcept {
    for (const auto bank : kXgNormalBankLsbs)
        if (bank == bankLsb)
            return true;
    return false;
}

VoiceResolution resolveVoice(std::uint8_t msb,
                             std::uint8_t lsb,
                             std::uint8_t programNumber) noexcept {
    auto result = baseResult(msb, lsb, programNumber);

    if (msb == 0x3f && lsb <= 0x0b) {
        result.kind = lsb <= 3 ? VoiceBankKind::PerformancePreset
                    : lsb <= 7 ? VoiceBankKind::PerformanceUser
                               : VoiceBankKind::PerformanceAddition;
        result.bankLabel = lsb <= 9 ? std::string_view("PRE0") : std::string_view("PRE");
        // Use explicit labels below to keep the name unambiguous.
        constexpr std::array<std::string_view, 12> labels{{
            "PRE00","PRE01","PRE02","PRE03","PRE04","PRE05",
            "PRE06","PRE07","PRE08","PRE09","PRE10","PRE11"
        }};
        result.bankLabel = labels[lsb];
        result.bankGroup = lsb <= 3 ? "Preset Performance"
                         : lsb <= 7 ? "User Performance"
                                    : "Additions";
        result.firstProgram = 1;
        result.lastProgram = 128;
        if (programNumber < 1 || programNumber > 128) {
            result.status = VoiceResolveStatus::ProgramOutOfRange;
            return result;
        }
        if (lsb == 0) {
            const auto& voice = kPre00Names[programNumber - 1];
            result.categoryCode = voice.category;
            result.voiceName = voice.name;
            result.status = VoiceResolveStatus::ResolvedWithName;
        } else {
            result.status = VoiceResolveStatus::ValidBankNameNotCatalogued;
        }
        return result;
    }

    if (msb == 0x3f && lsb == 0x0c) {
        result.kind = VoiceBankKind::PerformanceDrumKit;
        result.bankLabel = "PRE12";
        result.bankGroup = "Performance Drum Kits";
        result.firstProgram = 1;
        result.lastProgram = 6;
        if (programNumber < 1 || programNumber > 6) {
            result.status = VoiceResolveStatus::ProgramOutOfRange;
            return result;
        }
        const auto& voice = kPre12DrumNames[programNumber - 1];
        result.categoryCode = voice.category;
        result.voiceName = voice.name;
        result.status = VoiceResolveStatus::ResolvedWithName;
        return result;
    }

    if (msb == 0x00 && isCs1xXgNormalBank(lsb)) {
        result.kind = VoiceBankKind::XgNormal;
        result.bankLabel = "XG Normal";
        result.bankGroup = "XG Normal Voice";
        result.firstProgram = 1;
        result.lastProgram = 128;
        result.status = (programNumber >= 1 && programNumber <= 128)
            ? VoiceResolveStatus::ValidBankNameNotCatalogued
            : VoiceResolveStatus::ProgramOutOfRange;
        return result;
    }

    if (msb == 0x40 && lsb == 0x00) {
        result.kind = VoiceBankKind::XgSfx;
        result.bankLabel = "SFX";
        result.bankGroup = "XG Sound Effects";
        result.firstProgram = 1;
        result.lastProgram = 128;
        result.status = (programNumber >= 1 && programNumber <= 128)
            ? VoiceResolveStatus::ValidBankNameNotCatalogued
            : VoiceResolveStatus::ProgramOutOfRange;
        return result;
    }

    result.status = VoiceResolveStatus::UnsupportedBank;
    return result;
}

std::string_view voiceBankKindName(VoiceBankKind kind) noexcept {
    switch (kind) {
    case VoiceBankKind::PerformancePreset: return "Performance Preset";
    case VoiceBankKind::PerformanceUser: return "Performance User";
    case VoiceBankKind::PerformanceAddition: return "Performance Addition";
    case VoiceBankKind::PerformanceDrumKit: return "Performance Drum Kit";
    case VoiceBankKind::XgNormal: return "XG Normal";
    case VoiceBankKind::XgSfx: return "XG SFX";
    default: return "Unknown";
    }
}

std::string_view voiceResolveStatusName(VoiceResolveStatus status) noexcept {
    switch (status) {
    case VoiceResolveStatus::ResolvedWithName: return "resolved-name";
    case VoiceResolveStatus::ValidBankNameNotCatalogued: return "bank-valid-name-pending";
    case VoiceResolveStatus::ProgramOutOfRange: return "program-out-of-range";
    default: return "unsupported-bank";
    }
}

} // namespace cs1x
