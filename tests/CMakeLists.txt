add_executable(source-link-core-tests test-core.cpp)
target_link_libraries(source-link-core-tests PRIVATE source-link-core)
add_test(NAME source-link-core COMMAND source-link-core-tests)
