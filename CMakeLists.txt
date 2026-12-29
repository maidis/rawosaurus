cmake_minimum_required(VERSION 3.16)

project(rawosaurus
    VERSION 0.3.0
    DESCRIPTION "Amiga planar RAW image to PNG converter"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Gui Widgets)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Gui Widgets)

# Workaround for QTBUG-137687: modern macOS SDKs removed the legacy AGL framework,
# while older Qt 6 CMake packages may still add AGL to WrapOpenGL::WrapOpenGL.
if(APPLE AND TARGET WrapOpenGL::WrapOpenGL)
    get_target_property(_wrap_gl_libs WrapOpenGL::WrapOpenGL INTERFACE_LINK_LIBRARIES)
    if(_wrap_gl_libs)
        list(FILTER _wrap_gl_libs EXCLUDE REGEX "(^|/)AGL(\\.framework)?$|^-framework AGL$")
        set_target_properties(WrapOpenGL::WrapOpenGL PROPERTIES
            INTERFACE_LINK_LIBRARIES "${_wrap_gl_libs}"
        )
    endif()
endif()

# Core Amiga decoder library (GUI-independent for easy testing and reuse)
add_library(rawosaurus_core STATIC
    src/amigadecoder.h
    src/amigadecoder.cpp
)

target_include_directories(rawosaurus_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(rawosaurus_core
    PUBLIC
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Gui
)

# Main Qt Widgets application
set(APP_SOURCES
    src/main.cpp
    src/mainwindow.h
    src/mainwindow.cpp
    src/mainwindow.ui
    src/documenttabbar.h
    src/documenttabbar.cpp
    src/imagepreviewwidget.h
    src/imagepreviewwidget.cpp
    src/palettewidget.h
    src/palettewidget.cpp
    src/rawdocumenttab.h
    src/rawdocumenttab.cpp
)

if(QT_VERSION_MAJOR GREATER_EQUAL 6)
    qt_add_executable(rawosaurus
        MANUAL_FINALIZATION
        ${APP_SOURCES}
    )
else()
    add_executable(rawosaurus
        ${APP_SOURCES}
    )
endif()

target_link_libraries(rawosaurus
    PRIVATE
        rawosaurus_core
        Qt${QT_VERSION_MAJOR}::Widgets
)

set_target_properties(rawosaurus PROPERTIES
    WIN32_EXECUTABLE ON
    MACOSX_BUNDLE ON
    MACOSX_BUNDLE_GUI_IDENTIFIER "com.maidis.rawosaurus"
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
)

if(QT_VERSION_MAJOR EQUAL 6)
    qt_finalize_executable(rawosaurus)
endif()

include(GNUInstallDirs)
install(TARGETS rawosaurus
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

# Unit tests
include(CTest)
if(BUILD_TESTING)
    find_package(Qt${QT_VERSION_MAJOR} QUIET COMPONENTS Test)
    if(Qt${QT_VERSION_MAJOR}Test_FOUND)
        add_executable(test_amigadecoder
            tests/test_amigadecoder.cpp
        )
        target_link_libraries(test_amigadecoder
            PRIVATE
                rawosaurus_core
                Qt${QT_VERSION_MAJOR}::Test
        )
        add_test(NAME AmigaDecoderTest COMMAND test_amigadecoder)
    else()
        message(STATUS "Qt Test component not found; skipping unit tests.")
    endif()
endif()
