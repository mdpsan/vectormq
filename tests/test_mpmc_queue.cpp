#include <vectormq/vectormq.hpp>

#include <catch2/catch_test_macros.hpp>

#include <thread>
#include <vector>
#include <atomic>
#include <set>
#include <mutex>

namespace {

constexpr std::size_t kDefaultCapacity = 1024;

TEST_CASE("MPMC Construction", "[mpmc]") {
    vectormq::mpmc_queue<int> q(kDefaultCapacity);
    REQUIRE(q.capacity() == kDefaultCapacity);
    REQUIRE(q.empty());
    REQUIRE(q.size() == 0);
}

TEST_CASE("MPMC CapacityRoundsUpToPowerOfTwo", "[mpmc]") {
    vectormq::mpmc_queue<int> q(100);
    REQUIRE(q.capacity() == 128);

    vectormq::mpmc_queue<int> q2(1000);
    REQUIRE(q2.capacity() == 1024);
}

TEST_CASE("MPMC PushPop", "[mpmc]") {
    vectormq::mpmc_queue<int> q(16);

    REQUIRE(q.try_push(42));
    REQUIRE_FALSE(q.empty());
    REQUIRE(q.size() == 1);

    auto val = q.try_pop();
    REQUIRE(val.has_value());
    REQUIRE(*val == 42);
    REQUIRE(q.empty());
}

TEST_CASE("MPMC PushPopMultiple", "[mpmc]") {
    vectormq::mpmc_queue<int> q(16);

    for (int i = 0; i < 10; ++i) {
        REQUIRE(q.try_push(i));
    }
    REQUIRE(q.size() == 10);

    for (int i = 0; i < 10; ++i) {
        auto val = q.try_pop();
        REQUIRE(val.has_value());
        REQUIRE(*val == i);
    }
    REQUIRE(q.empty());
}

TEST_CASE("MPMC FullQueue", "[mpmc]") {
    vectormq::mpmc_queue<int> q(4);

    for (int i = 0; i < 4; ++i) {
        REQUIRE(q.try_push(i));
    }

    REQUIRE_FALSE(q.try_push(999));
}

TEST_CASE("MPMC EmptyQueue", "[mpmc]") {
    vectormq::mpmc_queue<int> q(16);
    auto val = q.try_pop();
    REQUIRE_FALSE(val.has_value());
}

TEST_CASE("MPMC PopToReference", "[mpmc]") {
    vectormq::mpmc_queue<int> q(16);
    (void)q.try_push(42);

    int value = 0;
    REQUIRE(q.try_pop(value));
    REQUIRE(value == 42);
    REQUIRE_FALSE(q.try_pop(value));
}

TEST_CASE("MPMC MoveOnlyType", "[mpmc]") {
    vectormq::mpmc_queue<std::unique_ptr<int>> q(16);

    auto ptr = std::make_unique<int>(42);
    REQUIRE(q.try_push(std::move(ptr)));
    REQUIRE(ptr == nullptr);

    auto result = q.try_pop();
    REQUIRE(result.has_value());
    REQUIRE(**result == 42);
}

TEST_CASE("MPMC Emplace", "[mpmc]") {
    struct Point {
        int x, y;
        Point(int x_, int y_) : x(x_), y(y_) {}
    };

    vectormq::mpmc_queue<Point> q(16);
    REQUIRE(q.try_emplace(10, 20));

    auto result = q.try_pop();
    REQUIRE(result.has_value());
    REQUIRE(result->x == 10);
    REQUIRE(result->y == 20);
}

TEST_CASE("MPMC Wraparound", "[mpmc]") {
    vectormq::mpmc_queue<int> q(4);

    for (int round = 0; round < 10; ++round) {
        for (int i = 0; i < 3; ++i) {
            REQUIRE(q.try_push(round * 10 + i));
        }
        for (int i = 0; i < 3; ++i) {
            auto val = q.try_pop();
            REQUIRE(val.has_value());
            REQUIRE(*val == round * 10 + i);
        }
    }
}

TEST_CASE("MPMC MultipleProducersSingleConsumer", "[mpmc]") {
    constexpr std::size_t kNumProducers = 4;
    constexpr std::size_t kItemsPerProducer = 10000;
    constexpr std::size_t kTotalItems = kNumProducers * kItemsPerProducer;

    vectormq::mpmc_queue<std::size_t> q(kDefaultCapacity);

    std::atomic<std::size_t> produced{0};
    std::atomic<std::size_t> consumed{0};
    std::atomic<bool> done{false};

    std::thread consumer([&] {
        while (!done.load(std::memory_order_acquire) ||
               consumed.load(std::memory_order_relaxed) < kTotalItems) {
            auto val = q.try_pop();
            if (val) {
                consumed.fetch_add(1, std::memory_order_relaxed);
            }
        }
    });

    std::vector<std::thread> producers;
    for (std::size_t p = 0; p < kNumProducers; ++p) {
        producers.emplace_back([&, p] {
            for (std::size_t i = 0; i < kItemsPerProducer; ++i) {
                std::size_t value = p * kItemsPerProducer + i;
                while (!q.try_push(value)) {}
                produced.fetch_add(1, std::memory_order_relaxed);
            }
        });
    }

    for (auto& t : producers) {
        t.join();
    }

    done.store(true, std::memory_order_release);
    consumer.join();

    REQUIRE(produced.load() == kTotalItems);
    REQUIRE(consumed.load() == kTotalItems);
}

TEST_CASE("MPMC SingleProducerMultipleConsumers", "[mpmc]") {
    constexpr std::size_t kNumConsumers = 4;
    constexpr std::size_t kTotalItems = 40000;

    vectormq::mpmc_queue<std::size_t> q(kDefaultCapacity);

    std::atomic<std::size_t> consumed{0};
    std::atomic<bool> done{false};

    std::vector<std::thread> consumers;
    for (std::size_t c = 0; c < kNumConsumers; ++c) {
        consumers.emplace_back([&] {
            while (!done.load(std::memory_order_acquire) || !q.empty()) {
                auto val = q.try_pop();
                if (val) {
                    consumed.fetch_add(1, std::memory_order_relaxed);
                }
            }
        });
    }

    for (std::size_t i = 0; i < kTotalItems; ++i) {
        while (!q.try_push(i)) {}
    }

    done.store(true, std::memory_order_release);

    for (auto& t : consumers) {
        t.join();
    }

    REQUIRE(consumed.load() == kTotalItems);
}

TEST_CASE("MPMC MultipleProducersMultipleConsumers", "[mpmc]") {
    constexpr std::size_t kNumProducers = 4;
    constexpr std::size_t kNumConsumers = 4;
    constexpr std::size_t kItemsPerProducer = 10000;
    constexpr std::size_t kTotalItems = kNumProducers * kItemsPerProducer;

    vectormq::mpmc_queue<std::size_t> q(kDefaultCapacity);

    std::atomic<std::size_t> produced{0};
    std::atomic<std::size_t> consumed{0};
    std::atomic<bool> producers_done{false};

    std::mutex values_mutex;
    std::set<std::size_t> received_values;

    std::vector<std::thread> consumers;
    for (std::size_t c = 0; c < kNumConsumers; ++c) {
        consumers.emplace_back([&] {
            std::vector<std::size_t> local_values;
            while (!producers_done.load(std::memory_order_acquire) || !q.empty()) {
                auto val = q.try_pop();
                if (val) {
                    local_values.push_back(*val);
                    consumed.fetch_add(1, std::memory_order_relaxed);
                }
            }
            std::lock_guard<std::mutex> lock(values_mutex);
            received_values.insert(local_values.begin(), local_values.end());
        });
    }

    std::vector<std::thread> producers;
    for (std::size_t p = 0; p < kNumProducers; ++p) {
        producers.emplace_back([&, p] {
            for (std::size_t i = 0; i < kItemsPerProducer; ++i) {
                std::size_t value = p * kItemsPerProducer + i;
                while (!q.try_push(value)) {}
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

    REQUIRE(produced.load() == kTotalItems);
    REQUIRE(consumed.load() == kTotalItems);
    REQUIRE(received_values.size() == kTotalItems);

    std::size_t expected = 0;
    for (auto val : received_values) {
        REQUIRE(val == expected++);
    }
}

TEST_CASE("MPMC DifferentBackoffStrategies", "[mpmc]") {
    vectormq::mpmc_queue<int, vectormq::detail::spin_backoff> q1(16);
    REQUIRE(q1.try_push(1));
    REQUIRE(*q1.try_pop() == 1);

    vectormq::mpmc_queue<int, vectormq::detail::yield_backoff> q2(16);
    REQUIRE(q2.try_push(2));
    REQUIRE(*q2.try_pop() == 2);

    vectormq::mpmc_queue<int, vectormq::detail::no_backoff> q3(16);
    REQUIRE(q3.try_push(3));
    REQUIRE(*q3.try_pop() == 3);
}

TEST_CASE("MPMC StringType", "[mpmc]") {
    vectormq::mpmc_queue<std::string> q(16);

    REQUIRE(q.try_push("hello"));
    REQUIRE(q.try_push("world"));

    auto val1 = q.try_pop();
    REQUIRE(*val1 == "hello");

    auto val2 = q.try_pop();
    REQUIRE(*val2 == "world");
}

}
