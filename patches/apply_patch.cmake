# cmake -DPATCH_FILE=<patch> -P apply_patch.cmake, run in the source folder of a dependency.
# Applies the patch with git, and does nothing if it is already applied.
execute_process(
  COMMAND git apply --reverse --check "${PATCH_FILE}"
  RESULT_VARIABLE already_applied
  OUTPUT_QUIET ERROR_QUIET)
if(already_applied EQUAL 0)
  return()
endif()
execute_process(
  COMMAND git apply "${PATCH_FILE}"
  COMMAND_ERROR_IS_FATAL ANY)
