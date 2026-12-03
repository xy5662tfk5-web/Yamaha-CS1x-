bool findPreBankVoice(std::uint8_t bank,
                      std::uint8_t program,
                      VoiceName& voice) noexcept {
    std::size_t cursor = 0;
    while (cursor < kPreBankVoiceRows.size()) {
        const auto end = kPreBankVoiceRows.find('\n', cursor);
        const auto line = kPreBankVoiceRows.substr(
            cursor, (end == std::string_view::npos ? kPreBankVoiceRows.size() : end) - cursor);
        cursor = end == std::string_view::npos ? kPreBankVoiceRows.size() : end + 1;
        if (line.empty()) continue;

        const auto a = line.find('|');
        const auto b = a == std::string_view::npos ? a : line.find('|', a + 1);
        const auto c = b == std::string_view::npos ? b : line.find('|', b + 1);
        if (a == std::string_view::npos || b == std::string_view::npos ||
            c == std::string_view::npos) continue;

        std::uint8_t rowBank = 0, rowProgram = 0;
        if (!parseSmallNumber(line.substr(0, a), rowBank) ||
            !parseSmallNumber(line.substr(a + 1, b - a - 1), rowProgram))
            continue;
        if (rowBank == bank && rowProgram == program) {
            voice.category = line.substr(b + 1, c - b - 1);
            voice.name = line.substr(c + 1);
            return true;
        }
    }
    return false;
}

constexpr std::array<VoiceName, 128> kXgBank0Names{{
    {"Piano","GrandPno"},
    {"Piano","BritePno"},
    {"Piano","E.Grand"},
    {"Piano","HnkyTonk"},
    {"Piano","E.Piano1"},
    {"Piano","E.Piano2"},
    {"Piano","Harpsi."},
    {"Piano","Clavi."},
    {"Chromatic Percussion","Celesta"},
    {"Chromatic Percussion","Glocken"},
    {"Chromatic Percussion","MusicBox"},
    {"Chromatic Percussion","Vibes"},
    {"Chromatic Percussion","Marimba"},
    {"Chromatic Percussion","Xylophon"},
    {"Chromatic Percussion","TubulBel"},
    {"Chromatic Percussion","Dulcimer"},
    {"Organ","DrawOrgn"},
    {"Organ","PercOrgn"},
    {"Organ","RockOrgn"},
    {"Organ","ChrchOrg"},
    {"Organ","ReedOrgn"},
    {"Organ","Accordion"},
    {"Organ","Harmnica"},
    {"Organ","TangoAcd"},
    {"Guitar","NylonGtr"},
    {"Guitar","SteelGtr"},
    {"Guitar","Jazz Gtr"},
    {"Guitar","CleanGtr"},
    {"Guitar","Mute.Gtr"},
    {"Guitar","Overdrive"},
    {"Guitar","Dist.Gtr"},
    {"Guitar","GtrHarmo"},
    {"Bass","Aco.Bass"},
    {"Bass","FngrBass"},
    {"Bass","PickBass"},
    {"Bass","Fretless"},
    {"Bass","SlapBas1"},
    {"Bass","SlapBas2"},
    {"Bass","SynBass1"},
    {"Bass","SynBass2"},
    {"Strings","Violin"},
    {"Strings","Viola"},
    {"Strings","Cello"},
    {"Strings","Contrabs"},
    {"Strings","Trem.Str"},
    {"Strings","Pizz.Str"},
    {"Strings","Harp"},
    {"Strings","Timpani"},
    {"Ensemble","Strings1"},
    {"Ensemble","Strings2"},
    {"Ensemble","Syn.Str1"},
    {"Ensemble","Syn.Str2"},
    {"Ensemble","ChoirAah"},
    {"Ensemble","VoiceOoh"},
    {"Ensemble","SynVoice"},
    {"Ensemble","Orch.Hit"},
    {"Brass","Trumpet"},
    {"Brass","Trombone"},
    {"Brass","Tuba"},
    {"Brass","Mute.Trp"},
    {"Brass","Fr.Horn"},
    {"Brass","BrasSect"},
    {"Brass","SynBras1"},
    {"Brass","SynBras2"},
    {"Reed","SprnoSax"},
    {"Reed","Alto Sax"},
    {"Reed","TenorSax"},
    {"Reed","Bari.Sax"},
    {"Reed","Oboe"},
    {"Reed","Eng.Horn"},
    {"Reed","Bassoon"},
    {"Reed","Clarinet"},
    {"Pipe","Piccolo"},
    {"Pipe","Flute"},
    {"Pipe","Recorder"},
    {"Pipe","PanFlute"},
    {"Pipe","Bottle"},
    {"Pipe","Shakhchi"},
    {"Pipe","Whistle"},
    {"Pipe","Ocarina"},
    {"Synth Lead","SquareLd"},
    {"Synth Lead","Saw.Lead"},
    {"Synth Lead","CallioLd"},
    {"Synth Lead","Chiff Ld"},
    {"Synth Lead","CharanLd"},
    {"Synth Lead","Voice Ld"},
    {"Synth Lead","Fifth Ld"},
    {"Synth Lead","Bass &Ld"},
    {"Synth Pad","NewAgePd"},
    {"Synth Pad","Warm Pad"},
    {"Synth Pad","PolySyPd"},
    {"Synth Pad","ChoirPad"},
    {"Synth Pad","BowedPad"},
    {"Synth Pad","MetalPad"},
    {"Synth Pad","Halo Pad"},
    {"Synth Effects","SweepPad"},
    {"Synth Effects","Rain"},
    {"Synth Effects","SoundTrk"},
    {"Synth Effects","Crystal"},
    {"Synth Effects","Atmosphr"},
    {"Synth Effects","Bright"},
    {"Synth Effects","Goblins"},
    {"Synth Effects","Echoes"},
    {"Synth Effects","Sci-Fi"},
    {"Ethnic","Sitar"},
    {"Ethnic","Banjo"},
    {"Ethnic","Shamisen"},
    {"Ethnic","Koto"},
    {"Ethnic","Kalimba"},
    {"Ethnic","Bagpipe"},
    {"Ethnic","Fiddle"},
    {"Ethnic","Shanai"},
    {"Percussive","TnklBell"},
    {"Percussive","Agogo"},
    {"Percussive","SteelDrm"},
    {"Percussive","WoodBlok"},
    {"Percussive","TaikoDrm"},
    {"Percussive","MelodTom"},
    {"Percussive","Syn.Drum"},
    {"Percussive","Rev.Cymbl"},
    {"Sound Effects","FretNoiz"},
    {"Sound Effects","BrthNoiz"},
    {"Sound Effects","Seashore"},
    {"Sound Effects","Tweet"},
    {"Sound Effects","Telephone"},
    {"Sound Effects","Helicptr"},
    {"Sound Effects","Applause"},
    {"Sound Effects","Gunshot"}
}};

