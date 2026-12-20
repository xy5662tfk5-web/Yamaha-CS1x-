#pragma once

#include "cs1x/swp00_wave_bus_map.hpp"
#include "cs1x/fixed_string.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace cs1x {

enum class Swp00SampleFormat : std::uint8_t {
    Pcm16 = 0,
    Pcm12 = 1,
    Pcm8 = 2,
    Compressed8 = 3
};

enum class SampleMapStatus : std::uint8_t {
    Valid,
    InvalidId,
    InvalidAddress,
    InvalidLength,
    InvalidFormat,
    InvalidAnchor,
    Unmapped,
    EvidenceNotVerified,
    DuplicateId
};

struct Awm2SampleRecord {
    std::string id;
    std::string name;

    // Encoded byte span in the 24-bit SWP00 logical waveform address space.
    std::uint32_t dataAddress{};
    std::uint32_t encodedByteLength{};

    // SWP00 streaming block semantics:
    // loopAnchorAddress points to sample position 0. SWP00 key-on begins at
    // sample position -preLoopSamples. Those samples are read before the
    // anchor. If loopSamples is non-zero, positions [0, loopSamples) loop.
    // If loopSamples == 0, SWP00 is one-shot: it stops on reaching position 0
    // after a non-empty pre-loop, or after rendering position 0 once when
    // preLoopSamples is also zero. Linear interpolation reads the next sample
    // position, so encodedByteLength must include that guard data.
    std::uint32_t loopAnchorAddress{};
    std::uint32_t preLoopSamples{};
    std::uint32_t loopSamples{};

    Swp00SampleFormat format{Swp00SampleFormat::Pcm16};
    std::uint8_t formatControl{}; // full SWP00 format register, including low six control bits
    WaveMapEvidence evidence{WaveMapEvidence::Hypothesis};
    std::string sourceNote;
};

struct SampleMapValidation {
    SampleMapStatus status{SampleMapStatus::InvalidId};
    FixedString<255> message;

    bool valid() const noexcept { return status == SampleMapStatus::Valid; }
};


struct Swp00SampleRegisterWrite {
    std::uint16_t address{};
    std::uint8_t value{};
};

// Produces the SWP00 streaming-block writes for one voice. The sample record
// and its complete encoded span must pass the evidence-aware bus-map validator.
bool encodeSwp00SampleRegisterWrites(
    const Awm2SampleRecord& record,
    std::uint8_t channel,
    const Swp00WaveBusMap& busMap,
    std::array<Swp00SampleRegisterWrite, 8>& writes,
    bool allowHypothesis = false,
    std::string* error = nullptr);
bool encodeSwp00SampleRegisterWrites(
    const Awm2SampleRecord& record,
    std::uint8_t channel,
    const Swp00WaveBusMap& busMap,
    std::array<Swp00SampleRegisterWrite, 8>& writes,
    bool allowHypothesis,
    FixedString<255>* error);

struct Swp00SampleReadFootprint {
    // Signed byte offsets relative to loopAnchorAddress. start is inclusive,
    // end is exclusive. This covers the nominal source-position sweep and
    // every 16-bit/byte read used by the SWP00 interpolation decoder.
    std::int64_t startOffsetFromLoopAnchor{};
    std::int64_t endOffsetFromLoopAnchor{};
};

class Awm2SampleMap {
public:
    // Exact nominal SWP00 streaming-block read footprint, including the
    // format-specific interpolation neighbour and possible extra PCM sample
    // after fractional loop wrap. It is not a worst-case bound for arbitrary
    // pitch ratios that can skip multiple source positions per output frame.
    static bool calculateReadFootprint(
        std::uint32_t preLoopSamples,
        std::uint32_t loopSamples,
        std::uint8_t formatControl,
        Swp00SampleReadFootprint& footprint) noexcept;
    // Packed bytes for a contiguous run of samples (without a following
    // interpolation guard sample).
    static std::size_t minimumEncodedBytes(std::uint64_t sampleCount,
                                           Swp00SampleFormat format) noexcept;

    // Coarse payload-size estimate retained for callers that need a
    // format-only byte count. PCM12 rounds each side to whole 4-sample/6-byte
    // groups. It does not account for the low-six-bit loop adjustment and is
    // not used by validate(); use calculateReadFootprint() for address bounds.
    static std::size_t minimumEncodedSpanBytes(std::uint64_t preLoopSamples,
                                               std::uint64_t loopSamples,
                                               Swp00SampleFormat format) noexcept;

    SampleMapValidation validate(const Awm2SampleRecord& record,
                                 const Swp00WaveBusMap& busMap,
                                 bool allowHypothesis = false) const;

    SampleMapValidation add(const Awm2SampleRecord& record,
                            const Swp00WaveBusMap& busMap,
                            bool allowHypothesis = false);

    const Awm2SampleRecord* find(std::string_view id) const noexcept;
    const std::vector<Awm2SampleRecord>& records() const noexcept { return records_; }
    void clear() noexcept { records_.clear(); }

private:
    std::vector<Awm2SampleRecord> records_;
};

} // namespace cs1x
