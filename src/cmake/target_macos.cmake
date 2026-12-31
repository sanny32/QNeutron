function(qneutron_configure_target_macos target)
    find_program(ACTOOL_EXECUTABLE actool REQUIRED)
    set(icon "${CMAKE_CURRENT_SOURCE_DIR}/res/macos/qneutron.icon")
    set(output "${CMAKE_CURRENT_BINARY_DIR}/AppIcon")
    set(resources "${output}/Assets.car" "${output}/qneutron.icns")
    set(script "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/compile_icon.cmake")
    add_custom_command(OUTPUT ${resources}
        COMMAND "${CMAKE_COMMAND}" "-DACTOOL=${ACTOOL_EXECUTABLE}" "-DICON=${icon}"
            "-DPNG=${CMAKE_CURRENT_SOURCE_DIR}/res/QNeutron.png" "-DOUTPUT=${output}" -P "${script}"
        DEPENDS "${script}" "${icon}/icon.json" "${icon}/Assets/qneutron-mac.png"
                "${icon}/Assets/gradient.png" res/QNeutron.png
        COMMENT "Compiling macOS Icon Composer app icon"
        VERBATIM)
    set_source_files_properties(${resources} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    target_sources(${target} PRIVATE ${resources})
    set_target_properties(${target} PROPERTIES
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/qneutron.plist.in")
endfunction()
