cmake_minimum_required(VERSION 3.16)
project(mtop)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

function(setup_target_warnings_and_sanitizers target)
  target_compile_options(${target} PRIVATE
    $<$<C_COMPILER_ID:GNU,Clang>:-Wall -Wextra -Wshadow -fdiagnostics-color=always>
    $<$<C_COMPILER_ID:MSVC>:/W4>
  )
  set(SANITIZER_EXPR $<$<AND:$<C_COMPILER_ID:GNU,Clang>,$<NOT:$<PLATFORM_ID:Windows>>,$<CONFIG:Debug>>:-fsanitize=address,undefined,leak>)
  target_compile_options(${target} PRIVATE ${SANITIZER_EXPR})
  target_link_options(${target} PRIVATE ${SANITIZER_EXPR})
endfunction()

# LTO ON!
# set(CMAKE_INTERPROCEDURAL_OPTIMIZATION TRUE)

include(FetchContent)

set(CLI11_PRECOMPILED ON) # improves compile speed by ~2x
FetchContent_Declare(
  CLI11
  GIT_REPOSITORY https://github.com/CLIUtils/CLI11.git
  GIT_TAG v2.6.2
)
FetchContent_MakeAvailable(CLI11)

FetchContent_Declare(
  fmt
  GIT_REPOSITORY https://github.com/fmtlib/fmt.git
  GIT_TAG 12.1.0
)
FetchContent_MakeAvailable(fmt)

FetchContent_Declare(
  unordered_dense
  GIT_REPOSITORY https://github.com/martinus/unordered_dense.git
  GIT_TAG v4.8.1
)
FetchContent_MakeAvailable(unordered_dense)

FetchContent_Declare(
  termbox2_src
  GIT_REPOSITORY https://github.com/termbox/termbox2.git
  GIT_TAG v2.5.0
)
FetchContent_MakeAvailable(termbox2_src)
add_library(termbox2 STATIC src/termbox2.cpp)
target_compile_features(termbox2 PRIVATE cxx_std_26)
target_include_directories(termbox2 PUBLIC include ${termbox2_src_SOURCE_DIR})
target_link_libraries(termbox2 PUBLIC fmt CLI11)

add_executable(mtop
  app/mtop.cpp
  src/conf.cpp
  src/proc.cpp
)
target_compile_features(mtop PRIVATE cxx_std_26)
target_link_libraries(mtop PRIVATE fmt termbox2 unordered_dense CLI11)
setup_target_warnings_and_sanitizers(mtop)

# copy compile_commands.json from the build dir to the source dir
add_custom_target(copy_compile_commands ALL
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
  "${CMAKE_BINARY_DIR}/compile_commands.json"
  "${CMAKE_SOURCE_DIR}/compile_commands.json"
  COMMENT "Copying compile_commands.json to source root"
)
