# Drives one PreserveConfig.cmake case and asserts on the outcome.
# Invoked by tests/config_preservation/CMakeLists.txt via add_test.

if(NOT DEFINED CASE)
  message(FATAL_ERROR "CASE not set")
endif()

# Each case runs in its own scratch directory (registered in CMakeLists.txt) so
# parallel ctest runs cannot collide. The scratch lives *inside* the working
# directory rather than being the working directory: wiping the working
# directory out from under the nested `cmake -P` leaves it unable to establish a
# cwd.
if(NOT DEFINED ENV{GF_PRESERVE_CASE_DIR})
  message(FATAL_ERROR "GF_PRESERVE_CASE_DIR not set")
endif()
set(dir "$ENV{GF_PRESERVE_CASE_DIR}/scratch")
file(REMOVE_RECURSE "${dir}")
file(MAKE_DIRECTORY "${dir}")

set(config "${dir}/football.config")
set(nested "${dir}/data/football.config")

# A user config that differs from the (empty) repo template.
set(user_config "\"locale_language\" \"de\"\n\"context_x\" \"1920\"\n")

macro(seed file text)
  file(WRITE "${file}" "${text}")
endmacro()

macro(expect_file file)
  if(NOT EXISTS "${file}")
    message(FATAL_ERROR "${CASE}: expected ${file} to exist")
  endif()
endmacro()

macro(expect_absent file)
  if(EXISTS "${file}")
    message(FATAL_ERROR "${CASE}: expected ${file} to be absent")
  endif()
endmacro()

macro(expect_content file text)
  expect_file("${file}")
  file(READ "${file}" actual)
  if(NOT actual STREQUAL "${text}")
    message(FATAL_ERROR "${CASE}: ${file} holds \"${actual}\", expected \"${text}\"")
  endif()
endmacro()

macro(run_helper dest)
  cmake_parse_arguments(RUN "" "REPLACE" "" ${ARGN})
  set(run_args
    -DCONFIG_TEMPLATE=${TEMPLATE}
    -DCONFIG_DEST=${dest})
  if(RUN_REPLACE)
    list(APPEND run_args -DCONFIG_REPLACE=ON)
  endif()
  execute_process(
    COMMAND "${CMAKE_COMMAND}" ${run_args} -P ${HELPER}
    RESULT_VARIABLE result)
  if(NOT result EQUAL 0)
    message(FATAL_ERROR "${CASE}: helper failed with ${result}")
  endif()
endmacro()

macro(expect_matches_template file)
  expect_file("${file}")
  file(READ "${file}" actual)
  file(READ "${TEMPLATE}" wanted)
  if(NOT actual STREQUAL wanted)
    message(FATAL_ERROR "${CASE}: ${file} holds \"${actual}\", expected the template \"${wanted}\"")
  endif()
endmacro()

if(CASE STREQUAL "seeds_missing_config")
  run_helper("${config}")
  expect_matches_template("${config}")

elseif(CASE STREQUAL "preserves_existing_config")
  seed("${config}" "${user_config}")
  run_helper("${config}")
  run_helper("${config}")  # repeated builds/relinks must not touch it
  expect_content("${config}" "${user_config}")

elseif(CASE STREQUAL "empty_template_preserves_user_config")
  # The tracked template is 0 bytes; the old copy_if_different truncated a
  # populated config to match it.
  expect_content("${TEMPLATE}" "")
  seed("${config}" "${user_config}")
  run_helper("${config}")
  expect_content("${config}" "${user_config}")

elseif(CASE STREQUAL "reset_replaces_populated_config")
  # An explicit reset overwrites a populated config with the template. It must
  # not depend on a relink: the copy is the reset. Compare against the template
  # (0 bytes today) rather than "non-empty", since the factory template is empty.
  expect_content("${TEMPLATE}" "")
  seed("${config}" "${user_config}")
  run_helper("${config}" REPLACE ON)
  expect_matches_template("${config}")

elseif(CASE STREQUAL "reset_then_build_keeps_template")
  # A reset is one-shot: it writes the template once, and ordinary builds after
  # it preserve again rather than resetting on every build.
  seed("${config}" "${user_config}")
  run_helper("${config}" REPLACE ON)
  expect_matches_template("${config}")
  seed("${config}" "${user_config}")  # the user customises it again
  run_helper("${config}")             # ordinary build: no CONFIG_REPLACE
  expect_content("${config}" "${user_config}")

elseif(CASE STREQUAL "reset_seeds_missing_config")
  # Reset also works when there was no config at all yet.
  expect_absent("${config}")
  run_helper("${config}" REPLACE ON)
  expect_matches_template("${config}")

elseif(CASE STREQUAL "seeds_nested_data_config")
  run_helper("${nested}")
  expect_matches_template("${nested}")

elseif(CASE STREQUAL "preserves_nested_data_config")
  seed("${nested}" "${user_config}")
  run_helper("${nested}")
  expect_content("${nested}" "${user_config}")

elseif(CASE STREQUAL "reset_replaces_nested_data_config")
  seed("${nested}" "${user_config}")
  run_helper("${nested}" REPLACE ON)
  expect_matches_template("${nested}")

else()
  message(FATAL_ERROR "unknown CASE: ${CASE}")
endif()
