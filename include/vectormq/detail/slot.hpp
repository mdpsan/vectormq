#pragma once


#include "../config.hpp"
#include <atomic>
#include <cstddef>
#include <new>
#include <type_traits>

namespace vectormq::detail {

template <typename T>
struct spsc_slot {
    alignas(alignof(T)) unsigned char storage[sizeof(T)];

    template <typename... Args>
    void construct(Args&&... args) {
        ::new (static_cast<void*>(storage)) T(std::forward<Args>(args)...);
    }

    void destroy() noexcept {
        reinterpret_cast<T*>(storage)->~T();
    }

    T* ptr() noexcept {
        return std::launder(reinterpret_cast<T*>(storage));
    }

    const T* ptr() const noexcept {
        return std::launder(reinterpret_cast<const T*>(storage));
    }

    T& ref() noexcept { return *ptr(); }

    const T& ref() const noexcept { return *ptr(); }

    T move_out() noexcept(std::is_nothrow_move_constructible_v<T>) {
        T value = std::move(*ptr());
        destroy();
        return value;
    }
};

template <typename T>
struct alignas(cache_line_size) mpmc_slot {
    std::atomic<std::size_t> sequence;
    alignas(alignof(T)) unsigned char storage[sizeof(T)];

    mpmc_slot() noexcept : sequence(0) {}

    template <typename... Args>
    void construct(Args&&... args) {
        ::new (static_cast<void*>(storage)) T(std::forward<Args>(args)...);
    }

    void destroy() noexcept {
        reinterpret_cast<T*>(storage)->~T();
    }

    T* ptr() noexcept {
        return std::launder(reinterpret_cast<T*>(storage));
    }

    const T* ptr() const noexcept {
        return std::launder(reinterpret_cast<const T*>(storage));
    }

    T& ref() noexcept { return *ptr(); }
    const T& ref() const noexcept { return *ptr(); }

    T move_out() noexcept(std::is_nothrow_move_constructible_v<T>) {
        T value = std::move(*ptr());
        destroy();
        return value;
    }
};

} // namespace vectormq::detail

