#include "cs1x/rom_image.hpp"

#include <utility>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace cs1x {

RomImage::RomImage(std::vector<std::uint8_t> bytes) : bytes_(std::move(bytes)) {}

RomImage RomImage::fromBytes(std::vector<std::uint8_t> bytes) {
    if (bytes.empty()) {
        throw std::invalid_argument("ROM image is empty");
    }
    return RomImage(std::move(bytes));
}

RomImage RomImage::load(const std::string& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw std::runtime_error("Unable to open ROM image: " + path);
    }

    std::vector<std::uint8_t> data;
    for (std::istreambuf_iterator<char> it(input), end; it != end; ++it) {
        data.push_back(static_cast<std::uint8_t>(static_cast<unsigned char>(*it)));
    }
    if (input.bad()) {
        throw std::runtime_error("I/O error while reading ROM image: " + path);
    }
    if (data.empty()) {
        throw std::runtime_error("ROM image is empty: " + path);
    }
    return RomImage(std::move(data));
}

std::uint32_t RomImage::crc32() const noexcept {
    std::uint32_t crc = 0xFFFFFFFFu;
    for (const auto byte : bytes_) {
        crc ^= byte;
        for (int bit = 0; bit < 8; ++bit) {
            const std::uint32_t mask = 0u - (crc & 1u);
            crc = (crc >> 1u) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

} // namespace cs1x
