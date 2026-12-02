#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <string_view>

namespace cs1x {

// Owning, bounded string for data that must travel with audio-thread state.
// Assignment never allocates; overflow is explicit and never silently truncated.
template <std::size_t Capacity>
class FixedString {
    static_assert(Capacity > 0, "FixedString capacity must be non-zero");

public:
    static constexpr std::size_t capacity() noexcept { return Capacity; }
    static constexpr std::size_t max_size() noexcept { return Capacity; }
    std::size_t size() const noexcept { return size_; }
    bool empty() const noexcept { return size_ == 0; }
    bool overflowed() const noexcept { return overflowed_; }

    const char* c_str() const noexcept { return bytes_.data(); }
    const char* data() const noexcept { return bytes_.data(); }
    char* data() noexcept { return bytes_.data(); }

    std::string_view view() const noexcept {
        return std::string_view(bytes_.data(), size_);
    }
    operator std::string_view() const noexcept { return view(); }

    bool assign(std::string_view value) noexcept {
        if (value.size() > Capacity) {
            clear();
            overflowed_ = true;
            return false;
        }
        std::copy(value.begin(), value.end(), bytes_.begin());
        size_ = value.size();
        bytes_[size_] = '\0';
        overflowed_ = false;
        return true;
    }

    bool assign(std::size_t count, char value) noexcept {
        if (count > Capacity) {
            clear();
            overflowed_ = true;
            return false;
        }
        std::fill_n(bytes_.begin(), count, value);
        size_ = count;
        bytes_[size_] = '\0';
        overflowed_ = false;
        return true;
    }

    FixedString& operator=(std::string_view value) noexcept {
        assign(value);
        return *this;
    }

    void clear() noexcept {
        size_ = 0;
        bytes_[0] = '\0';
        overflowed_ = false;
    }

    friend bool operator==(const FixedString& lhs,
                           std::string_view rhs) noexcept {
        return lhs.view() == rhs;
    }
    friend bool operator==(std::string_view lhs,
                           const FixedString& rhs) noexcept {
        return lhs == rhs.view();
    }
    friend bool operator!=(const FixedString& lhs,
                           std::string_view rhs) noexcept {
        return !(lhs == rhs);
    }
    friend bool operator!=(std::string_view lhs,
                           const FixedString& rhs) noexcept {
        return !(lhs == rhs);
    }

private:
    std::array<char, Capacity + 1> bytes_{};
    std::size_t size_{};
    bool overflowed_{};
};

} // namespace cs1x
