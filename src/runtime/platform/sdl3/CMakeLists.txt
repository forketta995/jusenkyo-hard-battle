add_library(ramma_snes_preview_sdl3 STATIC snes_preview.cpp sdl_gamepads.cpp)
target_include_directories(ramma_snes_preview_sdl3 PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(ramma_snes_preview_sdl3 PUBLIC ramma_runtime PRIVATE SDL3::SDL3)
