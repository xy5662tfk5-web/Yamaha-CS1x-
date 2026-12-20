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


struct PreBankVoice {
    std::uint8_t bankLsb;
    std::uint8_t program;
    std::string_view category;
    std::string_view name;
};

// Transcribed from Yamaha CS1x Data List, "Voices for Performances (Bank PRE 0-11)".
constexpr std::string_view kPreBankVoiceRows = R"PREBANK(4|1|Dr|umTrx2 A
8|1|Pf|Wrl tza A
9|1|Pf|Wrl tza B
1|2|Sq|SnArp B
4|2|Sq|PanSeq A
5|2|Sq|PanSeq B
8|2|Pf|Radio A
1|3|Sq|Kirmes B
2|3|Sq|Kirmes C
4|3|Sq|MC-Lne1A
8|3|Pf|DncePn A
1|4|Sq|Clasic B
4|4|Sq|MC-Lne2A
5|4|Sq|MC-Lne2B
8|4|Pf|AirHtz A
9|4|Pf|AirHtz B
4|5|Sq|Suppr A
5|5|Sq|Suppr B
6|5|Sq|Suppr C
7|5|Sq|Suppr D
8|5|Cp|TheBig A
9|5|Cp|TheBig B
1|6|Sq|RtyFld B
4|6|Sq|uidgy1 A
8|6|Cp|Vibes A
9|6|Cp|Vibes B
1|7|Sq|B-Luva B
4|7|Sq|uidgy2 A
8|7|Or|Drwbrs2A
9|7|Or|Drwbrs2B
10|7|Or|Drwbrs2C
11|7|Or|Drwbrs2D
1|8|Sq|ObieSq B
4|8|Sq|HardOn A
5|8|Sq|HardOn B
6|8|Sq|HardOn C
7|8|Sq|HardOn D
8|8|Or|PeeEss A
9|8|Or|PeeEss B
10|8|Or|PeeEss C
11|8|Or|PeeEss D
1|9|Sq|Strobe B
4|9|Sq|Pltyps A
5|9|Sq|Pltyps B
8|9|Or|PhseOrg A
9|9|Or|PhseOrg B
4|10|Sq|Cyborg A
5|10|Sq|Cyborg B
8|10|Or|DistHm A
9|10|Or|DistHm B
1|11|Sq|Vivldi B
4|11|Sq|uelchy A
5|11|Sq|uelchy B
8|11|Or|Jacjz A
9|11|Or|Jacjz B
1|12|Sq|Dorian B
4|12|Sq|uenz1 A
8|12|Or|Hamond A
9|12|Or|Hamond B
10|12|Or|Hamond C
1|13|Sc|Rezlne B
2|13|Sc|Rezlne C
3|13|Sc|Rezlne D
4|13|Sq|uenz2 A
5|13|Sq|uenz2 B
8|13|Gt|JazAmp A
1|14|Sc|Todd B
4|14|Sq|Erased A
5|14|Sq|Erased B
8|14|Gt|Chorus A
9|14|Gt|Chorus B
10|14|Gt|Chorus C
11|14|Gt|Chorus D
4|15|Sq|uareDg A
5|15|Sq|uareDg B
8|15|Ba|Dubstr A
1|16|Sc|Thin B
2|16|Sc|Thin C
3|16|Sc|Thin D
4|16|Sq|Pulse A
8|16|Ba|Joda-C A
9|16|Ba|Joda-C B
1|17|Sc|CutGls B
4|17|Co|Ethno A
5|17|Co|Ethno B
6|17|Co|Ethno C
7|17|Co|Ethno D
8|17|Ba|sPunch A
9|17|Ba|sPunch B
10|17|Ba|sPunch C
4|18|Fx|CfiFlt A
8|18|Ba|Marins A
9|18|Ba|Marins B
1|19|Sc|Crispy B
4|19|Sq|SprkRn A
5|19|Sq|SprkRn B
8|19|Ba|Trad A
4|20|Fx|SnCrny A
5|20|Fx|SnCrny B
6|20|Fx|SnCrny C
7|20|Fx|SnCrny D
8|20|Ba|Yeah A
9|20|Ba|Yeah B
10|20|Ba|Yeah C
4|21|Fx|SwepnRn A
5|21|Fx|SwepnRn B
8|21|Ba|Boing A
9|21|Ba|Boing B
8|22|Ba|303Vlo A
9|22|Ba|303Vlo B
1|22|Sc|TheWrks B
4|22|Fx|Breklt A
5|22|Fx|Breklt B
1|23|Sc|PlsMoD6B
2|23|Sc|PlsMoD6C
3|23|Sc|PlsMoD6D
4|23|Sq|Syndim A
5|23|Sq|Syndim B
6|23|Sq|Syndim C
8|23|Ba|Outlnd A
1|24|Sc|Minora B
2|24|Sc|Minora C
4|24|Sq|TranCS A
5|24|Sq|TranCS B
6|24|Sq|TranCS C
7|24|Sq|TranCS D
8|24|Ba|belshs A
9|24|Ba|belshs B
10|24|Ba|belshs C
1|25|Sc|NbleQ B
2|25|Sc|NbleQ C
4|25|Sq|Source A
5|25|Sq|Source B
6|25|Sq|Source C
8|25|St|ObeStrg A
1|26|Sc|TexSas B
2|26|Sc|TexSas C
3|26|Sc|TexSas D
4|26|Sq|ary A
5|26|Sq|ary B
6|26|Sq|ary C
7|26|Sq|ary D
8|26|St|Phaser A
9|26|St|Phaser B
1|27|Sc|Quadra B
4|27|Sq|EurRal A
5|27|Sq|EurRal B
8|27|St|Dark A
9|27|St|Dark B
10|27|St|Dark C
1|28|Sc|DstArp B
4|28|Sq|OwaOwa A
5|28|Sq|OwaOwa B
8|28|St|UFour A
9|28|St|UFour B
10|28|St|UFour C
1|29|Sc|Digitz B
2|29|Sc|Digitz C
4|29|Sq|Xrayz A
5|29|Sq|Xrayz B
8|29|St|Cars A
9|29|St|Cars B
10|29|St|Cars C
1|30|Sc|Odysey B
2|30|Sc|Odysey C
3|30|Sc|Odysey D
4|30|Pd|ResotC A
8|30|St|Arco A
9|30|St|Arco B
10|30|St|Arco C
11|30|St|Arco D
4|31|Sc|Glassy A
5|31|Sc|Glassy B
6|31|Sc|Glassy C
8|31|Br|Behind A
9|31|Br|Behind B
1|32|Fx|Airy B
2|32|Fx|Airy C
3|32|Fx|Airy D
4|32|Sc|Synchrd A
5|32|Sc|Synchrd B
6|32|Sc|Synchrd C
7|32|Sc|Synchrd D
8|32|Br|OldTnr A
9|32|Br|OldTnr B
10|32|Br|OldTnr C
1|33|Fx|Pardse B
2|33|Fx|Pardse C
4|33|Sc|C-Hook A
5|33|Sc|C-Hook B
8|33|Br|GoaBrs A
9|33|Br|GoaBrs B
1|34|Fx|Indies B
4|34|Sc|raper A
8|34|Br|Punchy A
9|34|Br|Punchy B
1|35|Fx|CSpace B
2|35|Fx|CSpace C
4|35|Sc|Stab A
5|35|Sc|Stab B
8|35|Br|Trmpts A
9|35|Br|Trmpts B
10|35|Br|Trmpts C
1|36|Fx|Eerie B
4|36|Sc|MonBas A
5|36|Sc|MonBas B
8|36|Br|Sectin A
9|36|Br|Sectin B
11|36|Br|Sectin D
4|37|Ld|UniLed A
5|37|Ld|UniLed B
8|37|Br|Soft A
9|37|Br|Soft B
10|37|Br|Soft C
11|37|Br|Soft D
1|38|Fx|Morng B
4|38|Ld|4Poles A
5|38|Ld|4Poles B
6|38|Ld|4Poles C
8|38|Ld|ToClse A
9|38|Ld|ToClse B
10|38|Ld|ToClse C
1|39|Fx|CSphre B
2|39|Fx|CSphre C
4|39|Ld|Cream A
5|39|Ld|Cream B
8|39|Ld|Entrnse A
9|39|Ld|Entrnse B
1|40|Fx|MagpcD B
2|40|Fx|MagpcD C
3|40|Fx|MagpcD D
4|40|Ld|ZapLed A
5|40|Ld|ZapLed B
8|40|Ld|MiniQS A
9|40|Ld|MiniQS B
1|41|Fx|Tintpa B
4|41|Ld|TheHok A
5|41|Ld|TheHok B
6|41|Ld|TheHok C
8|41|Ld|Babylin A
9|41|Ld|Babylin B
10|41|Ld|Babylin C
4|42|Ld|Trngle A
5|42|Ld|Trngle B
8|42|Ld|Thermn A
9|42|Ld|DstShk B
1|43|Fx|K.Scpe B
2|43|Fx|K.Scpe C
4|43|Ld|Fuji A
5|43|Ld|Fuji B
6|43|Ld|Fuji C
8|43|Ld|DstShk A
9|43|Ld|DstShk B
10|43|Ld|DstShk C
11|43|Ld|DstShk D
1|44|Fx|Orient B
4|44|Ld|MegaHk A
5|44|Ld|MegaHk B
6|44|Ld|MegaHk C
7|44|Ld|MegaHk D
8|44|Ld|AcidLd A
9|44|Ld|AcidLd B
1|45|Fx|Omniv B
2|45|Fx|Omniv C
3|45|Fx|Omniv D
4|45|Ld|Mondo A
5|45|Ld|Mondo B
8|45|Ld|BabyLd A
9|45|Ld|BabyLd B
10|45|Ld|BabyLd C
1|46|Fx|Whelez B
2|46|Fx|Whelez C
4|46|Ld|Marion A
5|46|Ld|Marion B
6|46|Ld|Marion C
8|46|Ld|MogLed A
9|46|Ld|MogLed B
1|47|Ba|Baslne B
4|47|Ld|Semin A
5|47|Ld|Semin B
6|47|Ld|Semin C
8|47|Ld|RapInd A
9|47|Ld|RapInd B
1|48|Ba|Basln2 B
4|48|Ld|PureSn A
5|48|Ld|PureSn B
8|48|Ld|CryBby A
9|48|Ld|CryBby B
1|49|Ba|Super B
4|49|Ld|Volfet A
5|49|Ld|Volfet B
8|49|Ld|SheMng A
9|49|Ld|SheMng B
1|50|Ba|Unison B
2|50|Ba|Unison C
4|50|Ld|Empha A
8|50|Ld|TheLog A
9|50|Ld|TheLog B
1|51|Ba|SQ-Bas B
4|51|Ba|Fashns A
5|51|Ba|Fashns B
8|51|Ld|InYFCe A
9|51|Ld|InYFCe B
10|51|Ld|InYFCe C
1|52|Ba|80sSynBB
2|52|Ba|80sSynBC
3|52|Ba|80sSynBD
4|52|Ld|Relaxr A
8|52|Pd|ChoSwp A
9|52|Pd|ChoSwp B
1|53|Ba|Pulsbs B
4|53|Ba|ssWire A
5|53|Ba|ssWire B
8|53|Pd|Synagy A
9|53|Pd|Synagy B
1|54|Ba|SawBas B
4|54|Ba|Wound A
8|54|Pd|Vangls A
9|54|Pd|Vangls B
4|55|Ba|Fridge A
5|55|Ba|Fridge B
8|55|Pd|ClubUK A
9|55|Pd|ClubUK B
10|55|Pd|ClubUK C
11|55|Pd|ClubUK D
1|56|Ba|SawnOf B
4|56|Ba|ssSine A
5|56|Ba|ssSine B
8|56|Pd|Dolfns A
9|56|Pd|Dolfns B
1|57|Ba|CS 01 B
4|57|Ba|Saw 1 A
8|57|Pd|Expndr A
9|57|Pd|Expndr B
10|57|Pd|Expndr C
1|58|Ba|Mogue B
4|58|Ba|Saw 2 A
8|58|Pd|MayTrk A
9|58|Pd|MayTrk B
1|59|Ba|LeeDa B
2|59|Ba|LeeDa C
4|59|Ba|Plse25 A
8|59|Pd|MonPad A
9|59|Pd|MonPad B
10|59|Pd|MonPad C
11|59|Pd|MonPad D
1|60|Ba|Howler B
2|60|Ba|Howler C
4|60|Ba|Fuzine A
8|60|Pd|Nebula A
9|60|Pd|Nebula B
10|60|Pd|Nebula C
1|61|Ba|KickBs B
2|61|Ba|KickBs C
4|61|Ba|listic A
5|61|Ba|listic B
8|61|Pd|RelAnl A
9|61|Pd|RelAnl B
10|61|Pd|RelAnl C
1|62|Ba|Sub B
4|62|Ba|303Wve A
8|62|Pd|Dawn A
9|62|Pd|Dawn B
1|63|Ld|Wasp B
4|63|Ba|Howtzr A
8|63|Pd|Satrn5 A
9|63|Pd|Satrn5 B
1|64|Ld|E-no B
4|64|Ba|Polrze A
5|64|Ba|Polrze B
8|64|Fx|KeslRn A
9|64|Fx|KeslRn B
10|64|Fx|KeslRn C
11|64|Fx|KeslRn D
1|65|Ld|Fifths B
4|65|Pf|70'sClavA
5|65|Pf|70'sClvB
8|65|Fx|Goldx A
9|65|Fx|Goldx B
10|65|Fx|Goldx C
1|66|Ld|TalkBx B
2|66|Ld|TalkBx C
4|66|Pf|Woltz2 A
5|66|Pf|Woltz2 B
8|66|Fx|Washot A
9|66|Fx|Washot B
10|66|Fx|Washot C
11|66|Fx|Washot D
4|67|Pf|DynaRseA
5|67|Pf|DynaRseB
6|67|Pf|DynasRseC
8|67|Fx|Chilin A
9|67|Fx|Chilin B
1|68|Ld|OldMni B
4|68|Pf|Major7 A
5|68|Pf|Major7 B
6|68|Pf|Major7 C
7|68|Pf|Major7 D
8|68|Fx|Synge A
1|69|Ld|NuSync B
4|69|Pf|SwetFn A
5|69|Pf|SwetFn B
6|69|Pf|SwetFn C
8|69|Fx|Dr Hoo A
1|70|Ld|Clangr B
4|70|Cp|Xyldyne A
5|70|Cp|Xyldyne B
8|70|Fx|D-Laid A
9|70|Fx|D-Laid B
1|71|Ld|OldRso B
4|71|Or|ganMtl A
5|71|Or|ganMtl B
6|71|Or|ganMtl C
7|71|Or|ganMtl D
8|71|Fx|Wispp A
9|71|Fx|Wispp B
4|72|Or|YC45D A
5|72|Or|YC45D B
8|72|Fx|Comdwn A
9|72|Fx|Comdwn B
1|73|Ld|Croma B
4|73|Or|Door A
5|73|Or|Door B
8|73|Fx|SpcDeSt A
9|73|Fx|SpcDeSt B
10|73|Fx|SpcDeSt C
1|74|Ld|BgM'up B
2|74|Ld|BgM'up C
3|74|Ld|BgM'up D
4|74|Or|ganPrc A
5|74|Or|ganPrc B
6|74|Or|ganPrc C
7|74|Or|ganPrc D
8|74|Fx|WowIng A
1|75|Ld|Human B
4|75|Or|ganRve A
5|75|Or|ganRve B
6|75|Or|ganRve C
8|75|Fx|Chiled A
9|75|Fx|Chiled B
1|76|Ld|BigBob B
4|76|Or|Celuli A
5|76|Or|Celuli B
8|76|Fx|Touch A
9|76|Fx|Touch B
10|76|Fx|Touch C
11|76|Fx|Touch D
1|77|Gt|First B
4|77|Gt|Tele A
5|77|Gt|Tele B
8|77|Fx|DynHt A
9|77|Fx|DynHt B
10|77|Fx|DynHt C
1|78|Gt|Sevila B
4|78|Gt|EzaGza A
5|78|Gt|EzaGza B
8|78|Fx|NoseCt A
4|79|Br|Obie A
8|79|Fx|Elctro A
9|79|Fx|Elctro B
10|79|Fx|Elctro C
11|79|Fx|Elctro D
1|80|Pf|Woltz1 B
4|80|Br|Cross A
5|80|Br|Cross B
6|80|Br|Cross C
7|80|Br|Cross D
8|80|Fx|Winter A
9|80|Fx|Winter B
10|80|Fx|Winter C
11|80|Fx|Winter D
1|81|Pf|Tina B
4|81|Br|assTek A
5|81|Br|assTek B
8|81|Fx|Magicl A
9|81|Fx|Magicl B
10|81|Fx|Magicl C
11|81|Fx|Magicl D
4|82|Br|asHose A
5|82|Br|asHose B
6|82|Br|asHose C
8|82|Fx|JWble A
9|82|Fx|JWble B
1|83|Pf|AmbiEp B
4|83|Br|asFase A
5|83|Br|asFase B
8|83|Fx|CSubSb A
9|83|Fx|CSubSb B
1|84|Pf|HipRds B
2|84|Pf|HipRds C
4|84|St|Swpstr A
5|84|St|Swpstr B
6|84|St|Swpstr C
8|84|Et|Shaku A
9|84|Et|Shaku B
10|84|Et|Shaku C
1|85|Pf|Hard B
4|85|St|Vintge A
8|85|Et|Koto A
9|85|Et|Koto B
1|86|Cp|BelEnd B
2|86|Cp|BelEnd C
3|86|Cp|BelEnd D
4|86|St|StrngpdA
5|86|St|StrngpdB
8|86|Et|Bali A
9|86|Et|Bali B
1|87|Or|Compct B
4|87|St|Bartok A
5|87|St|Bartok B
8|87|Et|Ravi A
1|88|Or|Ensemble B
4|88|St|Vienna A
5|88|St|Vienna B
8|88|Se|Yavin A
9|88|Se|Yavin B
10|88|Se|Yavin C
1|89|Or|Gospel B
4|89|St|FltaFe A
8|89|Se|SwptWy A
9|89|Se|SwptWy B
1|90|Or|Drwbrs B
2|90|Or|Drwbrs C
3|90|Or|Drwbrs D
4|90|Pd|MlkyWy A
5|90|Pd|MlkyWy B
6|90|Pd|MlkyWy C
8|90|Se|Fitzcr A
9|90|Se|Fitzcr B
1|91|Or|Missu B
4|91|Pd|SlvrThw A
5|91|Pd|SlvrThw B
8|91|Se|HrpGls A
9|91|Se|HrpGls B
10|91|Se|HrpGls C
11|91|Se|HrpGls D
1|92|Or|GlsOrgn B
2|92|Or|GlsOrgn C
4|92|Pd|Solin A
5|92|Pd|Solin B
6|92|Pd|Solin C
8|92|Se|Inosns A
9|92|Se|Inosns B
1|93|Pd|AnglSt B
2|93|Pd|AnglSt C
4|93|Pd|Spooks A
5|93|Pd|Spooks B
8|93|Se|Monaco A
10|93|Se|Monaco C
1|94|Pd|IceFld B
2|94|Pd|IceFld C
4|94|Pd|Swell A
5|94|Pd|Swell B
8|94|Se|Isoltr A
9|94|Se|Isoltr B
1|95|Pd|Memory B
2|95|Pd|Memory C
4|95|Pd|VS-Pad A
5|95|Pd|VS-Pad B
8|95|Se|E-Drpz A
1|96|Pd|SckWve B
2|96|Pd|SckWve C
4|96|Pd|Amber A
8|96|Se|DeadBl A
9|96|Se|DeadBl B
1|97|Pd|Sprite B
2|97|Pd|Sprite C
4|97|Pd|Aurora A
5|97|Pd|Aurora B
6|97|Pd|Aurora C
8|97|Se|DblWtr A
9|97|Se|DblWtr B
1|98|Pd|Trance B
4|98|Pd|Crystl A
5|98|Pd|Crystl B
6|98|Pd|Crystl C
8|98|Se|Shinng A
9|98|Se|Shinng B
1|99|Pd|White B
4|99|Pd|Haze A
5|99|Pd|Haze B
8|99|Se|Jungle A
9|99|Se|Jungle B
10|99|Se|Jungle C
11|99|Se|Jungle D
1|100|Pd|AirCls B
4|100|Pd|FSOTkyoA
5|100|Pd|FSOTkyoB
8|100|Se|DevlCt A
9|100|Se|DevlCt B
10|100|Se|DevlCt C
1|101|Pd|Carpet B
2|101|Pd|Carpet C
4|101|Fx|Tribal A
5|101|Fx|Tribal B
6|101|Fx|Tribal C
8|101|Se|Whsprs A
9|101|Se|Whsprs B
10|101|Se|Whsprs C
11|101|Se|Whsprs D
1|102|St|Detrot B
4|102|Fx|Plnkth A
8|102|Se|ColrMe A
9|102|Se|ColrMe B
1|103|St|Baroge B
2|103|St|Baroge C
4|103|Fx|Ryza A
5|103|Fx|Ryza B
6|103|Fx|Ryza C
8|103|Sc|Loaded A
9|103|Sc|Loaded B
1|104|St|Octava B
2|104|St|Octava C
4|104|Fx|Gaa'99 A
5|104|Fx|Gaa'99 B
6|104|Fx|Gaa'99 C
7|104|Fx|Gaa'99 D
8|104|Sc|Atenth A
9|104|Sc|Atenth B
1|105|St|Jupitr B
2|105|St|Jupitr C
3|105|St|Jupitr D
4|105|Fx|Lights A
5|105|Fx|Lights B
6|105|Fx|Lights C
8|105|Sc|Ugly A
9|105|Sc|Ugly B
1|106|St|Strwmn B
4|106|Fx|Morf A
5|106|Fx|Morf B
6|106|Fx|Morf C
8|106|Sc|FltMnte A
9|106|Sc|FltMnte B
1|107|St|Strynx B
2|107|St|Strynx C
4|107|Fx|QSpacs A
5|107|Fx|QSpacs B
6|107|Fx|QSpacs C
7|107|Fx|QSpacs D
8|107|Sc|BigDgi A
9|107|Sc|BigDgi B
10|107|Sc|BigDgi C
1|108|Br|Jump B
4|108|Fx|WatrTy A
5|108|Fx|WatrTy B
6|108|Fx|WatrTy C
8|108|Sc|Monkee A
9|108|Sc|Monkee B
1|109|Br|Bronze B
4|109|Fx|Galaxy A
5|109|Fx|Galaxy B
8|109|Sc|Arpstc A
9|109|Sc|Arpstc B
10|109|Sc|Arpstc C
11|109|Sc|Arpstc D
1|110|Br|Xpandr B
4|110|Fx|Triger A
8|110|Sc|Feelme A
9|110|Sc|Feelme B
10|110|Sc|Feelme C
11|110|Sc|Feelme D
1|111|Br|HansUp B
2|111|Br|HansUp C
3|111|Br|HansUp D
4|111|Fx|Reslve A
5|111|Fx|Reslve B
8|111|Sc|C-Quor A
1|112|Br|Prophy B
2|112|Br|Prophy C
3|112|Br|Prophy D
4|112|Et|Santur A
5|112|Et|Santur B
6|112|Et|Santur C
8|112|Sc|Strinx A
1|113|Br|Matrix B
2|113|Br|Matrix C
3|113|Br|Matrix D
4|113|Se|Plasma A
5|113|Se|Plasma B
8|113|Sc|Busy A
4|114|Se|Lunar A
5|114|Se|Lunar B
6|114|Se|Lunar C
7|114|Se|Lunar D
8|114|Vo|You A
9|114|Vo|You B
1|115|Se|Vulcan B
4|115|Se|ArpDrpsA
5|115|Se|ArpDrpsB
8|115|Co|Split A
9|115|Co|Split B
10|115|Co|Split C
11|115|Co|Split D
1|116|Se|WStatn B
2|116|Se|WStatn C
4|116|Se|HybriFlA
5|116|Se|HybriFlB
6|116|Se|HybriFlC
8|116|Co|Str&Pn A
9|116|Co|Str&Pn B
10|116|Co|Str&Pn C
1|117|Se|Ghost B
2|117|Se|Ghost C
3|117|Se|Ghost D
4|117|Se|BetPhl A
5|117|Se|BetPhl B
8|117|Co|Fairy A
9|117|Co|Fairy B
1|118|Vo|Choir B
4|118|Se|Organx A
5|118|Se|Organx B
6|118|Se|Organx C
8|118|Co|EP&StrnA
9|118|Co|EP&StrnB
1|119|Vo|Fragile B
4|119|Se|Varint A
5|119|Se|Varint B
8|119|Co|Loop A
9|119|Co|Loop B
10|119|Co|Loop C
11|119|Co|Loop D
1|120|Co|Haendl B
2|120|Co|Haendl C
4|120|Se|SkyDmn A
5|120|Se|SkyDmn B
8|120|Co|Chldrn A
9|120|Co|Chldrn B
10|120|Co|Chldrn C
1|121|Co|WshUha B
2|121|Co|WshUha C
3|121|Co|WshUha D
4|121|Vo|ooDooo A
5|121|Vo|ooDooo B
6|121|Vo|ooDooo C
7|121|Vo|ooDooo D
8|121|Co|SynEP A
9|121|Co|SynEP B
1|122|Co|Transt B
2|122|Co|Transt C
3|122|Co|Transt D
4|122|Vo|xoMono A
5|122|Vo|xoMono B
6|122|Vo|xoMono C
7|122|Vo|xoMono D
8|122|Co|New808 A
9|122|Co|New808 B
10|122|Co|New808 C
11|122|Co|New808 D
1|123|Dr|KtB900 B
2|123|Dr|KtB900 C
3|123|Dr|KtB900 D
4|123|Vo|Tehlm A
5|123|Vo|Tehlm B
8|123|Sq|uirt A
9|123|Sq|uirt B
1|124|Dr|Kit909 B
2|124|Dr|Kit909 C
3|124|Dr|Kit909 D
4|124|Co|EthnoSpA
5|124|Co|EthnoSpB
6|124|Co|EthnoSpC
7|124|Co|EthnoSpD
8|124|Sq|Einstn A
9|124|Sq|Einstn B
10|124|Sq|Einstn C
11|124|Sq|Einstn D
1|125|Dr|Kit808 B
2|125|Dr|Kit808 C
3|125|Dr|Kit808 D
4|125|Co|IdHitz A
5|125|Co|IdHitz B
6|125|Co|IdHitz C
7|125|Co|IdHitz D
8|125|Sq|Estury A
9|125|Sq|Estury B
1|126|Dr|HipHop B
2|126|Dr|HipHop C
3|126|Dr|HipHop D
4|126|Co|ShmStr A
5|126|Co|ShmStr B
6|126|Co|ShmStr C
7|126|Co|ShmStr D
8|126|Sq|Pulshn A
9|126|Sq|Pulshn B
1|127|Dr|Jungly B
2|127|Dr|Jungly C
3|127|Dr|Jungly D
4|127|Co|DistKk A
5|127|Co|DistKk B
6|127|Co|DistKk C
8|127|Dr|HipSet A
9|127|Dr|HipSet B
10|127|Dr|HipSet C
11|127|Dr|HipSet D
1|128|Dr|Elctrc B
2|128|Dr|Elctrc C
4|128|Co|EuroKt A
5|128|Co|EuroKt B
6|128|Co|EuroKt C
7|128|Co|EuroKt D
8|128|Dr|LfiAna A
9|128|Dr|LfiAna B
)PREBANK";


