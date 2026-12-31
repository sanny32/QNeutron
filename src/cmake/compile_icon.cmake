file(MAKE_DIRECTORY "${OUTPUT}")
set(options --app-icon qneutron --compile "${OUTPUT}"
    --output-partial-info-plist "${OUTPUT}/assetcatalog_generated_info.plist"
    --minimum-deployment-target 11.0 --platform macosx --target-device mac
    --include-all-app-icons --enable-on-demand-resources NO --development-region en)
execute_process(COMMAND "${ACTOOL}" "${ICON}" ${options}
    RESULT_VARIABLE result OUTPUT_VARIABLE log ERROR_VARIABLE errors)
if(result EQUAL 0)
    return()
endif()

# Older Xcode versions and restricted build hosts may only support asset catalogs.
message(WARNING "Icon Composer export failed. Using the flat app icon.\n${log}")
set(catalog "${OUTPUT}/Icons.xcassets")
set(appicon "${catalog}/qneutron.appiconset")
file(MAKE_DIRECTORY "${appicon}")
execute_process(COMMAND sips -p 640 640 "${PNG}" --out "${OUTPUT}/padded.png"
    COMMAND_ERROR_IS_FATAL ANY OUTPUT_QUIET)
set(images "")
foreach(size 16 32 128 256 512)
    foreach(scale 1 2)
        math(EXPR pixels "${size} * ${scale}")
        set(filename "icon_${size}@${scale}x.png")
        execute_process(COMMAND sips -z ${pixels} ${pixels} "${OUTPUT}/padded.png" --out "${appicon}/${filename}"
            COMMAND_ERROR_IS_FATAL ANY OUTPUT_QUIET)
        list(APPEND images
            "{\"idiom\":\"mac\",\"size\":\"${size}x${size}\",\"scale\":\"${scale}x\",\"filename\":\"${filename}\"}")
    endforeach()
endforeach()
list(JOIN images "," entries)
file(WRITE "${appicon}/Contents.json" "{\"images\":[${entries}],\"info\":{\"version\":1,\"author\":\"xcode\"}}")
execute_process(COMMAND "${ACTOOL}" "${catalog}" ${options} COMMAND_ERROR_IS_FATAL ANY)
