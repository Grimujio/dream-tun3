cmake_minimum_required(VERSION 3.20)
project(TunshiRefactored VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(TUNSHI_WARNINGS_AS_ERRORS "Treat compiler warnings in project targets as errors" ON)
option(TUNSHI_SANITIZE "Enable address and undefined-behavior sanitizers" OFF)

if(TUNSHI_SANITIZE)
  if(MSVC)
    set(TUNSHI_SANITIZE_COMPILE_OPTIONS /fsanitize=address)
    set(TUNSHI_SANITIZE_LINK_OPTIONS /fsanitize=address)
  else()
    include(CheckCXXSourceCompiles)
    set(CMAKE_REQUIRED_FLAGS "-fsanitize=address,undefined")
    set(CMAKE_REQUIRED_LINK_OPTIONS "-fsanitize=address,undefined")
    check_cxx_source_compiles("int main(){return 0;}" TUNSHI_SANITIZERS_AVAILABLE)
    unset(CMAKE_REQUIRED_FLAGS)
    unset(CMAKE_REQUIRED_LINK_OPTIONS)
    if(NOT TUNSHI_SANITIZERS_AVAILABLE)
      message(FATAL_ERROR
        "TUNSHI_SANITIZE=ON needs a toolchain with ASan/UBSan runtimes. "
        "The MinGW GCC in this checkout cannot link -lasan/-lubsan; use the "
        "windows-clang-asan preset with an LLVM-MinGW toolchain, or set TUNSHI_SANITIZE=OFF.")
    endif()
    set(TUNSHI_SANITIZE_COMPILE_OPTIONS -fsanitize=address,undefined -fno-omit-frame-pointer)
    set(TUNSHI_SANITIZE_LINK_OPTIONS -fsanitize=address,undefined)
  endif()
endif()

# Build identity is embedded in save metadata, crash reports and VERSIONINFO.
set(tunshi_generated_dir "${CMAKE_CURRENT_BINARY_DIR}/generated")
find_package(Git QUIET)
set(TUNSHI_BUILD_REVISION "unknown")
set(TUNSHI_BUILD_BRANCH "unknown")
set(tunshi_build_dirty "")
if(Git_FOUND)
  execute_process(
    COMMAND "${GIT_EXECUTABLE}" rev-parse --short=12 HEAD
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    RESULT_VARIABLE tunshi_git_result
    OUTPUT_VARIABLE TUNSHI_BUILD_REVISION
    OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  if(NOT tunshi_git_result EQUAL 0)
    set(TUNSHI_BUILD_REVISION "unknown")
  endif()
  execute_process(
    COMMAND "${GIT_EXECUTABLE}" rev-parse --abbrev-ref HEAD
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    RESULT_VARIABLE tunshi_git_result
    OUTPUT_VARIABLE TUNSHI_BUILD_BRANCH
    OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  if(NOT tunshi_git_result EQUAL 0)
    set(TUNSHI_BUILD_BRANCH "unknown")
  endif()
  execute_process(
    COMMAND "${GIT_EXECUTABLE}" status --porcelain --untracked-files=no
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    RESULT_VARIABLE tunshi_git_result
    OUTPUT_VARIABLE tunshi_git_status
    OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  if(tunshi_git_result EQUAL 0 AND NOT tunshi_git_status STREQUAL "")
    set(tunshi_build_dirty "-dirty")
  endif()
endif()
foreach(tunshi_git_value IN ITEMS TUNSHI_BUILD_REVISION TUNSHI_BUILD_BRANCH)
  string(REPLACE "\\" "\\\\" ${tunshi_git_value} "${${tunshi_git_value}}")
  string(REPLACE "\"" "\\\"" ${tunshi_git_value} "${${tunshi_git_value}}")
endforeach()
string(TIMESTAMP TUNSHI_BUILD_TIME "%Y-%m-%dT%H:%M:%SZ" UTC)
set(TUNSHI_BUILD_VERSION "${PROJECT_VERSION}")
set(TUNSHI_BUILD_LABEL "${PROJECT_VERSION}+${TUNSHI_BUILD_REVISION}${tunshi_build_dirty}")
configure_file(cmake/build_info.hpp.in "${tunshi_generated_dir}/build_info.hpp" @ONLY)
foreach(tunshi_git_state IN ITEMS HEAD index)
  set(tunshi_git_state_path "${CMAKE_CURRENT_SOURCE_DIR}/.git/${tunshi_git_state}")
  if(EXISTS "${tunshi_git_state_path}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${tunshi_git_state_path}")
  endif()
endforeach()

# Third-party targets keep the toolchain default diagnostics; their headers are
# included as system headers so their warnings never reach the build log.
set(TUNSHI_THIRD_PARTY_TARGETS tunshi_ymfm)

find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)
set(python_requirements "${CMAKE_CURRENT_SOURCE_DIR}/requirements.txt")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${python_requirements}")
file(STRINGS "${python_requirements}" pillow_requirement REGEX "^Pillow==")
execute_process(
  COMMAND "${Python3_EXECUTABLE}" -c "from PIL import Image; import PIL; print('Pillow==' + PIL.__version__)"
  RESULT_VARIABLE pillow_check OUTPUT_VARIABLE pillow_installed OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT pillow_check EQUAL 0 OR NOT pillow_installed STREQUAL pillow_requirement)
  message(FATAL_ERROR "Resource compilation requires ${pillow_requirement}. Install it with:\n"
    "  \"${Python3_EXECUTABLE}\" -m pip install -r \"${python_requirements}\"")
endif()
set(TUNSHI_RESOURCE_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/editable_assets" CACHE PATH "Editable resource input directory")
set(resource_output "${CMAKE_CURRENT_BINARY_DIR}/resources")
file(GLOB_RECURSE editable_resource_inputs LIST_DIRECTORIES false CONFIGURE_DEPENDS "${TUNSHI_RESOURCE_SOURCE}/*")
execute_process(
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/resource_inputs.py"
  OUTPUT_VARIABLE resource_tools OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
string(REPLACE "\n" ";" resource_tools "${resource_tools}")
list(TRANSFORM resource_tools PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${resource_tools})
set(resource_input_list "${CMAKE_CURRENT_BINARY_DIR}/resource-inputs.txt")
file(GENERATE OUTPUT "${resource_input_list}" CONTENT "${editable_resource_inputs}\n${resource_tools}\n")
add_custom_command(OUTPUT "${resource_output}/build-manifest.json"
  COMMAND "${CMAKE_COMMAND}" -E env "PYTHONUTF8=1"
          "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/resource_build.py"
          compile --source "${TUNSHI_RESOURCE_SOURCE}" --output "${resource_output}"
          --cache "${CMAKE_CURRENT_BINARY_DIR}/resource-cache"
  DEPENDS "${resource_input_list}" ${editable_resource_inputs} ${resource_tools}
  COMMENT "Compiling the runtime resource bundle"
  VERBATIM)
add_custom_target(tunshi_resources ALL DEPENDS "${resource_output}/build-manifest.json")

add_custom_target(tunshi_rule_dependencies
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_rule_dependencies.py"
          --source "${CMAKE_CURRENT_SOURCE_DIR}"
  COMMENT "Checking the rule module and layer include boundaries"
  VERBATIM)
set(event_contract_include "${CMAKE_CURRENT_BINARY_DIR}/generated/event_contract.inc")
add_custom_command(OUTPUT "${event_contract_include}"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/event_contract.py" "${event_contract_include}"
  DEPENDS schemas/event_operations.json tools/event_contract.py src/story/events.cpp
          src/story/event_actions.cpp src/story/scene_actions.cpp
  VERBATIM)

add_library(tunshi_ymfm third_party/ymfm/ymfm_opn.cpp third_party/ymfm/ymfm_adpcm.cpp third_party/ymfm/ymfm_ssg.cpp)
target_include_directories(tunshi_ymfm SYSTEM PUBLIC third_party/ymfm)

# The resource layer: static content decoding and the file and save IO it
# needs. It owns no gameplay rule and depends on nothing of the project.
add_library(tunshi_base STATIC
  src/core/content.cpp
  src/core/resource_bundle.cpp
  src/core/checked_json.cpp
  src/core/save_file.cpp
  src/content/text.cpp
  src/content/character_resources.cpp
  src/content/character_catalog.cpp
  src/content/combat_catalog.cpp
  src/content/interface_assets.cpp
  src/content/building_catalog.cpp
)
target_include_directories(tunshi_base PUBLIC include PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
add_dependencies(tunshi_base tunshi_rule_dependencies)

# The rule layer: combat rules and the character and inventory entities they
# own. It never reaches the renderer, the interface, the world or the story.
add_library(tunshi_rules STATIC
  src/characters/progression.cpp
  src/characters/party_roster.cpp
  src/characters/character_record.cpp
  src/characters/party_save.cpp
  src/rules/combat_rules.cpp
  src/rules/equipment_effects.cpp
  src/rules/random.cpp
  src/rules/combat_clock.cpp
  src/rules/combat_ai.cpp
  src/rules/combat_setup.cpp
  src/rules/combat_settlement.cpp
  src/rules/combat_spells.cpp
  src/rules/combat_effects.cpp
  src/rules/combat_traits.cpp
  src/rules/combat_targets.cpp
  src/inventory/inventory.cpp
  src/inventory/economy.cpp
)
target_link_libraries(tunshi_rules PUBLIC tunshi_base)
add_dependencies(tunshi_rules tunshi_rule_dependencies)

# The audio layer: PSG and PCM synthesis over the decoded resources.
add_library(tunshi_audio STATIC
  src/audio/synthesis.cpp
  src/audio/psg.cpp
  src/audio/pcm.cpp
)
target_link_libraries(tunshi_audio PUBLIC tunshi_base PRIVATE tunshi_ymfm)

# The presentation layer: the scene model and the software rasteriser that
# draws it. It reads the resource and rule layers and never the session.
add_library(tunshi_render STATIC
  src/scene/actors.cpp
  src/scene/actor_codec.cpp
  src/scene/motion.cpp
  src/scene/reaction.cpp
  src/scene/camera.cpp
  src/scene/overlay.cpp
  src/scene/ensemble.cpp
  src/render/scene.cpp
  src/render/world_view.cpp
  src/render/world_map.cpp
  src/render/sprite_bank.cpp
  src/render/interface_plane.hpp
  src/render/interface_menu_view.cpp
  src/render/interface_shop_view.cpp
  src/render/interface_battle_view.cpp
  src/render/battle_view.cpp
  src/render/battle_renderer.cpp
  src/render/battle_overlays.cpp
  src/render/battle_effect_instance.cpp
  src/render/battle_opening.cpp
  src/render/battle_result_view.cpp
)
target_link_libraries(tunshi_render PUBLIC tunshi_base tunshi_rules)

# The session layer: interaction, battle, story and the world session that
# routes them. It consumes every layer below and owns the running state.
add_library(tunshi_game STATIC
  "${event_contract_include}"
  src/ui/field_interaction.cpp
  src/ui/menu_model.cpp
  src/ui/shop_model.cpp
  src/ui/treasure_model.cpp
  src/ui/battle_interaction.cpp
  src/ui/battle_hud_model.cpp
  src/ui/menu.cpp
  src/ui/shop.cpp
  src/ui/treasure.cpp
  src/battle/runtime.cpp
  src/battle/runtime_escape.cpp
  src/battle/runtime_outcome.cpp
  src/battle/session.cpp
  src/world/field_interaction.cpp
  src/world/world_composition.cpp
  src/world/session.cpp
  src/world/building_system.cpp
  src/world/party.cpp
  src/world/save_slots.cpp
  src/world/save.cpp
  src/world/motion.cpp
  src/world/scene_motion.cpp
  src/world/scene_metadata.cpp
  src/world/observe.cpp
  src/world/assets.cpp
  src/world/npcs.cpp
  src/story/dialogue.cpp
  src/world/camera.cpp
  src/world/input.cpp
  src/world/effects.cpp
  src/world/audio.cpp
  src/world/field.cpp
  src/world/wave.cpp
  src/world/decorations.cpp
  src/world/narration.cpp
  src/world/credits.cpp
  src/world/actors.cpp
  src/world/map_progress.cpp
  src/world/terrain.cpp
  src/story/session.cpp
  src/story/events.cpp
  src/story/scene_actions.cpp
  src/story/event_actions.cpp
  src/story/campaign.cpp
  src/story/event_schema.cpp
  src/story/npc_conversations.cpp
  src/story/ensemble.cpp
)
target_link_libraries(tunshi_game PUBLIC tunshi_base tunshi_rules tunshi_audio tunshi_render)
target_include_directories(tunshi_game PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")

# The aggregate keeps every existing target and test on one link line while
# the layers above keep the boundaries at link time.
add_library(tunshi_core INTERFACE)
target_link_libraries(tunshi_core INTERFACE tunshi_base tunshi_rules tunshi_audio tunshi_render tunshi_game)

add_executable(tunshi_inspect src/app/inspect.cpp)
target_link_libraries(tunshi_inspect PRIVATE tunshi_core)

if(WIN32)
  enable_language(RC)
  set(tunshi_game_icon "${CMAKE_CURRENT_SOURCE_DIR}/src/app/tunshi_game.ico")
  set(TUNSHI_ICON_RESOURCE "IDI_TUNSHI_GAME ICON \"${tunshi_game_icon}\"")
  set(TUNSHI_FILE_DESCRIPTION "吞食天地 III")
  set(TUNSHI_INTERNAL_NAME "tunshi_game")
  set(TUNSHI_ORIGINAL_FILENAME "tunshi_game.exe")
  set(tunshi_game_version_rc "${tunshi_generated_dir}/tunshi_game_version.rc")
  configure_file(cmake/windows_version.rc.in "${tunshi_game_version_rc}" @ONLY)
  set_source_files_properties("${tunshi_game_version_rc}" PROPERTIES OBJECT_DEPENDS "${tunshi_game_icon}")
  set(TUNSHI_ICON_RESOURCE "")
  set(TUNSHI_FILE_DESCRIPTION "吞食天地 III 游戏设置")
  set(TUNSHI_INTERNAL_NAME "tunshi_game_settings")
  set(TUNSHI_ORIGINAL_FILENAME "游戏设置.exe")
  set(tunshi_settings_version_rc "${tunshi_generated_dir}/tunshi_game_settings_version.rc")
  configure_file(cmake/windows_version.rc.in "${tunshi_settings_version_rc}" @ONLY)

  add_library(tunshi_game_preferences STATIC src/platform/game_preferences.cpp)
  target_include_directories(tunshi_game_preferences PUBLIC include)
  target_compile_definitions(tunshi_game_preferences PRIVATE NOMINMAX)
  add_library(tunshi_platform STATIC src/platform/crash_report.cpp)
  target_include_directories(tunshi_platform PUBLIC include PRIVATE "${tunshi_generated_dir}")
  target_link_libraries(tunshi_platform PUBLIC dbghelp)
  add_executable(tunshi_game_settings WIN32
    src/platform/game_settings.cpp src/platform/game_settings.rc "${tunshi_settings_version_rc}")
  set_target_properties(tunshi_game_settings PROPERTIES OUTPUT_NAME "游戏设置")
  target_link_libraries(tunshi_game_settings PRIVATE tunshi_game_preferences user32 comctl32 dinput8 dxguid)
  target_compile_definitions(tunshi_game_settings PRIVATE UNICODE _UNICODE NOMINMAX)

  add_executable(tunshi_client WIN32 src/app/windows.cpp "${tunshi_game_version_rc}")
  set_target_properties(tunshi_client PROPERTIES OUTPUT_NAME "tunshi_game")
  target_link_libraries(tunshi_client PRIVATE tunshi_core tunshi_platform tunshi_game_preferences user32 gdi32 gdiplus winmm shell32 shlwapi dinput8 dxguid)
  target_compile_definitions(tunshi_client PRIVATE UNICODE _UNICODE NOMINMAX)
  if(MINGW)
    target_link_options(tunshi_client PRIVATE -static -municode)
    target_link_options(tunshi_game_settings PRIVATE -static -municode)
  endif()
endif()

include(CTest)
set(TUNSHI_TEST_CONTENT "${resource_output}" CACHE PATH "Compiled runtime resources used by tests")
option(TUNSHI_RESOURCE_TOOL_TESTS "Run Python/Pillow authoring and resource compiler checks" OFF)
if(BUILD_TESTING)
  add_executable(equipment_effect_tests tests/equipment_effect_tests.cpp)
  target_link_libraries(equipment_effect_tests PRIVATE tunshi_core)
  if(MINGW)
    target_link_options(equipment_effect_tests PRIVATE -static)
  endif()
  add_executable(armor_crafting_tests tests/armor_crafting_tests.cpp)
  target_link_libraries(armor_crafting_tests PRIVATE tunshi_core)
  if(MINGW)
    target_link_options(armor_crafting_tests PRIVATE -static)
  endif()
  add_executable(economy_integration_tests tests/economy_integration_tests.cpp)
  target_link_libraries(economy_integration_tests PRIVATE tunshi_core)
  if(MINGW)
    target_link_options(economy_integration_tests PRIVATE -static)
  endif()
  add_executable(inventory_transaction_tests tests/inventory_transaction_tests.cpp)
  target_link_libraries(inventory_transaction_tests PRIVATE tunshi_core)
  if(MINGW)
    target_link_options(inventory_transaction_tests PRIVATE -static)
  endif()
  add_executable(final_battle_capture tests/final_battle_capture.cpp)
  target_link_libraries(final_battle_capture PRIVATE tunshi_core)
  if(MINGW)
    target_link_options(final_battle_capture PRIVATE -static)
  endif()
  add_executable(bowang_capture build/tmp/bowang_capture.cpp)
  target_link_libraries(bowang_capture PRIVATE tunshi_core)
  target_include_directories(bowang_capture PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/tests")
  if(MINGW)
    target_link_options(bowang_capture PRIVATE -static)
  endif()
  add_executable(tunshi_route src/app/route.cpp)
  target_link_libraries(tunshi_route PRIVATE tunshi_core)
  if(MINGW)
    target_link_options(tunshi_route PRIVATE -static)
  endif()
  # Test executables parse narrow argv as UTF-8. Use paths relative to CTest's
  # build-directory working directory to keep the checkout path out of argv.
  file(RELATIVE_PATH test_content "${CMAKE_CURRENT_BINARY_DIR}" "${TUNSHI_TEST_CONTENT}")
  add_test(NAME equipment_effect COMMAND equipment_effect_tests "${test_content}")
  add_test(NAME armor_crafting COMMAND armor_crafting_tests "${test_content}")
  add_test(NAME economy_integration COMMAND economy_integration_tests "${test_content}" "test-output/economy-integration")
  add_test(NAME inventory_transaction COMMAND inventory_transaction_tests "${test_content}" "test-output/inventory-transaction")
  add_test(NAME mainline_opening_route COMMAND tunshi_route "${test_content}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/mainline-opening-route.json" "test-output/natural-opening-route")
  add_test(NAME mainline_first_journey_route COMMAND tunshi_route "${test_content}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/mainline-first-journey-route.json" "test-output/natural-first-journey-route")
  add_test(NAME mainline_northeast_cave_route COMMAND tunshi_route "${test_content}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/mainline-northeast-cave-route.json" "test-output/natural-northeast-cave-route")
  add_test(NAME mainline_yuanshu_approach_route COMMAND tunshi_route "${test_content}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/mainline-yuanshu-approach-route.json" "test-output/natural-yuanshu-approach-route")
  add_test(NAME taodong_city_route COMMAND tunshi_route "${test_content}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/taodong-city-route.json" "test-output/taodong-city-route")
  add_test(NAME taodong_campaign_route COMMAND tunshi_route "${test_content}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/taodong-campaign-route.json" "test-output/taodong-campaign-route")
  add_test(NAME economy_tools COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/economy_tool_tests.py" "${TUNSHI_TEST_CONTENT}")
  set_tests_properties(economy_tools PROPERTIES ENVIRONMENT "PYTHONUTF8=1")
  set(current_source_fixtures "${CMAKE_CURRENT_BINARY_DIR}/test-output/current-source-fixtures")
  add_test(NAME current_source_fixtures COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/current_source_fixtures.py"
    --base "${TUNSHI_TEST_CONTENT}" --output "${current_source_fixtures}")
  set_tests_properties(current_source_fixtures PROPERTIES FIXTURES_SETUP current-source LABELS "resource-tools" TIMEOUT 300 ENVIRONMENT "PYTHONUTF8=1")
  add_executable(npc_conversation_tests tests/npc_conversation_tests.cpp)
  target_link_libraries(npc_conversation_tests PRIVATE tunshi_core)
  if(MINGW)
    target_link_options(npc_conversation_tests PRIVATE -static)
  endif()
  add_test(NAME npc_conversation COMMAND npc_conversation_tests ${test_content} ${current_source_fixtures}/npc-conversations test-output/npc-conversation)
  add_executable(event_reward_tests tests/event_reward_tests.cpp)
  target_link_libraries(event_reward_tests PRIVATE tunshi_core)
  if(MINGW)
    target_link_options(event_reward_tests PRIVATE -static)
  endif()
  add_test(NAME event_reward COMMAND event_reward_tests ${test_content} ${current_source_fixtures}/event-rewards test-output/event-reward)
  add_executable(native_character_tests tests/native_character_tests.cpp)
  target_link_libraries(native_character_tests PRIVATE tunshi_core)
  if(MINGW)
    target_link_options(native_character_tests PRIVATE -static)
  endif()
  add_test(NAME native_character COMMAND native_character_tests ${test_content} ${current_source_fixtures}/native-character test-output/native-character)
  add_executable(unified_event_tests tests/unified_event_tests.cpp)
  target_link_libraries(unified_event_tests PRIVATE tunshi_core)
  if(MINGW)
    target_link_options(unified_event_tests PRIVATE -static)
  endif()
  add_test(NAME unified_event COMMAND unified_event_tests ${test_content} ${current_source_fixtures}/unified-events test-output/unified-event)
  set_tests_properties(npc_conversation native_character unified_event event_reward PROPERTIES FIXTURES_REQUIRED current-source)
  add_executable(mainline_source_tests tests/mainline_source_tests.cpp)
  target_link_libraries(mainline_source_tests PRIVATE tunshi_core)
  if(MINGW)
    target_link_options(mainline_source_tests PRIVATE -static)
  endif()
  add_test(NAME mainline_source COMMAND mainline_source_tests "${test_content}" "${current_source_fixtures}/mainline-edit" "test-output/mainline-source")
  add_executable(ensemble_event_tests tests/ensemble_event_tests.cpp)
  target_link_libraries(ensemble_event_tests PRIVATE tunshi_core)
  if(MINGW)
    target_link_options(ensemble_event_tests PRIVATE -static)
  endif()
  add_test(NAME ensemble_event COMMAND ensemble_event_tests "${test_content}" "${current_source_fixtures}/ensemble.json" "test-output/ensemble-event")
  add_executable(campaign_tests tests/campaign_tests.cpp)
  target_link_libraries(campaign_tests PRIVATE tunshi_core)
  if(MINGW)
    target_link_options(campaign_tests PRIVATE -static)
  endif()
  add_test(NAME campaign COMMAND campaign_tests "${test_content}" "${current_source_fixtures}/campaign.json" "test-output/campaign")
  add_executable(story_runtime_tests tests/story_runtime_tests.cpp)
  target_link_libraries(story_runtime_tests PRIVATE tunshi_core)
  if(MINGW)
    target_link_options(story_runtime_tests PRIVATE -static)
  endif()
  add_test(NAME story_runtime COMMAND story_runtime_tests "${test_content}" "${current_source_fixtures}/story-probe" "test-output/story-runtime")
  set_tests_properties(mainline_source ensemble_event campaign story_runtime PROPERTIES FIXTURES_REQUIRED current-source)
  if(WIN32)
    add_executable(win32_presentation_tests tests/win32_presentation_tests.cpp)
    target_link_libraries(win32_presentation_tests PRIVATE tunshi_core user32 gdi32)
    if(MINGW)
      target_link_options(win32_presentation_tests PRIVATE -static)
    endif()
    add_test(NAME win32_presentation COMMAND win32_presentation_tests "${test_content}")
    add_executable(tunshi_windows_checks tests/windows_smoke.cpp)
    target_compile_definitions(tunshi_windows_checks PRIVATE UNICODE _UNICODE NOMINMAX)
    target_link_libraries(tunshi_windows_checks PRIVATE tunshi_core user32 gdi32 gdiplus winmm shlwapi dinput8 dxguid)
    if(MINGW)
      target_link_options(tunshi_windows_checks PRIVATE -static -municode)
    endif()
    foreach(mode opening world audio records startup gamepad)
      add_test(NAME windows_${mode} COMMAND tunshi_windows_checks ${mode} "${TUNSHI_TEST_CONTENT}" "${CMAKE_CURRENT_BINARY_DIR}/test-output/window-${mode}")
      set_tests_properties(windows_${mode} PROPERTIES TIMEOUT 50)
    endforeach()
    add_executable(crash_report_tests tests/crash_report_tests.cpp)
    target_link_libraries(crash_report_tests PRIVATE tunshi_platform)
    target_include_directories(crash_report_tests PRIVATE "${tunshi_generated_dir}")
    if(MINGW)
      target_link_options(crash_report_tests PRIVATE -static)
    endif()
    add_test(NAME crash_report COMMAND crash_report_tests "test-output/crash-report")
  endif()
  foreach(component audio frame_pacer resource_bundle keyboard accessory_stacking status_random bowang_party save_unbound weiyan_story)
    add_executable(${component}_tests tests/${component}_tests.cpp)
    target_link_libraries(${component}_tests PRIVATE tunshi_core)
    if(MINGW)
      target_link_options(${component}_tests PRIVATE -static)
    endif()
  endforeach()
  set(audio_output "test-output/audio")
  file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/${audio_output}")
  if(WIN32)
    target_link_libraries(keyboard_tests PRIVATE tunshi_game_preferences winmm)
    target_compile_definitions(keyboard_tests PRIVATE NOMINMAX)
  endif()
  add_test(NAME keyboard COMMAND keyboard_tests)
  add_executable(gamepad_tests tests/gamepad_tests.cpp)
  target_link_libraries(gamepad_tests PRIVATE tunshi_core)
  if(WIN32)
    target_link_libraries(gamepad_tests PRIVATE tunshi_game_preferences dinput8 dxguid)
    target_compile_definitions(gamepad_tests PRIVATE NOMINMAX)
  endif()
  if(MINGW)
    target_link_options(gamepad_tests PRIVATE -static)
  endif()
  add_test(NAME gamepad COMMAND gamepad_tests)
  add_test(NAME bowang_party COMMAND bowang_party_tests "${test_content}")
  add_test(NAME weiyan_story COMMAND weiyan_story_tests "${test_content}")
  add_test(NAME status_random COMMAND status_random_tests "${test_content}")
  add_test(NAME accessory_stacking COMMAND accessory_stacking_tests "${test_content}")
  add_test(NAME frame_pacer COMMAND frame_pacer_tests "${audio_output}")
  add_test(NAME audio COMMAND audio_tests "${test_content}" "${audio_output}")
  add_test(NAME resource_bundle COMMAND resource_bundle_tests "${test_content}" "test-output/resource-bundle")
  add_test(NAME save_unbound COMMAND save_unbound_tests "${test_content}" "test-output/save-unbound")
  add_executable(battle_interaction_tests tests/battle_interaction_tests.cpp)
  target_link_libraries(battle_interaction_tests PRIVATE tunshi_core)
  if(MINGW)
    target_link_options(battle_interaction_tests PRIVATE -static)
  endif()
  add_test(NAME battle_interaction COMMAND battle_interaction_tests "${test_content}" "test-output/battle-interaction")
  add_executable(battle_traits_tests tests/battle_traits_tests.cpp)
  target_link_libraries(battle_traits_tests PRIVATE tunshi_core)
  if(MINGW)
    target_link_options(battle_traits_tests PRIVATE -static)
  endif()
  add_test(NAME battle_traits COMMAND battle_traits_tests "${test_content}")
  if(TUNSHI_RESOURCE_TOOL_TESTS)
    set(resource_test_tmp "${CMAKE_CURRENT_BINARY_DIR}/test-output/resource-tools")
    file(MAKE_DIRECTORY "${resource_test_tmp}")
    add_test(NAME resource_tools COMMAND "${Python3_EXECUTABLE}" -m unittest discover -s tests -p "*tool_tests.py" -v)
    set_tests_properties(resource_tools PROPERTIES
      WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
      ENVIRONMENT "TMP=${resource_test_tmp};TEMP=${resource_test_tmp};TMPDIR=${resource_test_tmp};PYTHONUTF8=1"
      LABELS "resource-tools")
  endif()
  add_executable(world_view_tests tests/world_view_tests.cpp)
  target_link_libraries(world_view_tests PRIVATE tunshi_core)
  add_test(NAME world_view COMMAND world_view_tests "${test_content}")
  add_executable(field_treasure_tests tests/field_treasure_tests.cpp)
  target_link_libraries(field_treasure_tests PRIVATE tunshi_core)
  add_test(NAME field_treasure COMMAND field_treasure_tests "${test_content}")
  add_executable(scene_motion_tests tests/scene_motion_tests.cpp)
  target_link_libraries(scene_motion_tests PRIVATE tunshi_core)
  add_test(NAME scene_motion COMMAND scene_motion_tests "${test_content}" "test-output/scene-motion")
  add_executable(scene_reaction_tests tests/scene_reaction_tests.cpp)
  target_link_libraries(scene_reaction_tests PRIVATE tunshi_core)
  add_test(NAME scene_reaction COMMAND scene_reaction_tests)
  add_executable(scene_camera_tests tests/scene_camera_tests.cpp)
  target_link_libraries(scene_camera_tests PRIVATE tunshi_core)
  add_test(NAME scene_camera COMMAND scene_camera_tests)
  add_executable(scene_effect_state_tests tests/scene_effect_state_tests.cpp)
  target_link_libraries(scene_effect_state_tests PRIVATE tunshi_core)
  add_test(NAME scene_effect_state COMMAND scene_effect_state_tests)
  add_executable(scene_transition_tests tests/scene_transition_tests.cpp)
  target_link_libraries(scene_transition_tests PRIVATE tunshi_core)
  add_test(NAME scene_transition COMMAND scene_transition_tests "${test_content}" "${current_source_fixtures}/ensemble.json" "test-output/scene-transition")
  set_tests_properties(scene_transition PROPERTIES FIXTURES_REQUIRED current-source)
  add_executable(battle_session_domain_tests tests/battle_session_domain_tests.cpp)
  target_link_libraries(battle_session_domain_tests PRIVATE tunshi_core)
  add_test(NAME battle_session_domain COMMAND battle_session_domain_tests "${test_content}")
  add_executable(taodong_battle_trials tests/taodong_battle_trials.cpp)
  target_link_libraries(taodong_battle_trials PRIVATE tunshi_core)
  if(MINGW)
    target_link_options(taodong_battle_trials PRIVATE -static)
  endif()
  add_test(NAME taodong_battle_trials COMMAND taodong_battle_trials "${test_content}" "test-output/taodong-battle-trials")
  add_executable(event_domain_tests tests/event_domain_tests.cpp)
  target_link_libraries(event_domain_tests PRIVATE tunshi_core)
  add_test(NAME event_domain COMMAND event_domain_tests "${test_content}" "test-output/event-domain")
  add_executable(absent_leader_tests tests/absent_leader_tests.cpp)
  target_link_libraries(absent_leader_tests PRIVATE tunshi_core)
  add_test(NAME absent_leader COMMAND absent_leader_tests "${test_content}")
  add_executable(party_save_tests tests/party_save_tests.cpp)
  target_link_libraries(party_save_tests PRIVATE tunshi_core)
  add_test(NAME party_save COMMAND party_save_tests "${test_content}" "test-output/party-save")
  add_executable(party_roster_tests tests/party_roster_tests.cpp)
  target_link_libraries(party_roster_tests PRIVATE tunshi_core)
  add_test(NAME party_roster COMMAND party_roster_tests "${test_content}" "test-output/party-roster-character")
  add_executable(character_resources_tests tests/character_resources_tests.cpp)
  target_link_libraries(character_resources_tests PRIVATE tunshi_core)
  add_test(NAME character_resources COMMAND character_resources_tests
    "${test_content}"
    "test-output/character-resources")
  add_executable(building_system_tests tests/building_system_tests.cpp)
  target_link_libraries(building_system_tests PRIVATE tunshi_core)
  add_test(NAME building_system COMMAND building_system_tests "${test_content}")
  add_test(NAME building_compiler_tool COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/building_compiler_tool_tests.py")
endif()
if(MINGW)
  target_link_options(tunshi_inspect PRIVATE -static)
  if(BUILD_TESTING)
    target_link_options(world_view_tests PRIVATE -static)
    target_link_options(scene_motion_tests PRIVATE -static)
    target_link_options(scene_reaction_tests PRIVATE -static)
    target_link_options(scene_camera_tests PRIVATE -static)
    target_link_options(scene_effect_state_tests PRIVATE -static)
    target_link_options(scene_transition_tests PRIVATE -static)
    target_link_options(battle_session_domain_tests PRIVATE -static)
    target_link_options(event_domain_tests PRIVATE -static)
    target_link_options(absent_leader_tests PRIVATE -static)
    target_link_options(party_save_tests PRIVATE -static)
    target_link_options(party_roster_tests PRIVATE -static)
    target_link_options(character_resources_tests PRIVATE -static)
    target_link_options(building_system_tests PRIVATE -static)
  endif()
endif()

# Every self-owned target compiles with the project warning set so no own
# source or test ships a diagnostic. Third-party targets keep the default.
get_property(tunshi_directory_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
foreach(tunshi_target IN LISTS tunshi_directory_targets)
  if(tunshi_target IN_LIST TUNSHI_THIRD_PARTY_TARGETS)
    continue()
  endif()
  get_target_property(tunshi_target_type ${tunshi_target} TYPE)
  if(NOT tunshi_target_type MATCHES "^(EXECUTABLE|STATIC_LIBRARY|SHARED_LIBRARY)$")
    continue()
  endif()
  if(MSVC)
    target_compile_options(${tunshi_target} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/W4> $<$<COMPILE_LANGUAGE:CXX>:/utf-8>)
  else()
    target_compile_options(${tunshi_target} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall> $<$<COMPILE_LANGUAGE:CXX>:-Wextra> $<$<COMPILE_LANGUAGE:CXX>:-Wpedantic>)
  endif()
  if(TUNSHI_WARNINGS_AS_ERRORS)
    if(MSVC)
      target_compile_options(${tunshi_target} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/WX>)
    else()
      target_compile_options(${tunshi_target} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Werror>)
    endif()
  endif()
  if(TUNSHI_SANITIZE)
    target_compile_options(${tunshi_target} PRIVATE ${TUNSHI_SANITIZE_COMPILE_OPTIONS})
    target_link_options(${tunshi_target} PRIVATE ${TUNSHI_SANITIZE_LINK_OPTIONS})
  endif()
endforeach()
