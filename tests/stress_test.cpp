#include <vectormq/vectormq.hpp>

#include <atomic>
#include <chrono>
#include <iostream>
#include <thread>
#include <vector>
#include <random>

using namespace std::chrono_literals;

struct StressConfig {
    std::size_t queue_capacity = 4096;
    std::size_t num_producers = 4;
    std::size_t num_consumers = 4;
    std::size_t items_per_producer = 1000000;
};

struct StressResult {
    std::size_t total_produced = 0;
    std::size_t total_consumed = 0;
    std::chrono::nanoseconds elapsed{0};
    double ops_per_second = 0.0;
    bool passed = false;
};

StressResult run_spsc_stress_test(const StressConfig& config) {
    std::cout << "Running SPSC stress test...\n";
    std::cout << "  Queue capacity: " << config.queue_capacity << "\n";
    std::cout << "  Items: " << config.items_per_producer << "\n";

    vectormq::spsc_queue<std::size_t> queue(config.queue_capacity);

    std::atomic<std::size_t> produced{0};
    std::atomic<std::size_t> consumed{0};
    std::atomic<bool> done{false};

    auto start = std::chrono::high_resolution_clock::now();

    std::thread consumer([&] {
        std::size_t expected = 0;
        while (!done.load(std::memory_order_acquire) || !queue.empty()) {
            auto val = queue.try_pop();
            if (val) {
                if (*val != expected) {
                    std::cerr << "SPSC Order violation: expected " << expected
                              << ", got " << *val << "\n";
                    std::abort();
                }
                ++expected;
                consumed.fetch_add(1, std::memory_order_relaxed);
            }
        }
    });

    for (std::size_t i = 0; i < config.items_per_producer; ++i) {
        while (!queue.try_push(i)) {
            std::this_thread::yield();
        }
        produced.fetch_add(1, std::memory_order_relaxed);
    }

    done.store(true, std::memory_order_release);
    consumer.join();

    auto end = std::chrono::high_resolution_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start);

    StressResult result;
    result.total_produced = produced.load();
    result.total_consumed = consumed.load();
    result.elapsed = elapsed;
    result.ops_per_second = static_cast<double>(result.total_consumed) /
                            (static_cast<double>(elapsed.count()) / 1e9);
    result.passed = (result.total_produced == result.total_consumed) &&
                    (result.total_consumed == config.items_per_producer);

    return result;
}