// Yamaha CS1x Data List, XG Normal Voice List (Bank 0–24), printed page 6.
// EL is the published number of voice elements for each XG Bank 0 program.
// It is not a sample count, Wave ID or ROM address.
constexpr std::array<std::uint8_t, 128> kXgBank0ElementCounts{{
1, 1, 2, 2, 2, 2, 1, 2, 1, 1, 2, 1, 1, 1, 1, 1,
1, 1, 2, 2, 1, 2, 1, 2, 1, 1, 1, 1, 1, 1, 1, 1,
1, 1, 1, 1, 1, 1, 1, 2, 1, 1, 1, 1, 1, 1, 1, 1,
1, 1, 2, 2, 1, 1, 1, 2, 1, 1, 1, 1, 2, 1, 2, 1,
1, 1, 1, 1, 2, 1, 1, 1, 1, 1, 1, 1, 2, 2, 1, 1,
2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
2, 2, 2, 2, 2, 2, 2, 2, 1, 1, 1, 1, 1, 2, 1, 1,
2, 2, 2, 1, 1, 2, 1, 1, 2, 2, 2, 2, 1, 1, 1, 1
}};

constexpr std::string_view kXgAlternativeVoiceRows = R"XGBANK(1|1|Piano|GrandPnoK|1
1|2|Piano|BritePnoK|1
1|3|Piano|EGrPnoK|2
1|4|Piano|HnkyTnkK|2
1|5|Piano|ELPno1K|1
1|6|Piano|ELPno2K|1
1|7|Piano|Harpsi.K|1
1|8|Piano|Clavi.K|1
1|12|Chromatic Percussion|VibesK|1
1|13|Chromatic Percussion|MarimbaK|1
3|49|Ensemble|S.Strings|2
3|50|Ensemble|S.SlwStr|2
3|53|Ensemble|S.Choir|2
6|40|Bass|MelloSB1|1
6|61|Brass|FrHnSolo|2
6|81|Synth Lead|Square 2|1
6|82|Synth Lead|Saw 2|1
8|41|Strings|SlowVln|1
8|45|Strings|SlowTrStr|1
8|49|Ensemble|Slow Str|1
8|50|Ensemble|LegatoSt|2
8|81|Synth Lead|LMSquare|2
8|82|Synth Lead|ThickSaw|2
8|103|Synth Effects|EchoPad2|2
12|40|Bass|Seq Bass|2
12|63|Brass|QuackBr|2
12|99|Synth Effects|SynDrCmp|2
14|99|Synth Effects|Popcorn|2
14|103|Synth Effects|Echo Pan|2
16|25|Guitar|NylonGt2|1
16|26|Guitar|SteelGt2|1
16|53|Ensemble|Ch.Aahs2|2
16|57|Brass|Trumpet2|1
16|59|Brass|Tuba 2|1
16|89|Synth Pad|Big&Low|2
17|57|Brass|BriteTrp|2
17|90|Synth Pad|Soft Pad|2
18|5|Piano|MelloEP1|2
18|27|Guitar|MelloGtr|1
18|34|Bass|FingrDrk|2
18|39|Bass|SynBa1Dk|1
18|40|Bass|ClkSynBa|2
18|58|Brass|Trmbone2|2
18|64|Brass|Soft Brs|2
18|81|Synth Lead|Hollow|1
18|90|Synth Pad|SinePad|2
18|99|Synth Effects|TinyBell|2
18|100|Synth Effects|WarmAtms|2
19|40|Bass|SynBa2Dk|1
19|81|Synth Lead|Shmoog|2
19|82|Synth Lead|DigiSaw|2
19|100|Synth Effects|HollwRls|2
20|39|Bass|FastResB|1
20|63|Brass|RezSynBr|2
20|82|Synth Lead|Big Lead|2
20|96|Synth Effects|Shwimmer|2
24|18|Organ|70sPcOr1|2
24|39|Bass|AcidBass|1
24|49|Ensemble|ArcoStr|2
24|63|Brass|PolyBrss|2
24|82|Synth Lead|HeavySyn|2
24|86|Synth Lead|SynthAah|2
40|1|Piano|PianoStr|2
40|3|Piano|ElGrPno1|2
40|5|Piano|HardEl.P|2
40|6|Piano|DX Phase|2
40|17|Organ|16+2'2/3|2
40|20|Organ|NotreDam|2
40|21|Organ|Puff Org|2
40|25|Guitar|Nyln&Stl|2
40|29|Guitar|FunkGtr|2
40|31|Guitar|FeedbkGt|2
40|33|Bass|JazzRthm|2
40|34|Bass|Ba&DstEG|2
40|39|Bass|TeknoBa|2
40|40|Bass|ModulrBa|2
40|45|Strings|Susp Str|2
40|47|Strings|YangChin|2
40|49|Ensemble|Orchestr|2
40|50|Ensemble|Warm Str|2
40|53|Ensemble|ChoirStr|2
40|55|Ensemble|SynVox2|2
40|57|Brass|WarmTrp|2
40|62|Brass|BrssSec2|2
40|64|Brass|SynBras4|2
40|66|Reed|Sax Sect|2
40|67|Reed|BrthTnSx|2
40|82|Synth Lead|PulseSaw|2
40|99|Synth Effects|GlockChi|2
40|100|Synth Effects|NylonEP|2
)XGBANK";

