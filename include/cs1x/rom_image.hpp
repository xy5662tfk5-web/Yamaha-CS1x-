#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace cs1x {

struct RomDigest {
    std::uint32_t crc32{};
};

// Lightweight binary image container. This class does not identify a dump as
// genuine Yamaha data; it only reads bytes and computes CRC-32 for comparison
// with independently verified reference values.
class RomImage {
public:
    static RomImage load(const std::string& path);
    static RomImage fromBytes(std::vector<std::uint8_t> bytes);

    const std::vector<std::uint8_t>& bytes() const noexcept { return bytes_; }
    std::size_t size() const noexcept { return bytes_.size(); }
    std::uint32_t crc32() const noexcept;

private:
    explicit RomImage(std::vector<std::uint8_t> bytes);
    std::vector<std::uint8_t> bytes_;
};

} // namespace cs1x
