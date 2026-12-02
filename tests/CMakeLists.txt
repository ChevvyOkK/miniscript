include(FetchContent)
# doctest's own CMakeLists is outdated for CMake 4, and we only need the header,
# so download without configuring and expose it as an interface target.
FetchContent_Declare(doctest
  GIT_REPOSITORY https://github.com/doctest/doctest.git
  GIT_TAG v2.4.11
  SOURCE_SUBDIR no-cmake-here)
FetchContent_MakeAvailable(doctest)
add_library(doctest INTERFACE)
target_include_directories(doctest SYSTEM INTERFACE ${doctest_SOURCE_DIR})
add_library(doctest::doctest ALIAS doctest)

add_executable(miniscript_tests
  test_main.cpp
  test_lexer.cpp
  test_parser.cpp
  test_interpreter.cpp
  test_golden.cpp
  test_backends.cpp
  test_gc.cpp
)
target_link_libraries(miniscript_tests PRIVATE miniscript_core doctest::doctest)
ms_enable_big_stack(miniscript_tests)
target_compile_definitions(miniscript_tests PRIVATE MS_EXAMPLES_DIR="${CMAKE_SOURCE_DIR}/examples")
# Warnings are on for the tests too, but not fatal: doctest's own header is not ours to police.
if(MSVC)
  target_compile_options(miniscript_tests PRIVATE /W4 /utf-8)
else()
  target_compile_options(miniscript_tests PRIVATE -Wall -Wextra)
endif()

add_test(NAME unit COMMAND miniscript_tests)
