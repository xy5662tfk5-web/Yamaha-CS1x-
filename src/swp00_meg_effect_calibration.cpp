#include "cs1x/swp00_meg_effect_calibration.hpp"

#include <algorithm>
#include <utility>

namespace cs1x {

Swp00MegEffectCalibration::Profile Swp00MegEffectCalibration::makeProfile(
    const XgEffect1State& effect1,
    const Swp00MegEffectImage& image,
    WaveMapEvidence evidence,
    std::string sourceNote) {
    Profile profile;
    profile.effectBytes = effect1.raw();
    for (std::size_t i = 0; i < XgEffect1State::rawSize; ++i)
        profile.present[i] = effect1.hasValue(static_cast<std::uint8_t>(i));
    profile.image = image;
    profile.evidence = evidence;
    profile.source = std::move(sourceNote);
    profile.configured = true;
    return profile;
}

bool Swp00MegEffectCalibration::matches(
    const Profile& profile,
    const XgEffect1State& effect1) noexcept {
    if (!profile.configured || profile.evidence != WaveMapEvidence::DumpVerified)
        return false;

    const auto& raw = effect1.raw();
    for (std::size_t i = 0; i < XgEffect1State::rawSize; ++i) {
        const auto offset = static_cast<std::uint8_t>(i);
        if (profile.effectBytes[i] != raw[i] ||
            profile.present[i] != effect1.hasValue(offset))
            return false;
    }
    return true;
}

bool Swp00MegEffectCalibration::addProfile(
    const XgEffect1State& effect1,
    const Swp00MegEffectImage& image,
    WaveMapEvidence evidence,
    std::string sourceNote,
    std::string* error) {
    if (error)
        error->clear();

    if (evidence != WaveMapEvidence::DumpVerified) {
        if (error)
            *error = "XG Effect1 to SWP00 MEG mapping requires dump/firmware-verified evidence";
        return false;
    }
    if (sourceNote.find_first_not_of(" \t\r\n") == std::string::npos) {
        if (error)
            *error = "MEG calibration requires a non-empty provenance note";
        return false;
    }

    // Replace an existing exact-key profile instead of allowing two conflicting
    // MEG images to be selected nondeterministically for the same XG state.
    for (auto& profile : profiles_) {
        if (matches(profile, effect1)) {
            profile = makeProfile(
                effect1, image, evidence, std::move(sourceNote));
            return true;
        }
    }

    if (profileCount_ >= profileCapacity) {
        if (error)
            *error = "MEG calibration profile capacity is full";
        return false;
    }

    auto slot = std::find_if(
        profiles_.begin(), profiles_.end(),
        [](const Profile& profile) { return !profile.configured; });
    if (slot == profiles_.end()) {
        if (error)
            *error = "No free MEG calibration profile slot";
        return false;
    }

    *slot = makeProfile(effect1, image, evidence, std::move(sourceNote));
    ++profileCount_;
    return true;
}

void Swp00MegEffectCalibration::clear() noexcept {
    for (auto& profile : profiles_)
        profile = Profile{};
    profileCount_ = 0;
}

const Swp00MegEffectImage* Swp00MegEffectCalibration::find(
    const XgEffect1State& effect1) const noexcept {
    for (const auto& profile : profiles_) {
        if (matches(profile, effect1))
            return &profile.image;
    }
    return nullptr;
}

std::string_view Swp00MegEffectCalibration::sourceNote(
    const XgEffect1State& effect1) const noexcept {
    for (const auto& profile : profiles_) {
        if (matches(profile, effect1))
            return profile.source;
    }
    return {};
}

namespace {
template <typename ErrorString>
bool applySwp00MegEffectImage(
    const Swp00MegEffectCalibration& calibration,
    const XgEffect1State& effect1,
    Swp00& swp,
    ErrorString* error) {
    if (error)
        error->clear();

    const auto* image = calibration.find(effect1);
    if (!image) {
        if (error)
            *error = "No dump/firmware-verified MEG image matches the complete XG Effect1 state";
        return false;
    }

    for (std::size_t i = 0; i < image->offsetBytes.size(); ++i) {
        swp.write_register(
            static_cast<std::uint16_t>(0x180U + i), image->offsetBytes[i]);
    }
    for (std::size_t i = 0; i < image->constantBytes.size(); ++i) {
        swp.write_register(
            static_cast<std::uint16_t>(0x200U + i), image->constantBytes[i]);
    }

    // Select the native MEG datapath only after its complete coefficient image
    // is installed. The image control byte is preserved verbatim from capture.
    swp.write_register(0x04, image->control);
    return true;
}
} // namespace

bool Swp00MegEffectCalibration::apply(
    const XgEffect1State& effect1,
    Swp00& swp,
    std::string* error) const {
    return applySwp00MegEffectImage(*this, effect1, swp, error);
}

bool Swp00MegEffectCalibration::apply(
    const XgEffect1State& effect1,
    Swp00& swp,
    FixedString<255>* error) const {
    return applySwp00MegEffectImage(*this, effect1, swp, error);
}

} // namespace cs1x
