add_library(qneutron_core STATIC
    data/csvreader.cpp
    data/csvreader.h
    data/point.cpp
    data/point.h
    data/statuskind.h
    data/sessionfile.h
    data/sessionfile.cpp
    formatters/reading.cpp
    formatters/reading.h
    iec60870/controlcommand.h
    iec60870/controlcommand.cpp
    iec60870/connectionsettings.h
    iec60870/connectionsettings.cpp
    iec60870/connectioncontroller.cpp
    iec60870/connectioncontroller.h
    iec60870/trafficdecoder.cpp
    iec60870/trafficdecoder.h
)
target_include_directories(qneutron_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(qneutron_core PUBLIC QIec60870::QtIec101 QIec60870::QtIec104)
