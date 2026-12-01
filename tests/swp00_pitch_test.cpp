#include "cs1x/swp00_pitch.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>

int main() {
    using namespace cs1x;

    assert(decodeSwp00PitchStep(0x0800) == 32768);
    assert(decodeSwp00PitchStep(0x1800) == 65536);
    assert(decodeSwp00PitchStep(0xf800) == 16384);
    assert(decodeSwp00PitchStep(0x0c00) == 49152);
    assert(decodeSwp00PitchStep(0x0000) == 0);
    assert(decodeSwp00PitchStep(0x7fff) == (0x0fffU << 11));

    const auto unity = encodeSwp00PitchStep(32768);
    assert(unity && *unity == 0x0800);
    assert(decodeSwp00PitchStep(*unity) == 32768);

    const auto octaveUp = transposeSwp00PitchWord(0x0800, 12, 0);
    const auto octaveDown = transposeSwp00PitchWord(0x0800, -12, 0);
    assert(octaveUp && decodeSwp00PitchStep(*octaveUp) == 65536);
    assert(octaveDown && decodeSwp00PitchStep(*octaveDown) == 16384);

    const auto fifth = transposeSwp00PitchWord(0x0800, 7, 0);
    assert(fifth);
    const auto fifthStep = decodeSwp00PitchStep(*fifth);
    // Seven semitones is a perfect fifth (2^(7/12)); SWP00's pitch word
    // is a finite mantissa/exponent approximation of the requested ratio.
    assert(fifthStep > 49000 && fifthStep < 49200);

    const auto cents = transposeSwp00PitchWord(0x0800, 0, 100);
    const auto semitone = transposeSwp00PitchWord(0x0800, 1, 0);
    assert(cents && semitone);
    assert(decodeSwp00PitchStep(*cents) == decodeSwp00PitchStep(*semitone));

    const auto detuneZero = offsetSwp00PitchWordByDetuneTenthsHz(0x0800, 69, 0, 0);
    assert(detuneZero && *detuneZero == 0x0800);
    const auto detunePlusOneHz = offsetSwp00PitchWordByDetuneTenthsHz(0x0800, 69, 0, 10);
    const auto detuneMinusOneHz = offsetSwp00PitchWordByDetuneTenthsHz(0x0800, 69, 0, -10);
    assert(detunePlusOneHz && detuneMinusOneHz);
    const auto plusStep = decodeSwp00PitchStep(*detunePlusOneHz);
    const auto minusStep = decodeSwp00PitchStep(*detuneMinusOneHz);
    assert(plusStep > 32768 && plusStep < 33000);
    assert(minusStep < 32768 && minusStep > 32500);
    const auto fineTuneBase = transposeSwp00PitchWord(0x0800, 0, 25);
    assert(fineTuneBase);
    const auto detuneWithFineTune =
        offsetSwp00PitchWordByDetuneTenthsHz(*fineTuneBase, 69, 25, 10);
    assert(detuneWithFineTune);
    assert(decodeSwp00PitchStep(*detuneWithFineTune) >
           decodeSwp00PitchStep(*fineTuneBase));
    assert(!offsetSwp00PitchWordByDetuneTenthsHz(0x0800, 0, 0, -128));
    assert(!offsetSwp00PitchWordByDetuneTenthsHz(0x0000, 69, 0, 10));

    // RPN 00/01 keeps all 14-bit Fine Tune resolution: value 0x2000
    // is center, 0x0000 is -100 cents and 0x3FFF is +99.9878 cents.
    const auto rpnFineCenter =
        transposeSwp00PitchWordWithRpnTuning(0x0800, 0, 0, 0);
    assert(rpnFineCenter && *rpnFineCenter == 0x0800);
    const auto rpnFineMin =
        transposeSwp00PitchWordWithRpnTuning(0x0800, 0, -8192, 0);
    const auto minusOneSemitone = transposeSwp00PitchWord(0x0800, -1, 0);
    assert(rpnFineMin && minusOneSemitone &&
           *rpnFineMin == *minusOneSemitone);
    const auto rpnFineMax =
        transposeSwp00PitchWordWithRpnTuning(0x0800, 0, 8191, 0);
    const auto plusOneSemitone = transposeSwp00PitchWord(0x0800, 1, 0);
    assert(rpnFineMax && plusOneSemitone);
    const auto rpnFineMaxStep = decodeSwp00PitchStep(*rpnFineMax);
    const auto plusOneSemitoneStep = decodeSwp00PitchStep(*plusOneSemitone);
    const auto rpnFineQuantizationError =
        rpnFineMaxStep > plusOneSemitoneStep
            ? rpnFineMaxStep - plusOneSemitoneStep
            : plusOneSemitoneStep - rpnFineMaxStep;
    assert(rpnFineQuantizationError <= 1);

    // RPN 00/02 is integer semitone tuning, centered at Data Entry 40h.
    const auto rpnCoarseUp =
        transposeSwp00PitchWordWithRpnTuning(0x0800, 24, 0, 0);
    const auto twoOctavesUp = transposeSwp00PitchWord(0x0800, 24, 0);
    const auto rpnCoarseDown =
        transposeSwp00PitchWordWithRpnTuning(0x0800, -24, 0, 0);
    const auto twoOctavesDown = transposeSwp00PitchWord(0x0800, -24, 0);
    assert(rpnCoarseUp && twoOctavesUp && *rpnCoarseUp == *twoOctavesUp);
    assert(rpnCoarseDown && twoOctavesDown && *rpnCoarseDown == *twoOctavesDown);
    const auto combinedRpnTune =
        transposeSwp00PitchWordWithRpnTuning(0x0800, 5, 4096, 0);
    const auto combinedReference = transposeSwp00PitchWord(0x0800, 5, 50);
    assert(combinedRpnTune && combinedReference &&
           *combinedRpnTune == *combinedReference);
    assert(!transposeSwp00PitchWordWithRpnTuning(0x0800, 25, 0, 0));
    assert(!transposeSwp00PitchWordWithRpnTuning(0x0800, 0, 8192, 0));

    // Portamento interpolation is logarithmic in pitch/frequency, not
    // linear in encoded register bytes. Frame 0 retains the source and the
    // terminal frame lands exactly on the target word.
    const auto portamentoTarget = transposeSwp00PitchWord(0x0f00, 12, 0);
    assert(portamentoTarget);
    const auto portamentoStart =
        interpolateSwp00PitchWord(0x0f00, *portamentoTarget, 0, 8);
    const auto portamentoMiddle =
        interpolateSwp00PitchWord(0x0f00, *portamentoTarget, 4, 8);
    const auto portamentoEnd =
        interpolateSwp00PitchWord(0x0f00, *portamentoTarget, 8, 8);
    assert(portamentoStart && *portamentoStart == 0x0f00);
    assert(portamentoMiddle && *portamentoMiddle != 0x0f00 &&
           *portamentoMiddle != *portamentoTarget);
    assert(portamentoEnd && *portamentoEnd == *portamentoTarget);
    const auto immediatePortamento =
        interpolateSwp00PitchWord(0x0f00, *portamentoTarget, 0, 0);
    assert(immediatePortamento && *immediatePortamento == *portamentoTarget);
    assert(!interpolateSwp00PitchWord(0x0000, *portamentoTarget, 1, 8));

    const auto halfSemitone = transposeSwp00PitchWord(0x0800, 0, 50);
    assert(halfSemitone);
    const auto halfStep = decodeSwp00PitchStep(*halfSemitone);
    assert(halfStep > 32768 && halfStep < 65536);

    const auto low = transposeSwp00PitchWord(0x0800, -96, 0);
    assert(low && decodeSwp00PitchStep(*low) == 128);
    assert(!transposeSwp00PitchWord(0x0000, 0, 0));
    assert(!encodeSwp00PitchStep(0));
    assert(!encodeSwp00PitchStep((0x0fffU << 11) + 1U));
    assert(!transposeSwp00PitchWord(0x0800, 127, 0));

    for (const std::uint32_t step : {128U, 256U, 4096U, 16384U, 32768U,
                                     49152U, 65536U, 131072U, 1048576U}) {
        const auto encoded = encodeSwp00PitchStep(step);
        assert(encoded);
        assert(decodeSwp00PitchStep(*encoded) == step);
    }

    std::cout << "SWP00 pitch encoding/transposition tests passed.\n";
    return 0;
}
