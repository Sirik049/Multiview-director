cmake_minimum_required(VERSION 3.28...3.30)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/common/bootstrap.cmake" NO_POLICY_SCOPE)

project(${_name} VERSION ${_version})

# CMake needs a numeric project version; the Windows resource also exposes
# the public prerelease version and the human-readable product name.
string(JSON MDV_DISPLAY_NAME GET "${buildspec}" displayName)
set(MDV_PUBLIC_VERSION "${PROJECT_VERSION}-beta.1")

option(ENABLE_FRONTEND_API "Use obs-frontend-api for UI functionality" ON)
option(ENABLE_QT "Use Qt functionality" ON)

include(compilerconfig)
include(defaults)
include(helpers)

add_library(${CMAKE_PROJECT_NAME} MODULE)

find_package(libobs REQUIRED)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::libobs)

if(ENABLE_FRONTEND_API)
  find_package(obs-frontend-api REQUIRED)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::obs-frontend-api)
endif()

if(ENABLE_QT)
  find_package(Qt6 COMPONENTS Widgets Core)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE Qt6::Core Qt6::Widgets)
  target_compile_options(
    ${CMAKE_PROJECT_NAME}
    PRIVATE $<$<C_COMPILER_ID:Clang,AppleClang>:-Wno-quoted-include-in-framework-header -Wno-comma>
  )
  set_target_properties(
    ${CMAKE_PROJECT_NAME}
    PROPERTIES AUTOMOC ON AUTOUIC ON AUTORCC ON
  )
endif()

target_sources(${CMAKE_PROJECT_NAME} PRIVATE src/plugin-main.cpp)

# Keep local absolute PDB paths out of the distributed DLL while retaining
# the actual debug database for private crash diagnosis.
if(MSVC)
  target_link_options(${CMAKE_PROJECT_NAME} PRIVATE "/PDBALTPATH:multiview-director.pdb")
endif()

set_target_properties_plugin(${CMAKE_PROJECT_NAME} PROPERTIES OUTPUT_NAME ${_name})

# Control Flow Guard security protection
if(MSVC)
    target_compile_options(${CMAKE_PROJECT_NAME} PRIVATE /guard:cf)
    target_link_options(${CMAKE_PROJECT_NAME} PRIVATE /GUARD:CF)
endif()
