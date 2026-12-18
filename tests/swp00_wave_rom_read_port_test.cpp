#include "cs1x/swp00_wave_rom_read_port.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>

int main() {
    using cs1x::Swp00WaveRomReadPort;

    assert(Swp00WaveRomReadPort::accessControlOffset == 0x02);
    assert(Swp00WaveRomReadPort::dataValueOffset == 0x03);
    assert(Swp00WaveRomReadPort::addressChannel == 31);

    // The rchan() decode formula selects channel 31 at the upper end of each
    // address register's 32-channel bank.
    assert(Swp00WaveRomReadPort::addressHighOffset() == 0x63f);
    assert(Swp00WaveRomReadPort::addressMiddleOffset() == 0x67e);
    assert(Swp00WaveRomReadPort::addressLowOffset() == 0x67f);

    constexpr auto wave1End =
        Swp00WaveRomReadPort::encodeAddress(0x3fffff);
    assert(wave1End.high == 0x3f);
    assert(wave1End.middle == 0xff);
    assert(wave1End.low == 0xff);

    constexpr auto ic21CandidateBase =
        Swp00WaveRomReadPort::encodeAddress(0x400000);
    assert(ic21CandidateBase.high == 0x40);
    assert(ic21CandidateBase.middle == 0x00);
    assert(ic21CandidateBase.low == 0x00);

    constexpr auto ic21CandidateEnd =
        Swp00WaveRomReadPort::encodeAddress(0x47ffff);
    assert(ic21CandidateEnd.high == 0x47);
    assert(ic21CandidateEnd.middle == 0xff);
    assert(ic21CandidateEnd.low == 0xff);

    constexpr auto maxAddress =
        Swp00WaveRomReadPort::encodeAddress(0xffffff);
    assert(maxAddress.high == 0xff &&
           maxAddress.middle == 0xff &&
           maxAddress.low == 0xff);
    assert(Swp00WaveRomReadPort::validAddress(0x47ffff));
    assert(!Swp00WaveRomReadPort::validAddress(0x1000000));

    // This deliberately documents the remaining hardware uncertainty:
    // MAME returns a non-busy status but does not model the real access latch.
    static_assert(Swp00WaveRomReadPort::dataPortReadAdvancesAddress);
    static_assert(!Swp00WaveRomReadPort::busyHandshakeFullyModelled);

    std::cout << "SWP00 Wave ROM read-port map tests passed.\n";
    return 0;
}
