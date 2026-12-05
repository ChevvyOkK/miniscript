cmake_minimum_required(VERSION 3.20)
project(miniscript VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(MS_WERROR "Treat warnings as errors" ON)
option(MS_SANITIZE "Build with AddressSanitizer + UBSan (GCC/Clang)" OFF)

if(MS_SANITIZE)
  if(MSVC)
    message(FATAL_ERROR "MS_SANITIZE is only supported with GCC/Clang")
  endif()
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=undefined)
  add_link_options(-fsanitize=address,undefined)
endif()

function(ms_enable_warnings target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
    if(MS_WERROR)
      target_compile_options(${target} PRIVATE /WX)
    endif()
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion)
    if(MS_WERROR)
      target_compile_options(${target} PRIVATE -Werror)
      if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        # GCC 15 reports false positives inside std::variant's move constructor
        # (a variant holding std::string); keep the warning visible but not fatal.
        target_compile_options(${target} PRIVATE -Wno-error=maybe-uninitialized)
      endif()
    endif()
  endif()
endfunction()

# The tree-walker recurses on the native stack; MSVC's default 1 MB is too small
# for the 500-call depth limit, so executables get 8 MB like Linux has by default.
function(ms_enable_big_stack target)
  if(MSVC)
    target_link_options(${target} PRIVATE /STACK:8388608)
  endif()
endfunction()

add_library(miniscript_core STATIC
  src/ast_printer.cpp
  src/compiler.cpp
  src/engine.cpp
  src/diagnostic.cpp
  src/format.cpp
  src/interpreter.cpp
  src/lexer.cpp
  src/parser.cpp
  src/stdlib.cpp
  src/value.cpp
  src/vm.cpp
  src/vm_value.cpp
)
target_include_directories(miniscript_core PUBLIC src)
ms_enable_warnings(miniscript_core)

add_executable(miniscript src/main.cpp)
target_link_libraries(miniscript PRIVATE miniscript_core)
ms_enable_warnings(miniscript)
ms_enable_big_stack(miniscript)

if(MINGW)
  target_link_options(miniscript PRIVATE -static)
endif()

install(TARGETS miniscript RUNTIME DESTINATION bin)
install(FILES LICENSE README.md DESTINATION .)
install(DIRECTORY examples DESTINATION .)
install(FILES docs/language.md docs/bytecode.md DESTINATION docs)
set(CPACK_PACKAGE_FILE_NAME "miniscript-${PROJECT_VERSION}-${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}")
include(CPack)
enable_testing()
add_subdirectory(tests)
add_subdirectory(bench)
