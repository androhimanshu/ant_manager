# The tests, built with checks for memory errors. Run them with tests/run.sh.
find_package(Qt6 REQUIRED COMPONENTS Test)

# The app itself, without its main().
get_target_property(app_sources ant-manager SOURCES)
list(REMOVE_ITEM app_sources src/main.cpp)
list(TRANSFORM app_sources PREPEND ${PROJECT_SOURCE_DIR}/)

add_executable(ant-tests EXCLUDE_FROM_ALL
  main.cpp Fixture.h Fixture.cpp
  VariablesTest.h VariablesTest.cpp
  LoopsTest.h LoopsTest.cpp
  ManagerTest.h ManagerTest.cpp
  NotifierTest.h NotifierTest.cpp
  ScheduleTest.h ScheduleTest.cpp
  WindowTest.h WindowTest.cpp
  ${app_sources}
)
target_include_directories(ant-tests PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_compile_definitions(ant-tests PRIVATE APP_VERSION="test" FAKE_PHONE="${CMAKE_CURRENT_SOURCE_DIR}/fake")
target_compile_options(ant-tests PRIVATE -Wall -Wextra -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined)
target_link_options(ant-tests PRIVATE -fsanitize=address,undefined)
target_link_libraries(ant-tests PRIVATE Qt6::Widgets Qt6::Network Qt6::Test Threads::Threads)
if(AVCODEC_FOUND)
  target_compile_definitions(ant-tests PRIVATE ANT_VIDEO)
  target_link_libraries(ant-tests PRIVATE PkgConfig::AVCODEC)
endif()

foreach(suite variables manager loops schedule notifier window)
  add_test(NAME ${suite} COMMAND ant-tests ${suite})
  set_tests_properties(${suite} PROPERTIES TIMEOUT 300)
endforeach()
