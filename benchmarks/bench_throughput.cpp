#include <vectormq/vectormq.hpp>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <thread>
#include <vector>

using Clock = std::chrono::high_resolution_clock;
using Duration = std::chrono::duration<double>;

struct BenchResult {
    std::string name;
    std::size_t ops;
    double elapsed_seconds;
    double ops_per_second;
    double latency_ns;
};

void print_result(const BenchResult& r) {
    std::cout << std::left << std::setw(40) << r.name
              << std::right << std::setw(12) << std::fixed << std::setprecision(2)
              << (r.ops_per_second / 1e6) << " Mops/s"
              << std::setw(12) << std::fixed << std::setprecision(1)
              << r.latency_ns << " ns/op\n";
}

BenchResult bench_spsc_single(std::size_t iterations) {
    vectormq::spsc_queue<std::uint64_t> queue(65536);

    std::atomic<bool> done{false};
    std::uint64_t consumer_sum = 0;

    std::thread consumer([&] {
        std::uint64_t sum = 0;
        std::size_t count = 0;
        while (count < iterations) {
            auto val = queue.try_pop();
            if (val) {
                sum += *val;
                ++count;
            }
        }
        consumer_sum = sum;
    });

    auto start = Clock::now();

    for (std::size_t i = 0; i < iterations; ++i) {
        while (!queue.try_push(i)) {}
    }

    consumer.join();
    auto end = Clock::now();

    Duration elapsed = end - start;

    BenchResult result;
    result.name = "SPSC single-element";
    result.ops = iterations;
    result.elapsed_seconds = elapsed.count();
    result.ops_per_second = static_cast<double>(iterations) / elapsed.count();
    result.latency_ns = (elapsed.count() * 1e9) / static_cast<double>(iterations);
    return result;
}

BenchResult bench_spsc_bulk(std::size_t iterations, std::size_t batch_size) {
    vectormq::spsc_queue<std::uint64_t> queue(65536);

    std::vector<std::uint64_t> batch_in(batch_size);
    std::vector<std::uint64_t> batch_out(batch_size);

    for (std::size_t i = 0; i < batch_size; ++i) {
        batch_in[i] = i;
    }

    std::atomic<bool> done{false};
    std::size_t total_consumed = 0;

    std::thread consumer([&] {
        std::size_t consumed = 0;
        while (consumed < iterations) {
            auto n = queue.try_pop_bulk(batch_out.begin(), batch_size);
            consumed += n;
        }
        total_consumed = consumed;
    });

    auto start = Clock::now();

    std::size_t produced = 0;
    while (produced < iterations) {
        auto n = queue.try_push_bulk(batch_in.begin(), batch_in.end());
        produced += n;
    }

    consumer.join();
    auto end = Clock::now();

    Duration elapsed = end - start;

    BenchResult result;
    result.name = "SPSC bulk (batch=" + std::to_string(batch_size) + ")";
    result.ops = iterations;
    result.elapsed_seconds = elapsed.count();
    result.ops_per_second = static_cast<double>(iterations) / elapsed.count();
    result.latency_ns = (elapsed.count() * 1e9) / static_cast<double>(iterations);
    return result;
}

BenchResult bench_mpmc(std::size_t iterations, std::size_t num_producers,
                       std::size_t num_consumers) {
    vectormq::mpmc_queue<std::uint64_t> queue(65536);

    std::size_t items_per_producer = iterations / num_producers;
    std::atomic<std::size_t> total_consumed{0};
    std::atomic<bool> producers_done{false};

    std::vector<std::thread> consumers;
    for (std::size_t c = 0; c < num_consumers; ++c) {
        consumers.emplace_back([&] {
            std::size_t local_consumed = 0;
            while (!producers_done.load(std::memory_order_acquire) || !queue.empty()) {
                if (queue.try_pop()) {
                    ++local_consumed;
                }
            }
            total_consumed.fetch_add(local_consumed, std::memory_order_relaxed);
        });
    }

    auto start = Clock::now();

    std::vector<std::thread> producers;
    for (std::size_t p = 0; p < num_producers; ++p) {
        producers.emplace_back([&, p] {
            for (std::size_t i = 0; i < items_per_producer; ++i) {
                while (!queue.try_push(p * items_per_producer + i)) {}
            }
        });
    }

    for (auto& t : producers) {
        t.join();
    }
    producers_done.store(true, std::memory_order_release);

    for (auto& t : consumers) {
        t.join();
    }

    auto end = Clock::now();
    Duration elapsed = end - start;

    BenchResult result;
    result.name = "MPMC " + std::to_string(num_producers) + "P/" +
                  std::to_string(num_consumers) + "C";
    result.ops = total_consumed.load();
    result.elapsed_seconds = elapsed.count();
    result.ops_per_second = static_cast<double>(result.ops) / elapsed.count();
    result.latency_ns = (elapsed.count() * 1e9) / static_cast<double>(result.ops);
    return result;
}

