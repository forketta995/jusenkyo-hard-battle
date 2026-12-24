find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)
set(edition_finder "${PROJECT_SOURCE_DIR}/tools/hard_battle_editions.py")
file(GLOB edition_configs CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/config/hard_battle_*/rom.toml")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${RAMMA_HARD_BATTLE_ROM}" "${edition_finder}" ${edition_configs})
execute_process(
    COMMAND "${Python3_EXECUTABLE}" "${edition_finder}" "${RAMMA_HARD_BATTLE_ROM}"
    RESULT_VARIABLE edition_status
    OUTPUT_VARIABLE hard_battle_edition OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_VARIABLE edition_error ERROR_STRIP_TRAILING_WHITESPACE)
if(NOT edition_status EQUAL 0)
    message(FATAL_ERROR "${edition_error}")
endif()

set(hard_battle_sources "${PROJECT_SOURCE_DIR}/src/runtime/games/hard_battle")
add_library(hard_battle STATIC
    "${hard_battle_sources}/hard_battle_content.cpp"
    "${hard_battle_sources}/hard_battle_diagnostics.cpp"
    "${hard_battle_sources}/hard_battle_preview.cpp"
    "${hard_battle_sources}/hard_battle_rom.cpp"
)
target_include_directories(hard_battle PUBLIC "${hard_battle_sources}")
target_link_libraries(hard_battle PUBLIC ramma_runtime PRIVATE ramma_rom_file)
target_add_snes_recompilation(hard_battle "${hard_battle_edition}" "${RAMMA_HARD_BATTLE_ROM}"
    "${CMAKE_CURRENT_BINARY_DIR}/hard_battle_rom_path.txt")
include("${PROJECT_SOURCE_DIR}/config/${hard_battle_edition}/preview.cmake")
target_compile_definitions(hard_battle PRIVATE
    HARD_BATTLE_TITLE_CALLBACK=${hard_battle_title_callback}
    HARD_BATTLE_TITLE_COUNTDOWN=${hard_battle_title_countdown})

target_link_libraries(ramma_recomp PRIVATE hard_battle)
get_property(hard_battle_multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(hard_battle_multi_config)
    # Multi-config generators put executables in per-config folders; give each its ROM selection.
    file(GENERATE OUTPUT "$<TARGET_FILE_DIR:ramma_recomp>/hard_battle_rom_path.txt"
        CONTENT "${RAMMA_HARD_BATTLE_ROM}\n")
endif()
target_compile_definitions(ramma_recomp PRIVATE RAMMA_HARD_BATTLE)

if(WIN32)
    add_executable(hard_battle_preview WIN32 "${hard_battle_sources}/hard_battle_preview_win32.cpp")
    target_link_libraries(hard_battle_preview PRIVATE hard_battle ramma_snes_preview_win32)
    if(MINGW)
        target_link_options(hard_battle_preview PRIVATE -static -static-libgcc -static-libstdc++)
    endif()
    install(TARGETS hard_battle_preview ramma_spc
        RUNTIME DESTINATION . COMPONENT HardBattlePreview)
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/hard_battle_rom_path.txt"
        DESTINATION . COMPONENT HardBattlePreview)
    install(FILES "${PROJECT_SOURCE_DIR}/third_party/snes_spc/license.txt"
        DESTINATION . RENAME snes_spc-license.txt COMPONENT HardBattlePreview)
elseif(TARGET ramma_snes_preview_sdl3)
    add_executable(hard_battle_preview "${hard_battle_sources}/hard_battle_preview_sdl3.cpp")
    target_link_libraries(hard_battle_preview PRIVATE hard_battle ramma_snes_preview_sdl3)
    set_target_properties(hard_battle_preview PROPERTIES
        BUILD_RPATH "$<TARGET_FILE_DIR:ramma_spc>"
        INSTALL_RPATH "$<IF:$<PLATFORM_ID:Darwin>,@loader_path,$ORIGIN>")
    install(TARGETS hard_battle_preview ramma_spc
        RUNTIME DESTINATION . COMPONENT HardBattlePreview
        LIBRARY DESTINATION . COMPONENT HardBattlePreview)
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/hard_battle_rom_path.txt"
        DESTINATION . COMPONENT HardBattlePreview)
    install(FILES "${PROJECT_SOURCE_DIR}/third_party/snes_spc/license.txt"
        DESTINATION . RENAME snes_spc-license.txt COMPONENT HardBattlePreview)
endif()

if(BUILD_TESTING)
    add_test(NAME hard_battle_generated
        COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/check_generated.py"
            --edition "${hard_battle_edition}" --build-dir "${CMAKE_CURRENT_BINARY_DIR}")
    set_tests_properties(hard_battle_generated PROPERTIES LABELS lifter TIMEOUT 240)
endif()

