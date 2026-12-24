cmake_minimum_required(VERSION 3.22)

project(beyco
    VERSION 1.0.0
    DESCRIPTION "Real-time OpenGL system audio spectrum visualizer for Ubuntu"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS
    Core
    Gui
    Widgets
    OpenGL
    Network
    DBus
)

find_package(OpenGL REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(PIPEWIRE REQUIRED IMPORTED_TARGET libpipewire-0.3)

# KissFFT (Ubuntu 26.04 libkissfft-dev provides kissfft-float pkg-config or headers)
pkg_check_modules(KISSFFT QUIET IMPORTED_TARGET kissfft-float)
if(NOT KISSFFT_FOUND)
    find_path(KISSFFT_INCLUDE_DIR
        NAMES kissfft/kiss_fftr.h kiss_fftr.h
        PATHS /usr/include /usr/local/include
    )
    find_library(KISSFFT_LIBRARY
        NAMES kissfft-float kissfft
        PATHS /usr/lib /usr/lib/x86_64-linux-gnu /usr/local/lib
    )
endif()

add_executable(beyco
    src/main.cpp
    src/config/ConfigManager.h
    src/config/ConfigManager.cpp
    src/audio/RingBuffer.h
    src/audio/AudioCapture.h
    src/audio/AudioCapture.cpp
    src/dsp/SpectrumAnalyzer.h
    src/dsp/SpectrumAnalyzer.cpp
    src/render/ShaderProgram.h
    src/render/ShaderProgram.cpp
    src/styles/IVisualizerStyle.h
    src/styles/StyleGL1.h
    src/styles/StyleGL1.cpp
    src/styles/StyleGL2.h
    src/styles/StyleGL2.cpp
    src/styles/StyleGL3.h
    src/styles/StyleGL3.cpp
    src/styles/StyleClassicPorted.h
    src/styles/StyleClassicPorted.cpp
    src/styles/StyleSparks.h
    src/styles/StyleSparks.cpp
    src/styles/StyleMatrixAndStereo.h
    src/styles/StyleMatrixAndStereo.cpp
    src/styles/StyleRadialAndEffects.h
    src/styles/StyleRadialAndEffects.cpp
    src/ui/CanvasWindow.h
    src/ui/CanvasWindow.cpp
    src/ui/ControlPopup.h
    src/ui/ControlPopup.cpp
    src/ui/TrayManager.h
    src/ui/TrayManager.cpp
    src/ui/SingleInstance.h
    src/ui/SingleInstance.cpp
    resources.qrc
)

target_include_directories(beyco PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(beyco PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::OpenGL
    Qt6::Network
    Qt6::DBus
    OpenGL::GL
    PkgConfig::PIPEWIRE
)

target_compile_definitions(beyco PRIVATE
    BEYCO_VERSION="${PROJECT_VERSION}"
)

if(KISSFFT_FOUND)
    target_link_libraries(beyco PRIVATE PkgConfig::KISSFFT)
    target_compile_definitions(beyco PRIVATE BEYCO_USE_KISSFFT=1)
elseif(KISSFFT_INCLUDE_DIR AND KISSFFT_LIBRARY)
    target_include_directories(beyco PRIVATE ${KISSFFT_INCLUDE_DIR})
    target_link_libraries(beyco PRIVATE ${KISSFFT_LIBRARY})
    target_compile_definitions(beyco PRIVATE BEYCO_USE_KISSFFT=1)
else()
    # Built-in radix-2 Cooley-Tukey FFT fallback (zero external FFT dependency if needed)
    target_compile_definitions(beyco PRIVATE BEYCO_USE_KISSFFT=0)
endif()

target_compile_options(beyco PRIVATE
    -Wall -Wextra -Wpedantic
    $<$<CONFIG:Release>:-O3>
)

include(GNUInstallDirs)
install(TARGETS beyco RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES assets/net.beycan.beyco.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES assets/beyco.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES assets/beyco.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps)
