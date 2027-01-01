add_library(qneutron_ui STATIC
    appcolors.cpp
    appcolors.h
    appicons.cpp
    appicons.h
    apptheme.cpp
    apptheme.h
    style/apppalette.cpp
    style/apppalette.h
    style/appstyle.cpp
    style/appstyle.h
    style/itemdelegate.cpp
    style/itemdelegate.h
    logactions.cpp
    logactions.h
    mainwindow.cpp
    mainwindow.h
    pointtable.cpp
    pointtable.h
    connectionview.cpp
    connectionview.h
    dialogs/dialoglayout.h
    dialogs/decimalvalidator.h
    dialogs/csvfiledialog.h
    dialogs/commanddialog.cpp
    dialogs/commanddialog.h
    dialogs/connectiondialog.cpp
    dialogs/connectiondialog.h
)
target_include_directories(qneutron_ui PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(qneutron_ui PUBLIC qneutron_core Qt6::Widgets PRIVATE Qt6::Svg)
