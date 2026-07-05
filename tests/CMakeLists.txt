include(FetchContent)

FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG        v1.15.2
)

# Make GoogleTest link against the same dynamic CRT MSVC uses by default,
# otherwise the test executable fails to link on Windows.
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(googletest)

add_executable(PagerTest PagerTest.cpp)
target_link_libraries(PagerTest PRIVATE Swickle GTest::gtest_main)

add_executable(NodeTest NodeTest.cpp)
target_link_libraries(NodeTest PRIVATE Swickle GTest::gtest_main)

add_executable(BTreeTest BTreeTest.cpp)
target_link_libraries(BTreeTest PRIVATE Swickle GTest::gtest_main)

add_executable(CatalogTest CatalogTest.cpp)
target_link_libraries(CatalogTest PRIVATE Swickle GTest::gtest_main)

add_executable(RecordTest RecordTest.cpp)
target_link_libraries(RecordTest PRIVATE Swickle GTest::gtest_main)

add_executable(LexerTest LexerTest.cpp)
target_link_libraries(LexerTest PRIVATE Swickle GTest::gtest_main)

add_executable(ParserTest ParserTest.cpp)
target_link_libraries(ParserTest PRIVATE Swickle GTest::gtest_main)

add_executable(EvaluatorTest EvaluatorTest.cpp)
target_link_libraries(EvaluatorTest PRIVATE Swickle GTest::gtest_main)

add_executable(ExecutorTest ExecutorTest.cpp)
target_link_libraries(ExecutorTest PRIVATE Swickle GTest::gtest_main)

include(GoogleTest)
gtest_discover_tests(PagerTest)
gtest_discover_tests(NodeTest)
gtest_discover_tests(BTreeTest)
gtest_discover_tests(CatalogTest)
gtest_discover_tests(RecordTest)
gtest_discover_tests(LexerTest)
gtest_discover_tests(ParserTest)
gtest_discover_tests(EvaluatorTest)
gtest_discover_tests(ExecutorTest)