template <typename Backoff>
BenchResult bench_mpmc_backoff(std::size_t iterations, const char* backoff_name) {
    vectormq::mpmc_queue<std::uint64_t, Backoff> queue(65536);

    constexpr std::size_t num_producers = 4;
    constexpr std::size_t num_consumers = 4;
    std::size_t items_per_producer = iterations / num_producers;

    std::atomic<std::size_t> total_consumed{0};
    std::atomic<bool> producers_done{false};

    std::vector<std::thread> consumers;
    for (std::size_t c = 0; c < num_consumers; ++c) {
        consumers.emplace_back([&] {
            std::size_t local_consumed = 0;
            while (!producers_done.load(std::memory_order_acquire) || !queue.empty()) {
                if (queue.try_pop()) {
                    ++local_consumed;
                }
            }
            total_consumed.fetch_add(local_consumed, std::memory_order_relaxed);
        });
    }

    auto start = Clock::now();

    std::vector<std::thread> producers;
    for (std::size_t p = 0; p < num_producers; ++p) {
        producers.emplace_back([&, p] {
            for (std::size_t i = 0; i < items_per_producer; ++i) {
                while (!queue.try_push(p * items_per_producer + i)) {}
            }
        });
    }

    for (auto& t : producers) {
        t.join();
    }
    producers_done.store(true, std::memory_order_release);

    for (auto& t : consumers) {
        t.join();
    }

    auto end = Clock::now();
    Duration elapsed = end - start;

    BenchResult result;
    result.name = std::string("MPMC 4P/4C ") + backoff_name;
    result.ops = total_consumed.load();
    result.elapsed_seconds = elapsed.count();
    result.ops_per_second = static_cast<double>(result.ops) / elapsed.count();
    result.latency_ns = (elapsed.count() * 1e9) / static_cast<double>(result.ops);
    return result;
}

BenchResult bench_pingpong_latency(std::size_t iterations) {
    vectormq::spsc_queue<std::uint64_t> ping_queue(1024);
    vectormq::spsc_queue<std::uint64_t> pong_queue(1024);

    std::thread pong_thread([&] {
        for (std::size_t i = 0; i < iterations; ++i) {
            while (true) {
                auto val = ping_queue.try_pop();
                if (val) {
                    while (!pong_queue.try_push(*val)) {}
                    break;
                }
            }
        }
    });

    auto start = Clock::now();

    for (std::size_t i = 0; i < iterations; ++i) {
        while (!ping_queue.try_push(i)) {}
        while (true) {
            auto val = pong_queue.try_pop();
            if (val) break;
        }
    }

    auto end = Clock::now();
    pong_thread.join();

    Duration elapsed = end - start;

    BenchResult result;
    result.name = "Ping-pong latency";
    result.ops = iterations;
    result.elapsed_seconds = elapsed.count();
    result.ops_per_second = static_cast<double>(iterations) / elapsed.count();
    result.latency_ns = (elapsed.count() * 1e9) / static_cast<double>(iterations) / 2.0;
    return result;
}

void print_separator() {
    std::cout << std::string(66, '-') << "\n";
}

int main() {
    std::cout << "VectorMQ Throughput Benchmark\n";
    std::cout << "============================\n\n";

    std::cout << "System Info:\n";
    std::cout << "  Hardware threads: " << std::thread::hardware_concurrency() << "\n";

    const auto& features = vectormq::simd::get_cpu_features();
    std::cout << "  AVX2: " << (features.avx2 ? "yes" : "no") << "\n";
    std::cout << "  AVX-512: " << (features.avx512f ? "yes" : "no") << "\n";
    std::cout << "\n";

    constexpr std::size_t kIterations = 10000000;

    print_separator();
    std::cout << "SPSC Benchmarks (" << (kIterations / 1000000) << "M operations):\n";
    print_separator();

    print_result(bench_spsc_single(kIterations));
    print_result(bench_spsc_bulk(kIterations, 8));
    print_result(bench_spsc_bulk(kIterations, 32));
    print_result(bench_spsc_bulk(kIterations, 128));

    std::cout << "\n";
    print_separator();
    std::cout << "MPMC Benchmarks (" << (kIterations / 1000000) << "M operations):\n";
    print_separator();

    print_result(bench_mpmc(kIterations, 1, 1));
    print_result(bench_mpmc(kIterations, 2, 2));
    print_result(bench_mpmc(kIterations, 4, 4));
    print_result(bench_mpmc(kIterations, 8, 8));

    std::cout << "\n";
    print_separator();
    std::cout << "Backoff Strategy Comparison:\n";
    print_separator();

    print_result(bench_mpmc_backoff<vectormq::detail::exponential_backoff>(
        kIterations, "exponential"));
    print_result(bench_mpmc_backoff<vectormq::detail::spin_backoff>(
        kIterations, "spin"));
    print_result(bench_mpmc_backoff<vectormq::detail::yield_backoff>(
        kIterations, "yield"));
    print_result(bench_mpmc_backoff<vectormq::detail::no_backoff>(
        kIterations, "no-backoff"));

    std::cout << "\n";
    print_separator();
    std::cout << "Latency Benchmarks:\n";
    print_separator();

    print_result(bench_pingpong_latency(1000000));

    std::cout << "\n";
    return 0;
}
