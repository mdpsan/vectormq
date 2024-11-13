# Benchmarks CMakeLists.txt

add_executable(bench_throughput bench_throughput.cpp)
target_link_libraries(bench_throughput PRIVATE vectormq pthread)
target_compile_options(bench_throughput PRIVATE
    -Wall -Wextra -Wpedantic
    -O3 -march=native -mtune=native
)

# Ensure optimizations are enabled for benchmarks
set_target_properties(bench_throughput PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
)