// PRE cells explicitly marked No Sound in the Yamaha Data List. Sixty selector
// pairs occur in the unfiltered layer archive; five occur in enabled layers and
// the others are only present in muted/unused Performance layer records. PRE02/65
// is an additional blank-cell regression case.
constexpr std::string_view kPreBankNoSoundRows = R"PRENOSOUND(
1|1
1|18
2|1
2|18
2|27
2|34
2|63
2|85
2|88
2|102
3|1
3|18
3|27
3|34
3|38
3|63
3|85
3|88
3|98
3|102
3|103
5|1
5|6
5|54
5|59
5|63
6|1
6|2
6|4
6|6
6|10
6|16
6|48
6|54
6|59
6|63
6|65
6|77
6|120
7|1
7|2
7|4
7|6
7|10
7|16
7|25
7|33
7|48
7|54
7|59
7|63
7|65
7|77
7|103
7|120
9|93
10|1
10|36
11|1
11|2
2|65
)PRENOSOUND";

bool parseSmallNumber(std::string_view text, std::uint8_t& value) noexcept {
    if (text.empty()) return false;
    unsigned parsed = 0;
    for (const char ch : text) {
        if (ch < '0' || ch > '9') return false;
        parsed = parsed * 10u + static_cast<unsigned>(ch - '0');
        if (parsed > 255u) return false;
    }
    value = static_cast<std::uint8_t>(parsed);
    return true;
}

