# Seed or reset the runtime football.config.
#
# Run as a script from the gameplayfootball POST_BUILD step and from the
# reset-config target and the platform build scripts:
#
#   cmake -DCONFIG_TEMPLATE=<repo>/data/football.config \
#         -DCONFIG_DEST=<target_file_dir>/football.config \
#         [-DCONFIG_REPLACE=ON] \
#         -P CMakeModules/PreserveConfig.cmake
#
# Default (POST_BUILD): write the destination only when it does not exist, so
# relinking never destroys the settings the user saved in-game.
#
# CONFIG_REPLACE=ON (reset): overwrite the destination with the template. The
# copy happens here rather than in the build graph, so an explicit reset yields
# a default config even when the executable is up to date and nothing relinks.

if(NOT DEFINED CONFIG_TEMPLATE OR NOT DEFINED CONFIG_DEST)
  message(FATAL_ERROR "PreserveConfig.cmake needs CONFIG_TEMPLATE and CONFIG_DEST")
endif()

if(EXISTS "${CONFIG_DEST}" AND NOT CONFIG_REPLACE)
  return()
endif()

get_filename_component(_gf_config_dir "${CONFIG_DEST}" DIRECTORY)
file(MAKE_DIRECTORY "${_gf_config_dir}")

execute_process(
  COMMAND "${CMAKE_COMMAND}" -E copy "${CONFIG_TEMPLATE}" "${CONFIG_DEST}"
  RESULT_VARIABLE _gf_config_copy_result
)
if(NOT _gf_config_copy_result EQUAL 0)
  message(FATAL_ERROR "Could not write ${CONFIG_DEST} from ${CONFIG_TEMPLATE}")
endif()
