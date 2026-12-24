cmake_minimum_required(VERSION 3.20)
project(ramma-games-recomp LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Export compile_commands.json (useful for IDEs and static analysis)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(MSVC)
    # Link the C runtime statically, like the MinGW build's -static flags.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    # The emulated machine (Cpu65816, ~370 KB) now lives on the heap in the
    # preview and diagnostics paths, so the 1 MB MSVC default stack is enough.
    # The previous /STACK:8388608 override was removed in the heap migration.
endif()

add_subdirectory(third_party/snes_spc EXCLUDE_FROM_ALL)

add_library(ramma_runtime STATIC
    src/runtime/snes/cpu_65816.cpp
    src/runtime/snes/cpu_65816_control.cpp
    src/runtime/snes/snes_bus.cpp
    src/runtime/snes/snes_hdma.cpp
    src/runtime/snes/snes_apu.cpp
    src/runtime/snes/snes_audio.cpp
    src/runtime/snes/snes_ppu.cpp
    src/runtime/snes/snes_frame.cpp
    src/runtime/snes/snes_objects.cpp
    src/runtime/snes/spc700_boot.cpp
)
target_link_libraries(ramma_runtime PRIVATE ramma_spc)

add_library(ramma_rom_file STATIC src/runtime/rom_file.cpp)
target_include_directories(ramma_rom_file PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src/runtime)

add_executable(ramma_recomp src/runtime/main.cpp)

target_include_directories(ramma_runtime PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src/runtime/snes
)

if(MSVC)
    target_compile_options(ramma_runtime PRIVATE /W4)
    target_compile_options(ramma_recomp PRIVATE /W4)
else()
    target_compile_options(ramma_runtime PRIVATE -Wall -Wextra)
    target_compile_options(ramma_recomp PRIVATE -Wall -Wextra)
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(snes_preview_input_test tests/snes_preview_input.cpp)
    target_link_libraries(snes_preview_input_test PRIVATE ramma_runtime)
    add_test(NAME snes_preview_input COMMAND snes_preview_input_test)
    set_tests_properties(snes_preview_input PROPERTIES LABELS "input")
    add_executable(snes_cpu_logic_test tests/snes_cpu_logic.cpp)
    target_link_libraries(snes_cpu_logic_test PRIVATE ramma_runtime)
    add_test(NAME snes_cpu_logic COMMAND snes_cpu_logic_test)
    set_tests_properties(snes_cpu_logic PROPERTIES LABELS "cpu")
    add_executable(snes_dma_semantics_test tests/snes_dma_semantics.cpp)
    target_link_libraries(snes_dma_semantics_test PRIVATE ramma_runtime)
    add_test(NAME snes_dma_semantics COMMAND snes_dma_semantics_test)
    set_tests_properties(snes_dma_semantics PROPERTIES LABELS "dma")
endif()
include(cmake/SnesRecompilation.cmake)
if(WIN32)
    add_subdirectory(src/runtime/platform/win32 EXCLUDE_FROM_ALL)
else()
    find_package(SDL3 CONFIG QUIET)
    if(SDL3_FOUND)
        add_subdirectory(src/runtime/platform/sdl3 EXCLUDE_FROM_ALL)
    else()
        message(STATUS "SDL3 not found: the interactive preview will not be built")
    endif()
endif()

set(RAMMA_HARD_BATTLE_ROM "" CACHE FILEPATH "Local Hard Battle ROM")
if(RAMMA_HARD_BATTLE_ROM)
    include(cmake/HardBattleTargets.cmake)
endif()
