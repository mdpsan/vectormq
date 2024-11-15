# VectorMQ

Header-only C++20 library providing SIMD-optimized, lock-free circular queues with hugepage support.

## Building

```bash
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j$(nproc)
./tests/vectormq_tests
./benchmarks/bench_throughput
```

## Usage

```cpp
#include <vectormq/vectormq.hpp>

vectormq::spsc_queue<int> spsc(1024);
spsc.try_push(42);
auto val = spsc.try_pop();

vectormq::mpmc_queue<std::string> mpmc(256);
mpmc.try_push("hello");
auto msg = mpmc.try_pop();

auto hp_queue = vectormq::make_hugepage_spsc_queue<int>(1024);
```

## Testing with Thread Sanitizer

```bash
cmake .. -DCMAKE_CXX_FLAGS="-fsanitize=thread -g"
make && ./tests/vectormq_tests
```
