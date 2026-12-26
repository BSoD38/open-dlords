# Draws what tab-separated ARGUMENTS ask dlview for into an image, from the install that an environment variable names.
set(install "$ENV{${INSTALL_VARIABLE}}")
if(install STREQUAL "")
    message("odl: skipped, ${INSTALL_VARIABLE} is not set")
    return()
endif()
file(REMOVE "${OUT}")
string(REPLACE "\t" ";" arguments "${ARGUMENTS}")
execute_process(
    COMMAND "${DLVIEW}" "${install}" ${arguments} --shot "${OUT}"
    RESULT_VARIABLE result ERROR_VARIABLE errors
)
if(errors MATCHES "vulkan: could not start Vulkan|vulkan: no GPU")
    message("odl: skipped, no graphics device")
elseif(NOT result EQUAL 0 OR NOT EXISTS "${OUT}")
    message(FATAL_ERROR "dlview gave ${result}: ${errors}")
endif()
