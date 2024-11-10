include(FetchContent)

FetchContent_Declare(
    Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.5.2
)
FetchContent_MakeAvailable(Catch2)

add_executable(vectormq_tests
    test_spsc_queue.cpp
    test_mpmc_queue.cpp
)

target_link_libraries(vectormq_tests PRIVATE
    vectormq
    Catch2::Catch2WithMain
    pthread
)

target_compile_options(vectormq_tests PRIVATE
    -Wall -Wextra -Wpedantic
)

include(CTest)
include(Catch)
catch_discover_tests(vectormq_tests)

add_executable(stress_test stress_test.cpp)
target_link_libraries(stress_test PRIVATE vectormq pthread)
target_compile_options(stress_test PRIVATE -Wall -Wextra -Wpedantic)