bool isPreBankNoSound(std::uint8_t bank, std::uint8_t program) noexcept {
    std::size_t cursor = 0;
    while (cursor < kPreBankNoSoundRows.size()) {
        const auto end = kPreBankNoSoundRows.find('\n', cursor);
        const auto line = kPreBankNoSoundRows.substr(
            cursor, (end == std::string_view::npos ? kPreBankNoSoundRows.size() : end) - cursor);
        cursor = end == std::string_view::npos ? kPreBankNoSoundRows.size() : end + 1;
        if (line.empty()) continue;
        const auto delimiter = line.find('|');
        if (delimiter == std::string_view::npos) continue;
        std::uint8_t rowBank = 0, rowProgram = 0;
        if (parseSmallNumber(line.substr(0, delimiter), rowBank) &&
            parseSmallNumber(line.substr(delimiter + 1), rowProgram) &&
            rowBank == bank && rowProgram == program) return true;
    }
    return false;
}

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
            } else if (isPreBankNoSound(lsb, programNumber)) {
                result.status = VoiceResolveStatus::NoSound;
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
    case VoiceResolveStatus::NoSound: return "no-sound";
    case VoiceResolveStatus::ValidBankNameNotCatalogued: return "bank-valid-name-pending";
    case VoiceResolveStatus::ProgramOutOfRange: return "program-out-of-range";
    default: return "unsupported-bank";
    }
}

} // namespace cs1x