bool findXgAlternativeVoice(std::uint8_t bank,
                            std::uint8_t program,
                            VoiceName& voice,
                            std::uint8_t& elementCount) noexcept {
    std::size_t cursor = 0;
    while (cursor < kXgAlternativeVoiceRows.size()) {
        const auto end = kXgAlternativeVoiceRows.find('\n', cursor);
        const auto line = kXgAlternativeVoiceRows.substr(
            cursor, (end == std::string_view::npos ? kXgAlternativeVoiceRows.size() : end) - cursor);
        cursor = end == std::string_view::npos ? kXgAlternativeVoiceRows.size() : end + 1;
        if (line.empty()) continue;

        const auto a = line.find('|');
        const auto b = a == std::string_view::npos ? a : line.find('|', a + 1);
        const auto c = b == std::string_view::npos ? b : line.find('|', b + 1);
        const auto d = c == std::string_view::npos ? c : line.find('|', c + 1);
        if (a == std::string_view::npos || b == std::string_view::npos ||
            c == std::string_view::npos || d == std::string_view::npos) continue;

        std::uint8_t rowBank = 0, rowProgram = 0, rowElementCount = 0;
        if (!parseSmallNumber(line.substr(0, a), rowBank) ||
            !parseSmallNumber(line.substr(a + 1, b - a - 1), rowProgram) ||
            !parseSmallNumber(line.substr(d + 1), rowElementCount))
            continue;
        if (rowBank == bank && rowProgram == program) {
            voice.category = line.substr(b + 1, c - b - 1);
            voice.name = line.substr(c + 1, d - c - 1);
            elementCount = rowElementCount;
            return true;
        }
    }
    return false;
}


constexpr std::array<std::uint8_t, 44> kXgNormalBankLsbs{{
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
            VoiceName voice{};
            if (findPreBankVoice(lsb, programNumber, voice)) {
                result.categoryCode = voice.category;
                result.voiceName = voice.name;
                result.status = VoiceResolveStatus::ResolvedWithName;
            } else {
                result.status = VoiceResolveStatus::ValidBankNameNotCatalogued;
            }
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
        if (programNumber < 1 || programNumber > 128) {
            result.status = VoiceResolveStatus::ProgramOutOfRange;
            return result;
        }
        VoiceName voice{};
        if (lsb == 0) {
            voice = kXgBank0Names[programNumber - 1];
            result.elementCount = kXgBank0ElementCounts[programNumber - 1];
        } else if (!findXgAlternativeVoice(
                       lsb, programNumber, voice, result.elementCount)) {
            result.status = VoiceResolveStatus::ValidBankNameNotCatalogued;
            return result;
        }
        result.categoryCode = voice.category;
        result.voiceName = voice.name;
        result.status = VoiceResolveStatus::ResolvedWithName;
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
