#include <vectormq/vectormq.hpp>

#include <catch2/catch_test_macros.hpp>

#include <thread>
#include <vector>
#include <atomic>
#include <numeric>

namespace {

constexpr std::size_t kDefaultCapacity = 1024;

TEST_CASE("SPSC Construction", "[spsc]") {
    vectormq::spsc_queue<int> q(kDefaultCapacity);
    REQUIRE(q.capacity() == kDefaultCapacity);
    REQUIRE(q.empty());
    REQUIRE(q.size() == 0);
}

TEST_CASE("SPSC CapacityRoundsUpToPowerOfTwo", "[spsc]") {
    vectormq::spsc_queue<int> q(100);
    REQUIRE(q.capacity() == 128);

    vectormq::spsc_queue<int> q2(1000);
    REQUIRE(q2.capacity() == 1024);
}

TEST_CASE("SPSC PushPop", "[spsc]") {
    vectormq::spsc_queue<int> q(16);

    REQUIRE(q.try_push(42));
    REQUIRE_FALSE(q.empty());
    REQUIRE(q.size() == 1);

    auto val = q.try_pop();
    REQUIRE(val.has_value());
    REQUIRE(*val == 42);
    REQUIRE(q.empty());
}

TEST_CASE("SPSC PushPopMultiple", "[spsc]") {
    vectormq::spsc_queue<int> q(16);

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

TEST_CASE("SPSC FullQueue", "[spsc]") {
    vectormq::spsc_queue<int> q(4);

    for (int i = 0; i < 4; ++i) {
        REQUIRE(q.try_push(i));
    }

    REQUIRE_FALSE(q.try_push(999));
}

TEST_CASE("SPSC EmptyQueue", "[spsc]") {
    vectormq::spsc_queue<int> q(16);
    auto val = q.try_pop();
    REQUIRE_FALSE(val.has_value());
}

TEST_CASE("SPSC PopToReference", "[spsc]") {
    vectormq::spsc_queue<int> q(16);
    (void)q.try_push(42);

    int value = 0;
    REQUIRE(q.try_pop(value));
    REQUIRE(value == 42);
    REQUIRE_FALSE(q.try_pop(value));
}

TEST_CASE("SPSC MoveOnlyType", "[spsc]") {
    vectormq::spsc_queue<std::unique_ptr<int>> q(16);

    auto ptr = std::make_unique<int>(42);
    REQUIRE(q.try_push(std::move(ptr)));
    REQUIRE(ptr == nullptr);

    auto result = q.try_pop();
    REQUIRE(result.has_value());
    REQUIRE(**result == 42);
}

TEST_CASE("SPSC Emplace", "[spsc]") {
    struct Point {
        int x, y;
        Point(int x_, int y_) : x(x_), y(y_) {}
    };

    vectormq::spsc_queue<Point> q(16);
    REQUIRE(q.try_emplace(10, 20));

    auto result = q.try_pop();
    REQUIRE(result.has_value());
    REQUIRE(result->x == 10);
    REQUIRE(result->y == 20);
}

TEST_CASE("SPSC Wraparound", "[spsc]") {
    vectormq::spsc_queue<int> q(4);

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

TEST_CASE("SPSC BulkPush", "[spsc]") {
    vectormq::spsc_queue<int> q(16);

    std::vector<int> data = {1, 2, 3, 4, 5};
    auto pushed = q.try_push_bulk(data.begin(), data.end());
    REQUIRE(pushed == 5);
    REQUIRE(q.size() == 5);

    for (int i = 1; i <= 5; ++i) {
        auto val = q.try_pop();
        REQUIRE(*val == i);
    }
}

TEST_CASE("SPSC BulkPop", "[spsc]") {
    vectormq::spsc_queue<int> q(16);

    for (int i = 0; i < 10; ++i) {
        (void)q.try_push(i);
    }

    std::vector<int> output(10);
    auto popped = q.try_pop_bulk(output.begin(), 5);
    REQUIRE(popped == 5);
    REQUIRE(q.size() == 5);

    for (int i = 0; i < 5; ++i) {
        REQUIRE(output[i] == i);
    }
}

TEST_CASE("SPSC ConcurrentProducerConsumer", "[spsc]") {
    constexpr std::size_t kNumItems = 100000;
    vectormq::spsc_queue<std::size_t> q(kDefaultCapacity);

    std::atomic<bool> done{false};
    std::vector<std::size_t> received;
    received.reserve(kNumItems);

    std::thread consumer([&] {
        while (!done.load(std::memory_order_acquire) || !q.empty()) {
            auto val = q.try_pop();
            if (val) {
                received.push_back(*val);
            }
        }
    });

    for (std::size_t i = 0; i < kNumItems; ++i) {
        while (!q.try_push(i)) {}
    }

    done.store(true, std::memory_order_release);
    consumer.join();

    REQUIRE(received.size() == kNumItems);

    for (std::size_t i = 0; i < kNumItems; ++i) {
        REQUIRE(received[i] == i);
    }
}

TEST_CASE("SPSC StringType", "[spsc]") {
    vectormq::spsc_queue<std::string> q(16);

    REQUIRE(q.try_push("hello"));
    REQUIRE(q.try_push("world"));

    auto val1 = q.try_pop();
    REQUIRE(*val1 == "hello");

    auto val2 = q.try_pop();
    REQUIRE(*val2 == "world");
}

}
