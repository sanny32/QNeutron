# Sign the final bundle after macdeployqt has adjusted the embedded frameworks.
set(app "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/QNeutron.app")
find_program(CODESIGN_TOOL codesign REQUIRED)
execute_process(COMMAND "${CODESIGN_TOOL}" --force --deep --sign - --timestamp=none "${app}"
                COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${CODESIGN_TOOL}" --verify --deep --strict "${app}"
                COMMAND_ERROR_IS_FATAL ANY)
