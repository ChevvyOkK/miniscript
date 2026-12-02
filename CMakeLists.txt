cmake_minimum_required(VERSION 3.20)
project(miniscript VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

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
    endif()
  endif()
endfunction()

add_library(miniscript_core STATIC
  src/ast_printer.cpp
  src/diagnostic.cpp
  src/format.cpp
  src/lexer.cpp
  src/parser.cpp
)
target_include_directories(miniscript_core PUBLIC src)
ms_enable_warnings(miniscript_core)

add_executable(miniscript src/main.cpp)
target_link_libraries(miniscript PRIVATE miniscript_core)
ms_enable_warnings(miniscript)

enable_testing()
add_subdirectory(tests)
