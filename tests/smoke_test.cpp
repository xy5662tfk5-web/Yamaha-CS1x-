#include "cs1x/rom_image.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>

int main() {
    // CRC-32/ISO-HDLC known-answer test for the string "123456789".
    // Keep this independent of any copyrighted ROM content.
    const std::vector<std::uint8_t> test = {'1','2','3','4','5','6','7','8','9'};
    std::uint32_t crc = 0xFFFFFFFFu;
    for (const auto byte : test) {
        crc ^= byte;
        for (int bit = 0; bit < 8; ++bit) {
            const std::uint32_t mask = 0u - (crc & 1u);
            crc = (crc >> 1u) ^ (0xEDB88320u & mask);
        }
    }
    crc = ~crc;
    assert(crc == 0xCBF43926u);
    std::cout << "CS1x scaffold smoke test passed.\n";
    return 0;
}
