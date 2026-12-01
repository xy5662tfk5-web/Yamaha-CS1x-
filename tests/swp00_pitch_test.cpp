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