if(BUILD_TESTING AND hard_battle_edition STREQUAL "hard_battle_usa")
    add_executable(hard_battle_boot_test tests/hard_battle_boot.cpp)
    target_link_libraries(hard_battle_boot_test PRIVATE hard_battle)
    if(MINGW)
        # Exercise boot and options with the default MSVC stack reserve.
        target_link_options(hard_battle_boot_test PRIVATE "LINKER:--stack,1048576")
    endif()
    add_executable(hard_battle_story_replay tests/hard_battle_story_replay.cpp)
    target_link_libraries(hard_battle_story_replay PRIVATE hard_battle)
    add_executable(hard_battle_move_probe tests/hard_battle_move_probe.cpp)
    target_link_libraries(hard_battle_move_probe PRIVATE hard_battle)
    add_executable(hard_battle_versus_replay tests/hard_battle_versus_replay.cpp)
    target_link_libraries(hard_battle_versus_replay PRIVATE hard_battle)
    add_executable(hard_battle_team_replay tests/hard_battle_team_replay.cpp)
    target_link_libraries(hard_battle_team_replay PRIVATE hard_battle)
    add_test(NAME hard_battle_team_natural
        COMMAND hard_battle_team_replay "${RAMMA_HARD_BATTLE_ROM}" 0,1,2,3,4 6,7,8,9,10 10 --natural)
    add_test(NAME hard_battle_team_split_draw
        COMMAND hard_battle_team_replay "${RAMMA_HARD_BATTLE_ROM}" 0,3,5,8,10 1,2,6,9,11 21
                --split --cancel --draw)
    add_test(NAME hard_battle_team_extra_probe
        COMMAND hard_battle_move_probe "${RAMMA_HARD_BATTLE_ROM}" 11 extra-release-forward-120 --team-port 1)
    set_tests_properties(hard_battle_team_natural hard_battle_team_split_draw hard_battle_team_extra_probe
        PROPERTIES LABELS "team" TIMEOUT 90)
    add_test(NAME hard_battle_versus_split_and_rematch
        COMMAND hard_battle_versus_replay "${RAMMA_HARD_BATTLE_ROM}" 0 2 0 --split --rematch)
    add_test(NAME hard_battle_versus_natural_stage12
        COMMAND hard_battle_versus_replay "${RAMMA_HARD_BATTLE_ROM}" 1 7 1 --natural --arena 7)
    add_test(NAME hard_battle_versus_second_port_special
        COMMAND hard_battle_move_probe "${RAMMA_HARD_BATTLE_ROM}" 6 special-close-both --versus-port 1)
    set_tests_properties(hard_battle_versus_split_and_rematch hard_battle_versus_natural_stage12
        hard_battle_versus_second_port_special PROPERTIES LABELS "versus" TIMEOUT 60)
    foreach(scenario IN ITEMS jump-down-power jump-down-both)
        add_test(NAME hard_battle_moveset_mousse_${scenario}
            COMMAND hard_battle_move_probe "${RAMMA_HARD_BATTLE_ROM}" 4 "${scenario}")
        set_tests_properties(hard_battle_moveset_mousse_${scenario} PROPERTIES LABELS "moveset" TIMEOUT 30)
    endforeach()
    foreach(scenario IN ITEMS near-both forward-both retreat-both)
        add_test(NAME hard_battle_moveset_genma_${scenario}
            COMMAND hard_battle_move_probe "${RAMMA_HARD_BATTLE_ROM}" 6 "${scenario}")
        set_tests_properties(hard_battle_moveset_genma_${scenario} PROPERTIES LABELS "moveset" TIMEOUT 30)
    endforeach()
    add_test(NAME hard_battle_special_mousse_charge
        COMMAND hard_battle_move_probe "${RAMMA_HARD_BATTLE_ROM}" 4 special-release-forward-120)
    add_test(NAME hard_battle_special_ukyo_charge
        COMMAND hard_battle_move_probe "${RAMMA_HARD_BATTLE_ROM}" 5 special-release-down-90)
    set_tests_properties(hard_battle_special_mousse_charge hard_battle_special_ukyo_charge
        PROPERTIES LABELS "moveset;specials" TIMEOUT 30)
    foreach(cursor RANGE 0 9)
        add_test(NAME hard_battle_story_${cursor}
            COMMAND hard_battle_story_replay "${RAMMA_HARD_BATTLE_ROM}" "${cursor}")
        set_tests_properties(hard_battle_story_${cursor} PROPERTIES LABELS "roster" TIMEOUT 120)
    endforeach()
    add_test(NAME hard_battle_opening_scene
        COMMAND hard_battle_boot_test "${RAMMA_HARD_BATTLE_ROM}")
    foreach(timer RANGE 0 3)
        add_test(NAME hard_battle_options_timer_${timer}
            COMMAND hard_battle_boot_test "${RAMMA_HARD_BATTLE_ROM}" --options "${timer}")
    endforeach()
    add_executable(hard_battle_audio_test tests/hard_battle_audio.cpp)
    target_link_libraries(hard_battle_audio_test PRIVATE hard_battle)
    add_test(NAME hard_battle_audio
        COMMAND hard_battle_audio_test "${RAMMA_HARD_BATTLE_ROM}")
    add_test(NAME hard_battle_options_audio
        COMMAND hard_battle_audio_test "${RAMMA_HARD_BATTLE_ROM}" --options)
    set(RAMMA_HARD_BATTLE_TITLE_GRAPHIC_ROM "" CACHE FILEPATH "Japan revision 0 ROM for the USA content test")
    if(RAMMA_HARD_BATTLE_TITLE_GRAPHIC_ROM)
        add_executable(hard_battle_content_test tests/hard_battle_content.cpp)
        target_link_libraries(hard_battle_content_test PRIVATE hard_battle)
        add_test(NAME hard_battle_title_graphic COMMAND hard_battle_content_test
            "${RAMMA_HARD_BATTLE_ROM}" "${RAMMA_HARD_BATTLE_TITLE_GRAPHIC_ROM}")
    endif()
elseif(BUILD_TESTING AND hard_battle_edition STREQUAL "hard_battle_jpn")
    add_executable(hard_battle_jpn_test tests/hard_battle_jpn.cpp)
    target_link_libraries(hard_battle_jpn_test PRIVATE hard_battle)
    add_test(NAME hard_battle_jpn_opening
        COMMAND hard_battle_jpn_test "${RAMMA_HARD_BATTLE_ROM}")
endif()