StressResult run_mpmc_stress_test(const StressConfig& config) {
    std::cout << "Running MPMC stress test...\n";
    std::cout << "  Queue capacity: " << config.queue_capacity << "\n";
    std::cout << "  Producers: " << config.num_producers << "\n";
    std::cout << "  Consumers: " << config.num_consumers << "\n";
    std::cout << "  Items per producer: " << config.items_per_producer << "\n";

    const std::size_t total_items = config.num_producers * config.items_per_producer;

    vectormq::mpmc_queue<std::size_t> queue(config.queue_capacity);

    std::atomic<std::size_t> produced{0};
    std::atomic<std::size_t> consumed{0};
    std::atomic<bool> producers_done{false};

    auto start = std::chrono::high_resolution_clock::now();

    std::vector<std::thread> consumers;
    for (std::size_t c = 0; c < config.num_consumers; ++c) {
        consumers.emplace_back([&] {
            while (!producers_done.load(std::memory_order_acquire) || !queue.empty()) {
                auto val = queue.try_pop();
                if (val) {
                    consumed.fetch_add(1, std::memory_order_relaxed);
                }
            }
        });
    }

    std::vector<std::thread> producers;
    for (std::size_t p = 0; p < config.num_producers; ++p) {
        producers.emplace_back([&, p] {
            for (std::size_t i = 0; i < config.items_per_producer; ++i) {
                std::size_t value = p * config.items_per_producer + i;
                while (!queue.try_push(value)) {
                    std::this_thread::yield();
                }
                produced.fetch_add(1, std::memory_order_relaxed);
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

    auto end = std::chrono::high_resolution_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start);

    StressResult result;
    result.total_produced = produced.load();
    result.total_consumed = consumed.load();
    result.elapsed = elapsed;
    result.ops_per_second = static_cast<double>(result.total_consumed) /
                            (static_cast<double>(elapsed.count()) / 1e9);
    result.passed = (result.total_produced == result.total_consumed) &&
                    (result.total_consumed == total_items);

    return result;
}

void run_soak_test(std::chrono::seconds duration) {
    std::cout << "Running soak test for " << duration.count() << " seconds...\n";

    vectormq::mpmc_queue<std::size_t> queue(8192);

    std::atomic<bool> stop{false};
    std::atomic<std::size_t> ops{0};

    constexpr std::size_t num_producers = 2;
    constexpr std::size_t num_consumers = 2;

    std::vector<std::thread> threads;

    for (std::size_t p = 0; p < num_producers; ++p) {
        threads.emplace_back([&] {
            std::size_t local_ops = 0;
            std::size_t value = 0;
            while (!stop.load(std::memory_order_relaxed)) {
                if (queue.try_push(value++)) {
                    ++local_ops;
                }
            }
            ops.fetch_add(local_ops, std::memory_order_relaxed);
        });
    }

    for (std::size_t c = 0; c < num_consumers; ++c) {
        threads.emplace_back([&] {
            std::size_t local_ops = 0;
            while (!stop.load(std::memory_order_relaxed) || !queue.empty()) {
                if (queue.try_pop()) {
                    ++local_ops;
                }
            }
            ops.fetch_add(local_ops, std::memory_order_relaxed);
        });
    }

    std::this_thread::sleep_for(duration);
    stop.store(true, std::memory_order_release);

    for (auto& t : threads) {
        t.join();
    }

    double total_ops = static_cast<double>(ops.load());
    double secs = static_cast<double>(duration.count());
    std::cout << "  Total operations: " << ops.load() << "\n";
    std::cout << "  Operations/second: " << (total_ops / secs) << "\n";
}

void run_burst_test(const StressConfig& config) {
    std::cout << "Running burst test...\n";

    vectormq::mpmc_queue<std::size_t> queue(config.queue_capacity);

    std::atomic<std::size_t> produced{0};
    std::atomic<std::size_t> consumed{0};
    std::atomic<bool> done{false};

    std::thread consumer([&] {
        std::mt19937 rng(42);
        std::uniform_int_distribution<int> dist(0, 100);

        while (!done.load(std::memory_order_acquire) || !queue.empty()) {
            auto val = queue.try_pop();
            if (val) {
                consumed.fetch_add(1, std::memory_order_relaxed);
            }

            if (dist(rng) < 5) {
                std::this_thread::sleep_for(std::chrono::microseconds(10));
            }
        }
    });

    std::thread producer([&] {
        std::mt19937 rng(123);
        std::uniform_int_distribution<int> dist(0, 100);

        for (std::size_t i = 0; i < config.items_per_producer; ++i) {
            while (!queue.try_push(i)) {
                std::this_thread::yield();
            }
            produced.fetch_add(1, std::memory_order_relaxed);

            if (dist(rng) < 5) {
                std::this_thread::sleep_for(std::chrono::microseconds(10));
            }
        }
    });

    producer.join();
    done.store(true, std::memory_order_release);
    consumer.join();

    bool passed = (produced.load() == consumed.load());
    std::cout << "  Produced: " << produced.load() << "\n";
    std::cout << "  Consumed: " << consumed.load() << "\n";
    std::cout << "  Result: " << (passed ? "PASSED" : "FAILED") << "\n";
}

void print_result(const char* name, const StressResult& result) {
    std::cout << "\n" << name << " Results:\n";
    std::cout << "  Produced: " << result.total_produced << "\n";
    std::cout << "  Consumed: " << result.total_consumed << "\n";
    std::cout << "  Elapsed: " << (result.elapsed.count() / 1e6) << " ms\n";
    std::cout << "  Throughput: " << (result.ops_per_second / 1e6) << " Mops/sec\n";
    std::cout << "  Result: " << (result.passed ? "PASSED" : "FAILED") << "\n";
}

int main(int argc, char* argv[]) {
    std::cout << "VectorMQ Stress Test\n";
    std::cout << "==================\n\n";

    StressConfig config;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--quick") {
            config.items_per_producer = 100000;
        } else if (arg == "--long") {
            config.items_per_producer = 10000000;
        }
    }

    auto spsc_result = run_spsc_stress_test(config);
    print_result("SPSC", spsc_result);

    std::cout << "\n";

    auto mpmc_result = run_mpmc_stress_test(config);
    print_result("MPMC", mpmc_result);

    std::cout << "\n";

    run_burst_test(config);

    std::cout << "\n";

    run_soak_test(3s);

    std::cout << "\n==================\n";
    std::cout << "All stress tests completed.\n";

    bool all_passed = spsc_result.passed && mpmc_result.passed;
    return all_passed ? 0 : 1;
}
