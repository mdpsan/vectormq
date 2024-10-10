#pragma once


#include "../config.hpp"
#include <cstddef>
#include <cstdlib>
#include <memory>
#include <new>
#include <type_traits>

#if VECTORMQ_LINUX
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace vectormq {

template <typename T, std::size_t Alignment = cache_line_size>
class aligned_allocator {
public:
    using value_type = T;
    using size_type = std::size_t;
    using difference_type = std::ptrdiff_t;
    using propagate_on_container_move_assignment = std::true_type;
    using is_always_equal = std::true_type;

    static constexpr std::size_t alignment = Alignment;

    static_assert(Alignment >= alignof(T), "Alignment must be at least alignof(T)");
    static_assert((Alignment & (Alignment - 1)) == 0, "Alignment must be a power of two");

    aligned_allocator() noexcept = default;

    template <typename U>
    aligned_allocator(const aligned_allocator<U, Alignment>&) noexcept {}

    [[nodiscard]] T* allocate(std::size_t n) {
        if (n == 0) return nullptr;

        const std::size_t bytes = n * sizeof(T);
        const std::size_t aligned_bytes = ((bytes + Alignment - 1) / Alignment) * Alignment;

        void* ptr = std::aligned_alloc(Alignment, aligned_bytes);
        if (!ptr) throw std::bad_alloc();

        return static_cast<T*>(ptr);
    }

    void deallocate(T* ptr, std::size_t) noexcept {
        std::free(ptr);
    }

    template <typename U>
    struct rebind {
        using other = aligned_allocator<U, Alignment>;
    };
};

template <typename T, typename U, std::size_t Alignment>
bool operator==(const aligned_allocator<T, Alignment>&,
                const aligned_allocator<U, Alignment>&) noexcept {
    return true;
}

template <typename T, typename U, std::size_t Alignment>
bool operator!=(const aligned_allocator<T, Alignment>&,
                const aligned_allocator<U, Alignment>&) noexcept {
    return false;
}

#if VECTORMQ_LINUX

#ifndef MAP_HUGE_SHIFT
#define MAP_HUGE_SHIFT 26
#endif

#ifndef MAP_HUGE_2MB
#define MAP_HUGE_2MB (21 << MAP_HUGE_SHIFT)
#endif

#ifndef MAP_HUGE_1GB
#define MAP_HUGE_1GB (30 << MAP_HUGE_SHIFT)
#endif

inline constexpr std::size_t HUGEPAGE_SIZE_2_MB = 2 * 1024 * 1024;
inline constexpr std::size_t HUGEPAGE_SIZE_1_GB = 1024 * 1024 * 1024;

inline void* hugepage_allocate(std::size_t size, std::size_t hugepage_sz = HUGEPAGE_SIZE_2_MB) noexcept {
    if (size == 0) return nullptr;

    const std::size_t aligned_size = ((size + hugepage_sz - 1) / hugepage_sz) * hugepage_sz;

    int flags = MAP_PRIVATE | MAP_ANONYMOUS | MAP_HUGETLB;
    if (hugepage_sz == HUGEPAGE_SIZE_1_GB) {
        flags |= MAP_HUGE_1GB;
    } else {
        flags |= MAP_HUGE_2MB;
    }

    void* ptr = mmap(nullptr, aligned_size, PROT_READ | PROT_WRITE, flags, -1, 0);

    if (ptr == MAP_FAILED) {
        ptr = mmap(nullptr, aligned_size, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (ptr != MAP_FAILED) {
            madvise(ptr, aligned_size, MADV_HUGEPAGE);
        }
    }

    return (ptr == MAP_FAILED) ? nullptr : ptr;
}

inline void hugepage_deallocate(void* ptr, std::size_t size,
                                std::size_t hugepage_sz = HUGEPAGE_SIZE_2_MB) noexcept {
    if (ptr && size > 0) {
        const std::size_t aligned_size = ((size + hugepage_sz - 1) / hugepage_sz) * hugepage_sz;
        munmap(ptr, aligned_size);
    }
}

template <typename T, std::size_t HugepageSize = HUGEPAGE_SIZE_2_MB>
class hugepage_allocator {
public:
    using value_type = T;
    using size_type = std::size_t;
    using difference_type = std::ptrdiff_t;
    using propagate_on_container_move_assignment = std::true_type;
    using is_always_equal = std::true_type;

    static constexpr std::size_t hugepage_size = HugepageSize;

    hugepage_allocator() noexcept = default;

    template <typename U>
    hugepage_allocator(const hugepage_allocator<U, HugepageSize>&) noexcept {}

    [[nodiscard]] T* allocate(std::size_t n) {
        if (n == 0) return nullptr;

        const std::size_t bytes = n * sizeof(T);
        void* ptr = hugepage_allocate(bytes, HugepageSize);
        if (!ptr) throw std::bad_alloc();

        return static_cast<T*>(ptr);
    }

    void deallocate(T* ptr, std::size_t n) noexcept {
        hugepage_deallocate(ptr, n * sizeof(T), HugepageSize);
    }

    template <typename U>
    struct rebind {
        using other = hugepage_allocator<U, HugepageSize>;
    };
};

template <typename T, typename U, std::size_t H>
bool operator==(const hugepage_allocator<T, H>&,
                const hugepage_allocator<U, H>&) noexcept {
    return true;
}

template <typename T, typename U, std::size_t H>
bool operator!=(const hugepage_allocator<T, H>&,
                const hugepage_allocator<U, H>&) noexcept {
    return false;
}

#endif

template <typename T, std::size_t Alignment = cache_line_size>
class aligned_ptr {
public:
    aligned_ptr() noexcept : ptr_(nullptr), size_(0) {}

    explicit aligned_ptr(std::size_t count) : ptr_(nullptr), size_(count) {
        if (count > 0) {
            aligned_allocator<T, Alignment> alloc;
            ptr_ = alloc.allocate(count);
        }
    }

    ~aligned_ptr() { reset(); }

    aligned_ptr(const aligned_ptr&) = delete;
    aligned_ptr& operator=(const aligned_ptr&) = delete;

    aligned_ptr(aligned_ptr&& other) noexcept
        : ptr_(other.ptr_), size_(other.size_) {
        other.ptr_ = nullptr;
        other.size_ = 0;
    }

    aligned_ptr& operator=(aligned_ptr&& other) noexcept {
        if (this != &other) {
            reset();
            ptr_ = other.ptr_;
            size_ = other.size_;
            other.ptr_ = nullptr;
            other.size_ = 0;
        }
        return *this;
    }

    void reset() noexcept {
        if (ptr_) {
            aligned_allocator<T, Alignment> alloc;
            alloc.deallocate(ptr_, size_);
            ptr_ = nullptr;
            size_ = 0;
        }
    }

    T* get() noexcept { return ptr_; }
    const T* get() const noexcept { return ptr_; }
    T& operator[](std::size_t index) noexcept { return ptr_[index]; }
    const T& operator[](std::size_t index) const noexcept { return ptr_[index]; }
    std::size_t size() const noexcept { return size_; }
    explicit operator bool() const noexcept { return ptr_ != nullptr; }

private:
    T* ptr_;
    std::size_t size_;
};

template <typename T, std::size_t Alignment = cache_line_size>
[[nodiscard]] T* allocate_aligned(std::size_t n) {
    aligned_allocator<T, Alignment> alloc;
    return alloc.allocate(n);
}

template <typename T, std::size_t Alignment = cache_line_size>
void deallocate_aligned(T* ptr, std::size_t n) noexcept {
    aligned_allocator<T, Alignment> alloc;
    alloc.deallocate(ptr, n);
}

} // namespace vectormq

