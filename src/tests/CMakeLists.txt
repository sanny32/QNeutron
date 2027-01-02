add_executable(test_reading test_reading.cpp)
target_link_libraries(test_reading PRIVATE qneutron_core)
add_test(NAME reading COMMAND test_reading)

add_executable(test_mainwindow test_mainwindow.cpp ../app/resources.qrc)
target_link_libraries(test_mainwindow PRIVATE qneutron_ui)
add_test(NAME startup COMMAND test_mainwindow -platform offscreen --offline)
add_test(NAME workspace COMMAND test_mainwindow -platform offscreen)
set_tests_properties(workspace PROPERTIES TIMEOUT 15 LABELS integration)

add_executable(test_trafficdecoder test_trafficdecoder.cpp)
target_link_libraries(test_trafficdecoder PRIVATE qneutron_core)
add_test(NAME trafficdecoder COMMAND test_trafficdecoder)

add_executable(test_commands test_commands.cpp)
target_link_libraries(test_commands PRIVATE qneutron_core)
add_test(NAME commands COMMAND test_commands)
set_tests_properties(commands PROPERTIES TIMEOUT 15 LABELS integration)

add_executable(test_connections test_connections.cpp ../app/resources.qrc)
target_link_libraries(test_connections PRIVATE qneutron_ui)
add_test(NAME connections COMMAND test_connections -platform offscreen)
add_test(NAME shared_connection COMMAND test_connections -platform offscreen --shared)
set_tests_properties(connections shared_connection PROPERTIES TIMEOUT 20 LABELS integration)

add_executable(test_session test_session.cpp ../app/resources.qrc)
target_link_libraries(test_session PRIVATE qneutron_ui)
add_test(NAME session COMMAND test_session -platform offscreen)
set_tests_properties(session PROPERTIES TIMEOUT 15)

add_executable(test_stations test_stations.cpp ../app/resources.qrc)
target_link_libraries(test_stations PRIVATE qneutron_ui)
add_test(NAME stations COMMAND test_stations -platform offscreen)
set_tests_properties(stations PROPERTIES TIMEOUT 15)

add_executable(test_polling test_polling.cpp ../app/resources.qrc)
target_link_libraries(test_polling PRIVATE qneutron_ui)
add_test(NAME polling COMMAND test_polling -platform offscreen)
set_tests_properties(polling PROPERTIES TIMEOUT 20 LABELS integration)

add_executable(test_points test_points.cpp ../app/resources.qrc)
target_link_libraries(test_points PRIVATE qneutron_ui)
add_test(NAME points COMMAND test_points -platform offscreen)
set_tests_properties(points PROPERTIES TIMEOUT 20)

add_executable(test_logs test_logs.cpp ../app/resources.qrc)
target_link_libraries(test_logs PRIVATE qneutron_ui)
add_test(NAME logs COMMAND test_logs -platform offscreen)
set_tests_properties(logs PROPERTIES TIMEOUT 20)
