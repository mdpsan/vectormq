#pragma once


#include "../config.hpp"
#include "../core/cache_line.hpp"
#include "../detail/slot.hpp"
#include "../memory/aligned_allocator.hpp"

#include <atomic>
#include <bit>
#include <cstddef>
#include <memory>
#include <optional>
#include <type_traits>

namespace vectormq {

template <typename T, typename Allocator = aligned_allocator<detail::spsc_slot<T>>>
class spsc_queue {
public:
    using value_type = T;
    using size_type = std::size_t;
    using allocator_type = Allocator;

    static_assert(std::is_nothrow_destructible_v<T>, "T must be nothrow destructible");

    explicit spsc_queue(size_type capacity, const Allocator& alloc = Allocator())
        : allocator_(alloc) {
        capacity_ = std::bit_ceil(capacity);
        mask_ = capacity_ - 1;
        slots_ = std::allocator_traits<Allocator>::allocate(allocator_, capacity_);

        for (size_type i = 0; i < capacity_; ++i) {
            new (&slots_[i]) detail::spsc_slot<T>();
        }
    }

    ~spsc_queue() {
        size_type head = head_.load(std::memory_order_relaxed);
        size_type tail = tail_.load(std::memory_order_relaxed);

        while (head != tail) {
            slots_[head & mask_].destroy();
            ++head;
        }

        std::allocator_traits<Allocator>::deallocate(allocator_, slots_, capacity_);
    }

    spsc_queue(const spsc_queue&) = delete;
    spsc_queue& operator=(const spsc_queue&) = delete;
    spsc_queue(spsc_queue&&) = delete;
    spsc_queue& operator=(spsc_queue&&) = delete;

    template <typename... Args>
    [[nodiscard]] bool try_emplace(Args&&... args) noexcept(
        std::is_nothrow_constructible_v<T, Args...>) {
        const size_type head = head_.load(std::memory_order_relaxed);
        const size_type next_head = head + 1;

        if (next_head - cached_tail_ > capacity_) {
            cached_tail_ = tail_.load(std::memory_order_acquire);
            if (next_head - cached_tail_ > capacity_) {
                return false;
            }
        }

        slots_[head & mask_].construct(std::forward<Args>(args)...);
        head_.store(next_head, std::memory_order_release);
        return true;
    }

    [[nodiscard]] bool try_push(const T& value) noexcept(
        std::is_nothrow_copy_constructible_v<T>) {
        return try_emplace(value);
    }

    [[nodiscard]] bool try_push(T&& value) noexcept(
        std::is_nothrow_move_constructible_v<T>) {
        return try_emplace(std::move(value));
    }

    [[nodiscard]] std::optional<T> try_pop() noexcept(
        std::is_nothrow_move_constructible_v<T>) {
        const size_type tail = tail_.load(std::memory_order_relaxed);

        if (cached_head_ == tail) {
            cached_head_ = head_.load(std::memory_order_acquire);
            if (cached_head_ == tail) {
                return std::nullopt;
            }
        }

        T value = slots_[tail & mask_].move_out();
        tail_.store(tail + 1, std::memory_order_release);
        return value;
    }

    [[nodiscard]] bool try_pop(T& value) noexcept(
        std::is_nothrow_move_assignable_v<T>) {
        const size_type tail = tail_.load(std::memory_order_relaxed);

        if (cached_head_ == tail) {
            cached_head_ = head_.load(std::memory_order_acquire);
            if (cached_head_ == tail) {
                return false;
            }
        }

        value = slots_[tail & mask_].move_out();
        tail_.store(tail + 1, std::memory_order_release);
        return true;
    }

    template <typename InputIt>
    size_type try_push_bulk(InputIt first, InputIt last) noexcept(
        std::is_nothrow_copy_constructible_v<T>) {
        const size_type head = head_.load(std::memory_order_relaxed);
        size_type available = capacity_ - (head - cached_tail_);

        if (available == 0) {
            cached_tail_ = tail_.load(std::memory_order_acquire);
            available = capacity_ - (head - cached_tail_);
            if (available == 0) return 0;
        }

        size_type count = 0;
        size_type idx = head;

        for (auto it = first; it != last && count < available; ++it, ++idx, ++count) {
            slots_[idx & mask_].construct(*it);
        }

        if (count > 0) {
            head_.store(head + count, std::memory_order_release);
        }
        return count;
    }

    template <typename OutputIt>
    size_type try_pop_bulk(OutputIt dest, size_type max_count) noexcept(
        std::is_nothrow_move_constructible_v<T>) {
        const size_type tail = tail_.load(std::memory_order_relaxed);
        size_type available = cached_head_ - tail;

        if (available == 0) {
            cached_head_ = head_.load(std::memory_order_acquire);
            available = cached_head_ - tail;
            if (available == 0) return 0;
        }

        const size_type count = (available < max_count) ? available : max_count;

        for (size_type i = 0; i < count; ++i) {
            *dest++ = slots_[(tail + i) & mask_].move_out();
        }

        tail_.store(tail + count, std::memory_order_release);
        return count;
    }

    [[nodiscard]] bool empty() const noexcept { return size() == 0; }

    [[nodiscard]] size_type size() const noexcept {
        const size_type head = head_.load(std::memory_order_acquire);
        const size_type tail = tail_.load(std::memory_order_acquire);
        return head - tail;
    }

    [[nodiscard]] size_type capacity() const noexcept { return capacity_; }

private:
    alignas(cache_line_size) std::atomic<size_type> head_{0};
    mutable size_type cached_tail_{0};
    char pad0_[cache_line_size - sizeof(std::atomic<size_type>) - sizeof(size_type)];

    alignas(cache_line_size) std::atomic<size_type> tail_{0};
    mutable size_type cached_head_{0};
    char pad1_[cache_line_size - sizeof(std::atomic<size_type>) - sizeof(size_type)];

    alignas(cache_line_size) size_type capacity_;
    size_type mask_;
    detail::spsc_slot<T>* slots_;
    [[no_unique_address]] Allocator allocator_;
};

} // namespace vectormq

