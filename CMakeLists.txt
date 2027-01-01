cmake_minimum_required(VERSION 3.21)
project(AntManager VERSION 2.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets Network)
find_package(Threads REQUIRED)
# For video in the live screen, which is a few pictures a second without it.
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
  pkg_check_modules(AVCODEC QUIET IMPORTED_TARGET libavcodec libavutil)
endif()
if(NOT AVCODEC_FOUND)
  message(WARNING "The live screen will be slow. For video, run: sudo apt install libavcodec-dev")
endif()

add_executable(ant-manager
  src/main.cpp
  src/Device.h src/Device.cpp
  src/Adb.h src/Adb.cpp
  src/Touch.h src/Touch.cpp
  src/DeviceManager.h src/DeviceManager.cpp
  src/Variables.h src/Variables.cpp
  src/Loop.h src/Loop.cpp
  src/LoopRunner.h src/LoopRunner.cpp
  src/ScreenVideo.h src/ScreenVideo.cpp
  src/Schedule.h src/Schedule.cpp
  src/Scheduler.h src/Scheduler.cpp
  src/Notifier.h src/Notifier.cpp
  src/PageWatcher.h src/PageWatcher.cpp
  src/ApiServer.h src/ApiServer.cpp
  src/Sound.h src/Sound.cpp
  src/IpHistory.h src/IpHistory.cpp
  src/RunHistory.h src/RunHistory.cpp
  src/Config.h src/Config.cpp
  src/ui/Theme.h src/ui/Theme.cpp
  src/ui/Widgets.h src/ui/Widgets.cpp
  src/ui/PhoneModule.h src/ui/PhoneModule.cpp
  src/ui/PhoneChooser.h src/ui/PhoneChooser.cpp
  src/ui/NetworkView.h src/ui/NetworkView.cpp
  src/ui/SettingsDialog.h src/ui/SettingsDialog.cpp
  src/ui/LiveScreen.h src/ui/LiveScreen.cpp
  src/ui/ScreensDialog.h src/ui/ScreensDialog.cpp
  src/ui/TouchDialog.h src/ui/TouchDialog.cpp
  src/ui/LoopsDialog.h src/ui/LoopsDialog.cpp
  src/ui/BlockPicker.h src/ui/BlockPicker.cpp
  src/ui/RunLoopDialog.h src/ui/RunLoopDialog.cpp
  src/ui/ScreenPicker.h src/ui/ScreenPicker.cpp
  src/ui/SoundPicker.h src/ui/SoundPicker.cpp
  src/ui/IpHistoryDialog.h src/ui/IpHistoryDialog.cpp
  src/ui/RunHistoryDialog.h src/ui/RunHistoryDialog.cpp
  src/ui/NotifyDialog.h src/ui/NotifyDialog.cpp
  src/ui/ScheduleDialog.h src/ui/ScheduleDialog.cpp
  src/ui/StepDelegate.h src/ui/StepDelegate.cpp
  src/ui/StepList.h src/ui/StepList.cpp
  src/ui/Toast.h src/ui/Toast.cpp
  src/ui/MainWindow.h src/ui/MainWindow.cpp
  resources/resources.qrc
)
target_compile_definitions(ant-manager PRIVATE APP_VERSION="${PROJECT_VERSION}")
target_compile_options(ant-manager PRIVATE -Wall -Wextra)
target_link_libraries(ant-manager PRIVATE Qt6::Widgets Qt6::Network Threads::Threads)
if(AVCODEC_FOUND)
  target_compile_definitions(ant-manager PRIVATE ANT_VIDEO)
  target_link_libraries(ant-manager PRIVATE PkgConfig::AVCODEC)
endif()

install(TARGETS ant-manager RUNTIME DESTINATION bin)

option(ANT_TESTS "Add the tests: see tests/README.md" OFF)
if(ANT_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
