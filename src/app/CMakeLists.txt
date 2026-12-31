add_executable(${PROJECT_NAME} WIN32 MACOSX_BUNDLE main.cpp resources.qrc)
target_link_libraries(${PROJECT_NAME} PRIVATE qneutron_ui)
