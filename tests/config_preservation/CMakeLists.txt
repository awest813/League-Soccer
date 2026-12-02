# Headless tests for CMakeModules/PreserveConfig.cmake, the helper that seeds
# the runtime football.config from the repo template without overwriting a
# config the user already has (their saved resolution, gamepad mapping and
# calibration live there). Pure CMake: no compiler, no game window, so it runs
# in every CI job that can run ctest.
#
# Each test gets a throwaway directory (the test's own binary dir, wiped at the
# start) and drives the helper through `cmake -P`, then asserts on the result.

set(_gf_preserve_helper "${PROJECT_SOURCE_DIR}/CMakeModules/PreserveConfig.cmake")
set(_gf_preserve_template "${PROJECT_SOURCE_DIR}/data/football.config")

function(gf_add_preserve_config_test name)
  # ctest needs the working directory to exist before it runs the test, and the
  # case wipes it on entry, so create a fresh one at configure time.
  set(case_dir "${CMAKE_CURRENT_BINARY_DIR}/${name}")
  file(MAKE_DIRECTORY "${case_dir}")
  add_test(NAME config_preservation.${name}
    COMMAND ${CMAKE_COMMAND}
      -DHELPER=${_gf_preserve_helper}
      -DTEMPLATE=${_gf_preserve_template}
      -DCASE=${name}
      -P ${CMAKE_CURRENT_SOURCE_DIR}/config_preservation_test.cmake
    WORKING_DIRECTORY ${case_dir})
  set_tests_properties(config_preservation.${name} PROPERTIES
    ENVIRONMENT "GF_PRESERVE_CASE_DIR=${case_dir}")
endfunction()

# Missing config is seeded from the template; an existing config survives; an
# empty template still must not truncate a populated config (the original bug).
gf_add_preserve_config_test(seeds_missing_config)
gf_add_preserve_config_test(preserves_existing_config)
gf_add_preserve_config_test(empty_template_preserves_user_config)
# An explicit reset replaces a populated config with the template (no relink
# needed), works when no config exists yet, and is one-shot: ordinary builds
# afterwards preserve again rather than resetting.
gf_add_preserve_config_test(reset_replaces_populated_config)
gf_add_preserve_config_test(reset_seeds_missing_config)
gf_add_preserve_config_test(reset_then_build_keeps_template)
# The nested data/ copy follows the same rules.
gf_add_preserve_config_test(seeds_nested_data_config)
gf_add_preserve_config_test(preserves_nested_data_config)
gf_add_preserve_config_test(reset_replaces_nested_data_config)
