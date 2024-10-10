#pragma once


#include "../config.hpp"
#include "../core/cache_line.hpp"
#include "../detail/backoff.hpp"
#include "../detail/slot.hpp"
#include "../memory/aligned_allocator.hpp"

#include <atomic>
#include <bit>
#include <cstddef>
#include <memory>
#include <optional>
#include <type_traits>

namespace vectormq {

template <typename T,
          typename Backoff = detail::exponential_backoff,
          typename Allocator = aligned_allocator<detail::mpmc_slot<T>>>
class mpmc_queue {
public:
    using value_type = T;
    using size_type = std::size_t;
    using allocator_type = Allocator;
    using backoff_type = Backoff;

    static_assert(std::is_nothrow_destructible_v<T>, "T must be nothrow destructible");

    explicit mpmc_queue(size_type capacity, const Allocator& alloc = Allocator())
        : allocator_(alloc) {
        capacity_ = std::bit_ceil(capacity);
        mask_ = capacity_ - 1;
        slots_ = std::allocator_traits<Allocator>::allocate(allocator_, capacity_);

        for (size_type i = 0; i < capacity_; ++i) {
            new (&slots_[i]) detail::mpmc_slot<T>();
            slots_[i].sequence.store(i, std::memory_order_relaxed);
        }
    }

    ~mpmc_queue() {
        size_type head = head_.load(std::memory_order_relaxed);
        size_type tail = tail_.load(std::memory_order_relaxed);

        while (tail != head) {
            size_type idx = tail & mask_;
            slots_[idx].destroy();
            ++tail;
        }

        for (size_type i = 0; i < capacity_; ++i) {
            slots_[i].~mpmc_slot();
        }
        std::allocator_traits<Allocator>::deallocate(allocator_, slots_, capacity_);
    }

    mpmc_queue(const mpmc_queue&) = delete;
    mpmc_queue& operator=(const mpmc_queue&) = delete;
    mpmc_queue(mpmc_queue&&) = delete;
    mpmc_queue& operator=(mpmc_queue&&) = delete;

    template <typename... Args>
    [[nodiscard]] bool try_emplace(Args&&... args) noexcept(
        std::is_nothrow_constructible_v<T, Args...>) {
        Backoff backoff;
        size_type head = head_.load(std::memory_order_relaxed);

        while (true) {
            detail::mpmc_slot<T>& slot = slots_[head & mask_];
            size_type seq = slot.sequence.load(std::memory_order_acquire);
            std::ptrdiff_t diff = static_cast<std::ptrdiff_t>(seq) -
                                  static_cast<std::ptrdiff_t>(head);

            if (diff == 0) {
                if (head_.compare_exchange_weak(head, head + 1,
                                                std::memory_order_relaxed)) {
                    slot.construct(std::forward<Args>(args)...);
                    slot.sequence.store(head + 1, std::memory_order_release);
                    return true;
                }
            } else if (diff < 0) {
                return false;
            } else {
                head = head_.load(std::memory_order_relaxed);
            }
            backoff();
        }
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
        Backoff backoff;
        size_type tail = tail_.load(std::memory_order_relaxed);

        while (true) {
            detail::mpmc_slot<T>& slot = slots_[tail & mask_];
            size_type seq = slot.sequence.load(std::memory_order_acquire);
            std::ptrdiff_t diff = static_cast<std::ptrdiff_t>(seq) -
                                  static_cast<std::ptrdiff_t>(tail + 1);

            if (diff == 0) {
                if (tail_.compare_exchange_weak(tail, tail + 1,
                                                std::memory_order_relaxed)) {
                    T value = slot.move_out();
                    slot.sequence.store(tail + capacity_, std::memory_order_release);
                    return value;
                }
            } else if (diff < 0) {
                return std::nullopt;
            } else {
                tail = tail_.load(std::memory_order_relaxed);
            }
            backoff();
        }
    }

    [[nodiscard]] bool try_pop(T& value) noexcept(
        std::is_nothrow_move_assignable_v<T>) {
        auto result = try_pop();
        if (result) {
            value = std::move(*result);
            return true;
        }
        return false;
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
    char pad0_[cache_line_size - sizeof(std::atomic<size_type>)];

    alignas(cache_line_size) std::atomic<size_type> tail_{0};
    char pad1_[cache_line_size - sizeof(std::atomic<size_type>)];

    alignas(cache_line_size) size_type capacity_;
    size_type mask_;
    detail::mpmc_slot<T>* slots_;
    [[no_unique_address]] Allocator allocator_;
};

} // namespace vectormq

