#pragma once


#include "../config.hpp"
#include <atomic>
#include <cstddef>
#include <new>
#include <utility>

namespace vectormq {

template <typename T>
struct alignas(cache_line_size) cache_aligned {
    T value;

    cache_aligned() = default;
    explicit cache_aligned(const T& v) : value(v) {}
    explicit cache_aligned(T&& v) : value(std::move(v)) {}

    operator T&() noexcept { return value; }
    operator const T&() const noexcept { return value; }

    T* operator->() noexcept { return &value; }
    const T* operator->() const noexcept { return &value; }

    T& operator*() noexcept { return value; }
    const T& operator*() const noexcept { return value; }
};

template <std::size_t UsedBytes>
struct cache_line_padding {
    static_assert(UsedBytes <= cache_line_size, "UsedBytes exceeds cache line size");
    static constexpr std::size_t padding_size = cache_line_size - UsedBytes;
    char padding[padding_size > 0 ? padding_size : 1];
};

template <>
struct cache_line_padding<cache_line_size> {};

template <typename IndexType>
struct alignas(cache_line_size) producer_state {
    std::atomic<IndexType> head{0};
    IndexType cached_tail{0};
    char padding[cache_line_size - sizeof(std::atomic<IndexType>) - sizeof(IndexType)];
};

template <typename IndexType>
struct alignas(cache_line_size) consumer_state {
    std::atomic<IndexType> tail{0};
    IndexType cached_head{0};
    char padding[cache_line_size - sizeof(std::atomic<IndexType>) - sizeof(IndexType)];
};

template <typename T, typename IndexType>
struct alignas(cache_line_size) queue_metadata {
    IndexType capacity{0};
    IndexType mask{0};
    T* slots{nullptr};
    char padding[cache_line_size - sizeof(IndexType) * 2 - sizeof(T*)];
};

static_assert(sizeof(producer_state<std::size_t>) == cache_line_size);
static_assert(sizeof(consumer_state<std::size_t>) == cache_line_size);
static_assert(alignof(producer_state<std::size_t>) == cache_line_size);
static_assert(alignof(consumer_state<std::size_t>) == cache_line_size);

} // namespace vectormq

