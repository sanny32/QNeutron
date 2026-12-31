option(QNEUTRON_USE_SYSTEM_QIEC60870 "Use an installed QIec60870 package" OFF)
if(QNEUTRON_USE_SYSTEM_QIEC60870)
    find_package(QIec60870 CONFIG REQUIRED COMPONENTS QtIec101 QtIec104)
    return()
endif()

include(FetchContent)

set(QNEUTRON_QIEC60870_TAG "main"
    CACHE STRING "QIec60870 Git branch, tag or commit to fetch")

set(QIEC60870_BUILD_101 ON)
set(QIEC60870_BUILD_104 ON)
set(QIEC60870_BUILD_EXAMPLES OFF)
set(QIEC60870_INSTALL OFF)

FetchContent_Declare(QIec60870
    GIT_REPOSITORY "https://github.com/sanny32/QIec60870.git"
    GIT_TAG        "${QNEUTRON_QIEC60870_TAG}"
)
FetchContent_MakeAvailable(QIec60870)
