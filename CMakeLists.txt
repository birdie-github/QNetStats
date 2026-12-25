cmake_minimum_required(VERSION 3.19)

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/project.json" PROJECT_JSON)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/project.json"
)

string(JSON APP_NAME GET "${PROJECT_JSON}" "identity" "name")
string(JSON APP_BUNDLE_NAMESPACE GET "${PROJECT_JSON}" "identity" "bundle_namespace")
string(JSON APP_VERSION GET "${PROJECT_JSON}" "release" "version")
string(JSON APP_RELEASE_DATE GET "${PROJECT_JSON}" "release" "date")
string(JSON APP_REPOSITORY GET "${PROJECT_JSON}" "project" "repository")
string(JSON APP_ORIGINAL_PROJECT GET "${PROJECT_JSON}" "project" "original_project")
string(JSON APP_DEVELOPER GET "${PROJECT_JSON}" "project" "developer")
string(JSON APP_EMAIL GET "${PROJECT_JSON}" "project" "email")
string(JSON APP_COPYRIGHT GET "${PROJECT_JSON}" "project" "copyright")
string(JSON APP_RES_ROOT GET "${PROJECT_JSON}" "resources" "root")
string(JSON APP_RES_EMBEDDED GET "${PROJECT_JSON}" "resources" "embedded")
string(JSON APP_RES_EXTERNAL GET "${PROJECT_JSON}" "resources" "external")
string(JSON APP_RES_ICONS GET "${PROJECT_JSON}" "resources" "icons")
string(JSON APP_RES_THEMES GET "${PROJECT_JSON}" "resources" "themes")
string(JSON APP_RES_TRANSLATIONS GET "${PROJECT_JSON}" "resources" "translations")

string(TOLOWER "${APP_NAME}" APP_BINARY)
set(APP_ID "${APP_BUNDLE_NAMESPACE}.${APP_NAME}")

project(${APP_NAME} VERSION ${APP_VERSION} LANGUAGES CXX)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CMAKE_SYSTEM_NAME STREQUAL "Darwin" AND NOT WIN32)
    message(FATAL_ERROR "Building ${APP_NAME} is not supported on ${CMAKE_SYSTEM_NAME}")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS on)
set(USE_QT "AUTO" CACHE STRING "Qt major version: AUTO, 5, or 6")
set_property(CACHE USE_QT PROPERTY STRINGS AUTO 5 6)
option(ENABLE_DONATION_BUTTON "Include the donation button in the About dialog" ON)

if(USE_QT STREQUAL "AUTO")
    find_package(Qt6 6.0 QUIET CONFIG COMPONENTS Core Network Svg Widgets)
    if(Qt6_FOUND)
        set(QT_VERSION_MAJOR 6)
    else()
        find_package(Qt5 5.11 REQUIRED CONFIG COMPONENTS Core Network Svg Widgets)
        set(QT_VERSION_MAJOR 5)
    endif()
elseif(USE_QT STREQUAL "5")
    find_package(Qt5 5.11 REQUIRED CONFIG COMPONENTS Core Network Svg Widgets)
    set(QT_VERSION_MAJOR 5)
elseif(USE_QT STREQUAL "6")
    find_package(Qt6 6.0 REQUIRED CONFIG COMPONENTS Core Network Svg Widgets)
    set(QT_VERSION_MAJOR 6)
else()
    message(FATAL_ERROR "USE_QT must be AUTO, 5, or 6")
endif()

message(STATUS "Building ${APP_NAME} with Qt ${QT_VERSION_MAJOR}")

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/src/projectinfo.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/projectinfo.h"
    @ONLY
)

set(CMAKE_AUTOMOC on)
set(CMAKE_AUTORCC on)

add_executable(${APP_BINARY}
        src/aboutdialog.cpp
        src/aboutdialog.h
        src/icontheme.cpp
        src/icontheme.h
        src/interfacehistory.cpp
        src/interfacehistory.h
        src/textstatistics.cpp
        src/chart.cpp
        src/colorbutton.cpp
        src/colorbutton.h
        src/configure.cpp
        src/qnetstats.cpp
        src/qnetstatsview.cpp
        src/main.cpp
        src/platform/platform.h
        src/preferences.cpp
        src/preferences.h
        src/statistics.cpp
        app.qrc
)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_sources(${APP_BINARY} PRIVATE src/platform/linux.cpp)
elseif(WIN32)
    target_sources(${APP_BINARY} PRIVATE src/platform/win.cpp)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    target_sources(${APP_BINARY} PRIVATE src/platform/macos.cpp)
endif()

if(ENABLE_DONATION_BUTTON)
    target_sources(${APP_BINARY} PRIVATE
        src/donatebutton.cpp
        src/donatebutton.h
    )
    target_compile_definitions(${APP_BINARY} PRIVATE QNETSTATS_ENABLE_DONATION_BUTTON)
endif()

target_include_directories(${APP_BINARY} PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_BINARY_DIR}"
)

target_link_libraries(${APP_BINARY} PRIVATE
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Network
        Qt${QT_VERSION_MAJOR}::Svg
        Qt${QT_VERSION_MAJOR}::Widgets
)

if(WIN32)
    set_target_properties(${APP_BINARY} PROPERTIES WIN32_EXECUTABLE TRUE)
    target_compile_definitions(${APP_BINARY} PRIVATE
        WINVER=0x0A00 _WIN32_WINNT=0x0A00 NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(${APP_BINARY} PRIVATE iphlpapi ws2_32)
    if(MSVC)
        target_compile_options(${APP_BINARY} PRIVATE /utf-8)
    endif()
endif()

if(APPLE)
    set_target_properties(${APP_BINARY} PROPERTIES
        MACOSX_BUNDLE TRUE
        OUTPUT_NAME "${APP_NAME}"
        MACOSX_BUNDLE_GUI_IDENTIFIER "${APP_ID}"
        MACOSX_BUNDLE_BUNDLE_NAME "${APP_NAME}"
        MACOSX_BUNDLE_BUNDLE_VERSION "${APP_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${APP_VERSION}"
        MACOSX_BUNDLE_COPYRIGHT "${APP_COPYRIGHT}"
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/dist/macos/Info.plist.in")
    target_sources(${APP_BINARY} PRIVATE "dist/macos/${APP_NAME}.icns")
    set_source_files_properties("dist/macos/${APP_NAME}.icns" PROPERTIES
        MACOSX_PACKAGE_LOCATION Resources)
endif()

install(TARGETS ${APP_BINARY} RUNTIME DESTINATION bin BUNDLE DESTINATION .)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/dist/app.desktop.in"
        "${CMAKE_CURRENT_BINARY_DIR}/${APP_ID}.desktop"
        @ONLY
    )
    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/dist/app.appdata.xml.in"
        "${CMAKE_CURRENT_BINARY_DIR}/${APP_ID}.appdata.xml"
        @ONLY
    )
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/${APP_ID}.desktop"
            DESTINATION share/applications)
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/${APP_ID}.appdata.xml"
            DESTINATION share/metainfo)
    install(DIRECTORY dist/hicolor
            DESTINATION share/icons)
endif()
