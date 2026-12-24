cmake_minimum_required(VERSION 3.28...3.30)

option(SOURCE_LINK_BUILD_PLUGIN "Build the OBS module" ON)
if(SOURCE_LINK_BUILD_PLUGIN)
  include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/common/bootstrap.cmake" NO_POLICY_SCOPE)
  project(${_name} VERSION ${_version})
else()
  project(obs-source-link VERSION 0.3.0 LANGUAGES CXX)
endif()

include(CTest)
add_subdirectory(src/core)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()
if(NOT SOURCE_LINK_BUILD_PLUGIN)
  return()
endif()

option(ENABLE_FRONTEND_API "Use obs-frontend-api for UI functionality" ON)
option(ENABLE_QT "Use Qt functionality" ON)
if(NOT ENABLE_FRONTEND_API OR NOT ENABLE_QT)
  message(FATAL_ERROR "The Source Links dock requires ENABLE_FRONTEND_API and ENABLE_QT.")
endif()

include(compilerconfig)
include(defaults)
include(helpers)

find_package(libobs REQUIRED)
find_package(obs-frontend-api REQUIRED)
find_package(Qt6 REQUIRED COMPONENTS Widgets Core)

add_library(
  ${CMAKE_PROJECT_NAME}
  MODULE
  src/plugin-main.cpp
  src/obs/border-filter.cpp
  src/obs/scene-adapter.cpp
  src/obs/scene-observer.cpp
  src/obs/frontend-controller.cpp
  src/obs/collection-storage.cpp
  src/ui/source-links-dock.cpp
  src/ui/link-editor-dialog.cpp
  src/ui/placement-pad.cpp
)
target_compile_features(${CMAKE_PROJECT_NAME} PRIVATE cxx_std_20)
target_link_libraries(
  ${CMAKE_PROJECT_NAME}
  PRIVATE source-link-core OBS::libobs OBS::obs-frontend-api Qt6::Core Qt6::Widgets
)
set_target_properties_plugin(${CMAKE_PROJECT_NAME} PROPERTIES OUTPUT_NAME ${_name})
if(WIN32)
  install(FILES LICENSE README.md DESTINATION "${CMAKE_PROJECT_NAME}")
  install(DIRECTORY docs/ DESTINATION "${CMAKE_PROJECT_NAME}/docs")
endif()

option(SOURCE_LINK_BUILD_OBS_PROBE "Build the disposable OBS integration probe" OFF)
if(SOURCE_LINK_BUILD_OBS_PROBE)
  add_subdirectory(tests/probe)
endif()
