# Imports the install that an environment variable names, afresh, for the game-data tests of one ctest run.
file(REMOVE_RECURSE "${OUT}")
if(DEFINED ENV{${INSTALL_VARIABLE}} AND IS_DIRECTORY "$ENV{${INSTALL_VARIABLE}}")
    execute_process(COMMAND "${DLTOOL}" import "$ENV{${INSTALL_VARIABLE}}" "${OUT}" RESULT_VARIABLE result)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "could not import $ENV{${INSTALL_VARIABLE}}")
    endif()
endif()
