include(FetchContent)
include(GoogleTest)

find_package(SQLite3 REQUIRED)

set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)

set(GOOGLETEST_FETCHCONTENT_ARGS
  URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
)

# DOWNLOAD_EXTRACT_TIMESTAMP was added in CMake 3.24. Ubuntu 22.04 ships
# CMake 3.22, where the unknown keyword is interpreted as a second URL and
# makes FetchContent configuration fail.
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.24)
  list(APPEND GOOGLETEST_FETCHCONTENT_ARGS DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
endif()

FetchContent_Declare(googletest ${GOOGLETEST_FETCHCONTENT_ARGS})

FetchContent_MakeAvailable(googletest)

add_executable(gameplayfootball_math_tests
  base/math_test.cpp
  base/squad_slots_test.cpp
  base/db_text_test.cpp
  base/userdata_test.cpp
  onthepitch/ball_physics_test.cpp
  onthepitch/camera_relative_test.cpp
  base/camera_preset_test.cpp
  onthepitch/player_camera_test.cpp
  onthepitch/gameplay_audit_test.cpp
  onthepitch/controls_audit_test.cpp
  onthepitch/pitch_sampling_test.cpp
)

target_include_directories(gameplayfootball_math_tests PRIVATE
  ${PROJECT_SOURCE_DIR}/src
)

target_link_libraries(gameplayfootball_math_tests PRIVATE
  gf_ballphysicslib
  gf_mathlib
  GTest::gtest_main
)

gtest_discover_tests(gameplayfootball_math_tests
  WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
)

# Velocity state machine unit tests (task 2.5)
add_executable(gameplayfootball_velocity_tests
  onthepitch/velocity_state_test.cpp
)

target_include_directories(gameplayfootball_velocity_tests PRIVATE
  ${PROJECT_SOURCE_DIR}/src
)

target_link_libraries(gameplayfootball_velocity_tests PRIVATE
  GTest::gtest_main
)

gtest_discover_tests(gameplayfootball_velocity_tests
  WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
)

# Match simulation integration tests (task 2.6)
add_executable(gameplayfootball_integration_tests
  integration/match_simulation_test.cpp
)

target_include_directories(gameplayfootball_integration_tests PRIVATE
  ${PROJECT_SOURCE_DIR}/src
)

target_link_libraries(gameplayfootball_integration_tests PRIVATE
  GTest::gtest_main
)

gtest_discover_tests(gameplayfootball_integration_tests
  WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
)

add_executable(gameplayfootball_league_integration_tests
  integration/league_bootstrap_test.cpp
  base/camera_config_test.cpp
  base/settings_persistence_test.cpp
  base/human_player_opacity_test.cpp
  menu/minimap_settings_test.cpp
  menu/minimap_player_highlight_test.cpp
  ${PROJECT_SOURCE_DIR}/src/league/leaguecode.cpp
  ${PROJECT_SOURCE_DIR}/src/league/leaguesetup.cpp
  ${PROJECT_SOURCE_DIR}/src/utils/database.cpp
  ${PROJECT_SOURCE_DIR}/src/utils/xmlloader.cpp
  ${PROJECT_SOURCE_DIR}/src/base/properties.cpp
  ${PROJECT_SOURCE_DIR}/src/base/utils.cpp
)

target_include_directories(gameplayfootball_league_integration_tests PRIVATE
  ${PROJECT_SOURCE_DIR}/src
)

target_link_libraries(gameplayfootball_league_integration_tests PRIVATE
  gf_mathlib
  GTest::gtest_main
  SQLite::SQLite3
)

# The minimap player-highlight sprite-geometry tests decode the real sprite PNGs
# with SDL2_image (the game's own image loader). Link SDL2 + SDL2_image and enable
# those tests only when both are available to this target -- either as modern CMake
# targets (GF_SDL2_*_TARGET, vcpkg/newer distros) or as the classic Find-module
# variables (SDL2_*_LIBRARIES, older distros), matching how the game itself links
# them. The selection-logic tests in the same file always compile and run.
set(GF_MINIMAP_HIGHLIGHT_SDL2_LIBS "")
if(GF_SDL2_TARGET)
  list(APPEND GF_MINIMAP_HIGHLIGHT_SDL2_LIBS ${GF_SDL2_TARGET})
elseif(SDL2_LIBRARIES)
  list(APPEND GF_MINIMAP_HIGHLIGHT_SDL2_LIBS ${SDL2_LIBRARIES})
endif()
if(GF_SDL2_IMAGE_TARGET)
  list(APPEND GF_MINIMAP_HIGHLIGHT_SDL2_LIBS ${GF_SDL2_IMAGE_TARGET})
elseif(SDL2_IMAGE_LIBRARIES)
  list(APPEND GF_MINIMAP_HIGHLIGHT_SDL2_LIBS ${SDL2_IMAGE_LIBRARIES})
endif()
if(GF_MINIMAP_HIGHLIGHT_SDL2_LIBS)
  target_link_libraries(gameplayfootball_league_integration_tests PRIVATE
    ${GF_MINIMAP_HIGHLIGHT_SDL2_LIBS}
  )
  target_compile_definitions(gameplayfootball_league_integration_tests PRIVATE
    GF_MINIMAP_HIGHLIGHT_PNG_TESTS=1
  )
endif()

gtest_discover_tests(gameplayfootball_league_integration_tests
  WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
)

# Career data unit tests (Phase 6: tasks 6.13, 6.16, 6.17)
# Also covers the stat-based match simulation (career_database.cpp).
add_executable(gameplayfootball_career_tests
  career/career_modules_test.cpp
  career/careerdata_test.cpp
  career/career_simulation_test.cpp
  career/career_saveload_test.cpp
  career/career_fixture_test.cpp
  career/career_longrun_audit_test.cpp
  career/career_audit_regression_test.cpp
  career/database_integrity_test.cpp
  menu/slider_ux_test.cpp
  menu/grid_layout_test.cpp
  ${PROJECT_SOURCE_DIR}/src/data/careerdata.cpp
  ${PROJECT_SOURCE_DIR}/src/data/draftdata.cpp
  ${PROJECT_SOURCE_DIR}/src/data/scoutingdata.cpp
  ${PROJECT_SOURCE_DIR}/src/menu/career/career_board.cpp
  ${PROJECT_SOURCE_DIR}/src/menu/career/career_common.cpp
  ${PROJECT_SOURCE_DIR}/src/menu/career/career_database.cpp
  ${PROJECT_SOURCE_DIR}/src/menu/career/career_finance.cpp
  ${PROJECT_SOURCE_DIR}/src/menu/career/career_persistence.cpp
  ${PROJECT_SOURCE_DIR}/src/menu/career/career_sim.cpp
  ${PROJECT_SOURCE_DIR}/src/menu/career/career_sponsors.cpp
  ${PROJECT_SOURCE_DIR}/src/menu/career/career_staff.cpp
  ${PROJECT_SOURCE_DIR}/src/menu/career/career_training.cpp
  ${PROJECT_SOURCE_DIR}/src/menu/career/career_transfers.cpp
  ${PROJECT_SOURCE_DIR}/src/utils/localization.cpp
  ${PROJECT_SOURCE_DIR}/src/base/log.cpp
)

target_include_directories(gameplayfootball_career_tests PRIVATE
  ${PROJECT_SOURCE_DIR}/src
  ${GF_BOOST_INCLUDE_DIRS}
  ${SQLite3_INCLUDE_DIRS}
)

target_link_libraries(gameplayfootball_career_tests PRIVATE
  GTest::gtest_main
  SQLite::SQLite3
)

gtest_discover_tests(gameplayfootball_career_tests
  WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
)

# Exercise the production WAV loader when the SDL game is available.
if(TARGET blunted2)
  add_executable(gameplayfootball_audio_tests audio/wav_loader_test.cpp)
  gf_target_includes(gameplayfootball_audio_tests)
  target_link_libraries(gameplayfootball_audio_tests PRIVATE blunted2 GTest::gtest_main)
  if(GF_SDL2_TARGET)
    target_link_libraries(gameplayfootball_audio_tests PRIVATE ${GF_SDL2_TARGET})
  else()
    target_link_libraries(gameplayfootball_audio_tests PRIVATE ${SDL2_LIBRARIES})
  endif()
  # Share the game's runtime DLL directory on Windows.
  set_target_properties(gameplayfootball_audio_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
  gtest_discover_tests(gameplayfootball_audio_tests
    DISCOVERY_MODE PRE_TEST WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
endif()
