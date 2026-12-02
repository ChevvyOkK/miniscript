include(FetchContent)
set(DOCTEST_WITH_TESTS OFF CACHE BOOL "" FORCE)
set(DOCTEST_NO_INSTALL ON CACHE BOOL "" FORCE)
FetchContent_Declare(doctest
  GIT_REPOSITORY https://github.com/doctest/doctest.git
  GIT_TAG v2.4.11)
FetchContent_MakeAvailable(doctest)

add_executable(miniscript_tests
  test_main.cpp
  test_lexer.cpp
)
target_link_libraries(miniscript_tests PRIVATE miniscript_core doctest::doctest)
# Warnings are on for the tests too, but not fatal: doctest's own header is not ours to police.
if(MSVC)
  target_compile_options(miniscript_tests PRIVATE /W4 /utf-8)
else()
  target_compile_options(miniscript_tests PRIVATE -Wall -Wextra)
endif()

add_test(NAME unit COMMAND miniscript_tests)
