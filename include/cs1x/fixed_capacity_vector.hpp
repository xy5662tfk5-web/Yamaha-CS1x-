#pragma once

#include <array>
#include <cassert>
#include <cstddef>
#include <utility>

namespace cs1x {

// Small vector-like container for bounded result data. All T objects are
// constructed up front; clear() resets only the logical size so members such
// as std::string retain their internal capacity for a later caller-owned reuse.
template <typename T, std::size_t Capacity>
class FixedCapacityVector {
    static_assert(Capacity > 0, "FixedCapacityVector capacity must be non-zero");

public:
    using value_type = T;
    using size_type = std::size_t;
    using iterator = T*;
    using const_iterator = const T*;

    constexpr size_type capacity() const noexcept { return Capacity; }
    constexpr size_type max_size() const noexcept { return Capacity; }
    size_type size() const noexcept { return size_; }
    bool empty() const noexcept { return size_ == 0; }
    bool overflowed() const noexcept { return overflowed_; }

    // Compatibility with std::vector call sites. No allocation is performed.
    void reserve(size_type requested) noexcept {
        if (requested > Capacity)
            overflowed_ = true;
        assert(requested <= Capacity);
    }

    // Keeps all constructed objects alive, retaining nested member capacities.
    void clear() noexcept {
        size_ = 0;
        overflowed_ = false;
    }

    bool push_back(const T& value) {
        if (size_ >= Capacity) {
            overflowed_ = true;
            assert(size_ < Capacity);
            return false;
        }
        items_[size_] = value;
        ++size_;
        return true;
    }

    // Copy into the persistent slot instead of moving over it. For reusable
    // result buffers this lets string-like members keep their previous capacity.
    bool push_back(T&& value) {
        return push_back(static_cast<const T&>(value));
    }

    template <typename... Args>
    T* emplace_back(Args&&... args) {
        if (size_ >= Capacity) {
            overflowed_ = true;
            assert(size_ < Capacity);
            return nullptr;
        }
        items_[size_] = T(std::forward<Args>(args)...);
        return &items_[size_++];
    }

    T& operator[](size_type index) noexcept {
        assert(index < size_);
        return items_[index];
    }
    const T& operator[](size_type index) const noexcept {
        assert(index < size_);
        return items_[index];
    }

    T& front() noexcept {
        assert(size_ != 0);
        return items_[0];
    }
    const T& front() const noexcept {
        assert(size_ != 0);
        return items_[0];
    }
    T& back() noexcept {
        assert(size_ != 0);
        return items_[size_ - 1];
    }
    const T& back() const noexcept {
        assert(size_ != 0);
        return items_[size_ - 1];
    }

    iterator begin() noexcept { return items_.data(); }
    const_iterator begin() const noexcept { return items_.data(); }
    const_iterator cbegin() const noexcept { return items_.data(); }
    iterator end() noexcept { return items_.data() + size_; }
    const_iterator end() const noexcept { return items_.data() + size_; }
    const_iterator cend() const noexcept { return items_.data() + size_; }

    T* data() noexcept { return items_.data(); }
    const T* data() const noexcept { return items_.data(); }

private:
    std::array<T, Capacity> items_{};
    size_type size_{};
    bool overflowed_{};
};

} // namespace cs1x
