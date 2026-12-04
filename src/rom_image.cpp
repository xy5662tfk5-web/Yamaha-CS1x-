#include "cs1x/rom_image.hpp"

#include <array>
#include <utility>
#include <fstream>
#include <iterator>
#include <limits>
#include <stdexcept>

namespace cs1x {
namespace {

constexpr std::array<std::uint32_t, 64> kSha256RoundConstants{{
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
    0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
    0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
    0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
    0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
    0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
    0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
    0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
    0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
}};

constexpr std::uint32_t rotateRight(std::uint32_t value,
                                    unsigned amount) noexcept {
    return (value >> amount) | (value << (32u - amount));
}

void sha256Compress(const std::uint8_t* block,
                    std::array<std::uint32_t, 8>& state) noexcept {
    std::array<std::uint32_t, 64> words{};
    for (std::size_t i = 0; i < 16; ++i) {
        const std::size_t offset = i * 4;
        words[i] =
            (static_cast<std::uint32_t>(block[offset]) << 24u) |
            (static_cast<std::uint32_t>(block[offset + 1]) << 16u) |
            (static_cast<std::uint32_t>(block[offset + 2]) << 8u) |
            static_cast<std::uint32_t>(block[offset + 3]);
    }

    for (std::size_t i = 16; i < words.size(); ++i) {
        const std::uint32_t s0 =
            rotateRight(words[i - 15], 7) ^
            rotateRight(words[i - 15], 18) ^
            (words[i - 15] >> 3u);
        const std::uint32_t s1 =
            rotateRight(words[i - 2], 17) ^
            rotateRight(words[i - 2], 19) ^
            (words[i - 2] >> 10u);
        words[i] = words[i - 16] + s0 + words[i - 7] + s1;
    }

    std::uint32_t a = state[0];
    std::uint32_t b = state[1];
    std::uint32_t c = state[2];
    std::uint32_t d = state[3];
    std::uint32_t e = state[4];
    std::uint32_t f = state[5];
    std::uint32_t g = state[6];
    std::uint32_t h = state[7];

    for (std::size_t i = 0; i < words.size(); ++i) {
        const std::uint32_t sum1 =
            rotateRight(e, 6) ^ rotateRight(e, 11) ^ rotateRight(e, 25);
        const std::uint32_t choose = (e & f) ^ (~e & g);
        const std::uint32_t temp1 =
            h + sum1 + choose + kSha256RoundConstants[i] + words[i];
        const std::uint32_t sum0 =
            rotateRight(a, 2) ^ rotateRight(a, 13) ^ rotateRight(a, 22);
        const std::uint32_t majority =
            (a & b) ^ (a & c) ^ (b & c);
        const std::uint32_t temp2 = sum0 + majority;

        h = g;
        g = f;
        f = e;
        e = d + temp1;
        d = c;
        c = b;
        b = a;
        a = temp1 + temp2;
    }

    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
    state[4] += e;
    state[5] += f;
    state[6] += g;
    state[7] += h;
}

} // namespace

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

RomImage RomImage::load(const std::string& path, std::size_t expectedBytes) {
    if (expectedBytes == 0u) {
        throw std::invalid_argument("Expected ROM image size must be non-zero");
    }
    if (expectedBytes >
        static_cast<std::size_t>(std::numeric_limits<std::streamsize>::max())) {
        throw std::length_error("Expected ROM image size exceeds stream limits");
    }

    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw std::runtime_error("Unable to open ROM image: " + path);
    }

    std::vector<std::uint8_t> data(expectedBytes);
    input.read(reinterpret_cast<char*>(data.data()),
               static_cast<std::streamsize>(expectedBytes));
    const auto bytesRead = input.gcount();
    if (input.bad()) {
        throw std::runtime_error("I/O error while reading ROM image: " + path);
    }
    if (bytesRead != static_cast<std::streamsize>(expectedBytes)) {
        throw std::runtime_error(
            "ROM image has invalid size: expected " +
            std::to_string(expectedBytes) + " bytes, got " +
            std::to_string(bytesRead));
    }

    char extraByte = 0;
    if (input.get(extraByte)) {
        throw std::runtime_error(
            "ROM image has invalid size: expected " +
            std::to_string(expectedBytes) + " bytes, got more than expected");
    }
    if (input.bad()) {
        throw std::runtime_error("I/O error while checking ROM image size: " + path);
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

std::array<std::uint8_t, 32> RomImage::sha256() const noexcept {
    std::array<std::uint32_t, 8> state{{
        0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
        0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u
    }};

    const std::size_t fullBlocks = bytes_.size() / 64u;
    for (std::size_t i = 0; i < fullBlocks; ++i) {
        sha256Compress(bytes_.data() + i * 64u, state);
    }

    std::array<std::uint8_t, 128> tail{};
    const std::size_t remainder = bytes_.size() % 64u;
    const std::size_t tailOffset = fullBlocks * 64u;
    for (std::size_t i = 0; i < remainder; ++i) {
        tail[i] = bytes_[tailOffset + i];
    }
    tail[remainder] = 0x80u;

    const std::size_t paddedBytes = remainder < 56u ? 64u : 128u;
    const std::uint64_t bitLength =
        static_cast<std::uint64_t>(bytes_.size()) * 8u;
    for (unsigned i = 0; i < 8; ++i) {
        tail[paddedBytes - 1u - i] =
            static_cast<std::uint8_t>(bitLength >> (i * 8u));
    }

    sha256Compress(tail.data(), state);
    if (paddedBytes == 128u) {
        sha256Compress(tail.data() + 64u, state);
    }

    std::array<std::uint8_t, 32> digest{};
    for (std::size_t i = 0; i < state.size(); ++i) {
        digest[i * 4u] = static_cast<std::uint8_t>(state[i] >> 24u);
        digest[i * 4u + 1u] = static_cast<std::uint8_t>(state[i] >> 16u);
        digest[i * 4u + 2u] = static_cast<std::uint8_t>(state[i] >> 8u);
        digest[i * 4u + 3u] = static_cast<std::uint8_t>(state[i]);
    }
    return digest;
}

RomDigest RomImage::digest() const noexcept {
    return {crc32(), sha256()};
}

std::string RomDigest::sha256Hex() const {
    constexpr char kHexDigits[] = "0123456789abcdef";
    std::string result;
    result.reserve(sha256.size() * 2u);
    for (const auto byte : sha256) {
        result.push_back(kHexDigits[(byte >> 4u) & 0x0fu]);
        result.push_back(kHexDigits[byte & 0x0fu]);
    }
    return result;
}

std::string RomImage::sha256Hex() const {
    return RomDigest{0u, sha256()}.sha256Hex();
}

} // namespace cs1x
