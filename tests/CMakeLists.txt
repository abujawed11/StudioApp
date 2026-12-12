find_package(GTest CONFIG REQUIRED)
include(GoogleTest)

add_executable(studio_core_tests
  unit/core/rational_test.cpp
)
target_link_libraries(studio_core_tests PRIVATE
  studio::core
  studio_build_flags
  GTest::gtest
  GTest::gtest_main
)

# PRE_TEST: discover at ctest time, after vcpkg has copied gtest DLLs next to
# the executable, instead of running the binary as a post-build step.
gtest_discover_tests(studio_core_tests DISCOVERY_MODE PRE_TEST)
