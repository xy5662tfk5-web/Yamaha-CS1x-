#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace cs1x {

struct RomDigest {
    std::uint32_t crc32{};
    std::array<std::uint8_t, 32> sha256{};

    std::string sha256Hex() const;
};

// Lightweight binary image container. Digests identify byte-for-byte images
// for reproducibility; they do not establish that a dump is genuine Yamaha
// data or that its address wiring is known.
class RomImage {
public:
    static RomImage load(const std::string& path);
    // Bounded loader for known physical chips: reads exactly expectedBytes
    // and rejects short/oversized files before allocating an unbounded buffer.
    static RomImage load(const std::string& path, std::size_t expectedBytes);
    static RomImage fromBytes(std::vector<std::uint8_t> bytes);

    const std::vector<std::uint8_t>& bytes() const noexcept { return bytes_; }
    std::size_t size() const noexcept { return bytes_.size(); }
    std::uint32_t crc32() const noexcept;
    std::array<std::uint8_t, 32> sha256() const noexcept;
    RomDigest digest() const noexcept;
    std::string sha256Hex() const;

private:
    explicit RomImage(std::vector<std::uint8_t> bytes);
    std::vector<std::uint8_t> bytes_;
};

} // namespace cs1x
