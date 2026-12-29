cmake_minimum_required(VERSION 3.22)

project(beyco
    VERSION 1.2.1
    DESCRIPTION "Real-time OpenGL 3.3 system audio spectrum visualizer for Linux and Windows"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

if(WIN32)
    find_package(Qt6 REQUIRED COMPONENTS
        Core
        Gui
        Widgets
        OpenGL
        Network
    )
else()
    find_package(Qt6 REQUIRED COMPONENTS
        Core
        Gui
        Widgets
        OpenGL
        Network
        DBus
    )
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(PIPEWIRE REQUIRED IMPORTED_TARGET libpipewire-0.3)

    # KissFFT (Ubuntu/Debian libkissfft-dev provides kissfft-float pkg-config or headers)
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
endif()

find_package(OpenGL REQUIRED)

set(BEYCO_COMMON_SOURCES
    src/main.cpp
    src/config/ConfigManager.h
    src/config/ConfigManager.cpp
    src/audio/RingBuffer.h
    src/audio/AudioCapture.h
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
    src/styles/Style3DAndRetro.h
    src/styles/Style3DAndRetro.cpp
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

if(WIN32)
    add_executable(beyco WIN32
        ${BEYCO_COMMON_SOURCES}
        src/audio/AudioCapture_wasapi.cpp
        assets/beyco.rc
        assets/beyco.manifest
    )
else()
    add_executable(beyco
        ${BEYCO_COMMON_SOURCES}
        src/audio/AudioCapture.cpp
    )
endif()

target_include_directories(beyco PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(beyco PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::OpenGL
    Qt6::Network
    OpenGL::GL
)

target_compile_definitions(beyco PRIVATE
    BEYCO_VERSION="${PROJECT_VERSION}"
)

if(WIN32)
    target_link_libraries(beyco PRIVATE
        ole32
        avrt
        mmdevapi
        user32
        dwmapi
        gdi32
    )
    # Built-in radix-2 Cooley-Tukey FFT on Windows (zero external FFT dependency)
    target_compile_definitions(beyco PRIVATE BEYCO_USE_KISSFFT=0 _CRT_SECURE_NO_WARNINGS)
    if(MSVC)
        target_compile_options(beyco PRIVATE /W3 /permissive- /utf-8)
    else()
        target_compile_options(beyco PRIVATE -Wall -Wextra $<$<CONFIG:Release>:-O3>)
    endif()
else()
    target_link_libraries(beyco PRIVATE
        Qt6::DBus
        PkgConfig::PIPEWIRE
    )
    if(KISSFFT_FOUND)
        target_link_libraries(beyco PRIVATE PkgConfig::KISSFFT)
        target_compile_definitions(beyco PRIVATE BEYCO_USE_KISSFFT=1)
    elseif(KISSFFT_INCLUDE_DIR AND KISSFFT_LIBRARY)
        target_include_directories(beyco PRIVATE ${KISSFFT_INCLUDE_DIR})
        target_link_libraries(beyco PRIVATE ${KISSFFT_LIBRARY})
        target_compile_definitions(beyco PRIVATE BEYCO_USE_KISSFFT=1)
    else()
        target_compile_definitions(beyco PRIVATE BEYCO_USE_KISSFFT=0)
    endif()
    target_compile_options(beyco PRIVATE
        -Wall -Wextra -Wpedantic
        $<$<CONFIG:Release>:-O3>
    )
endif()

if(NOT WIN32)
    include(GNUInstallDirs)
    set(CMAKE_INSTALL_DEFAULT_DIRECTORY_PERMISSIONS
        OWNER_READ OWNER_WRITE OWNER_EXECUTE
        GROUP_READ GROUP_EXECUTE
        WORLD_READ WORLD_EXECUTE
    )
    install(TARGETS beyco RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(FILES assets/net.beycan.beyco.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    install(FILES assets/beyco.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
    install(FILES assets/beyco.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps)
    install(FILES LICENSE THIRD_PARTY_LICENSES.md DESTINATION ${CMAKE_INSTALL_DOCDIR})
    install(DIRECTORY gnome-extension/
        DESTINATION ${CMAKE_INSTALL_DATADIR}/beyco/gnome-extension
        USE_SOURCE_PERMISSIONS
    )

    # Debian (.deb) packaging via CPack (`cmake --build build && cpack --config build/CPackConfig.cmake -G DEB`)
    set(CPACK_PACKAGE_NAME "beyco")
    set(CPACK_PACKAGE_VENDOR "Beycan Kahraman")
    set(CPACK_PACKAGE_CONTACT "Beycan Kahraman <https://github.com/beycankahraman/beyco/issues>")
    set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/beycankahraman/beyco")
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Real-time OpenGL 3.3 system audio spectrum visualizer")
    set(CPACK_PACKAGE_DESCRIPTION "Beyco is a lightweight, hardware-accelerated system audio spectrum visualizer built with C++20, Qt 6, OpenGL 3.3 Core, and native PipeWire.\nFeatures 28 GPU-accelerated visualization styles including 3D terrains, rotating 3D bars, neon tunnels, hyperspace lasers, true stereo (L/R), mirror reflections, LED matrices, particle sparks, lightning rings, multi-monitor switching, and optional GNOME Shell live wallpaper mode.")
    set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
    set(CPACK_PACKAGE_VERSION_MAJOR ${PROJECT_VERSION_MAJOR})
    set(CPACK_PACKAGE_VERSION_MINOR ${PROJECT_VERSION_MINOR})
    set(CPACK_PACKAGE_VERSION_PATCH ${PROJECT_VERSION_PATCH})

    set(CPACK_GENERATOR "DEB")
    set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
    set(CPACK_DEBIAN_PACKAGE_MAINTAINER "Beycan Kahraman <https://github.com/beycankahraman/beyco/issues>")
    set(CPACK_DEBIAN_PACKAGE_SECTION "sound")
    set(CPACK_DEBIAN_PACKAGE_PRIORITY "optional")
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
    set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "qt6-wayland, libpipewire-0.3-modules, pipewire")
    set(CPACK_DEBIAN_PACKAGE_HOMEPAGE "https://github.com/beycankahraman/beyco")
    set(CPACK_DEBIAN_COMPRESSION_TYPE "xz")
    set(CPACK_DEBIAN_PACKAGE_CONTROL_STRICT_PERMISSION TRUE)

    include(CPack)
endif()
