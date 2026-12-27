# How KWin tells about the windows (kwin.cpp). The protocol is kept here so building does not need KDE's
# packages. On its own because what is made from it is not written to the warnings the rest is held to
add_library(caelestia-kwin-protocols STATIC)
qt_generate_wayland_protocol_client_sources(caelestia-kwin-protocols
    PUBLIC_CODE
    FILES "${CMAKE_CURRENT_SOURCE_DIR}/protocols/plasma-window-management.xml"
)
# One of the files made is C, which the project does not use, and CMake leaves it out without a word.
# It is fine as C++ once its header has said that what it defines is for others to use
set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/wayland-plasma-window-management-protocol.c" PROPERTIES
    LANGUAGE CXX
    COMPILE_OPTIONS "-include;${CMAKE_CURRENT_BINARY_DIR}/wayland-plasma-window-management-client-protocol.h"
)
target_link_libraries(caelestia-kwin-protocols PUBLIC Qt::WaylandClient)
target_include_directories(caelestia-kwin-protocols SYSTEM PUBLIC "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_options(caelestia-kwin-protocols PRIVATE -w)
set_target_properties(caelestia-kwin-protocols PROPERTIES POSITION_INDEPENDENT_CODE ON)

qml_module(caelestia-services
    URI Caelestia.Services
    SOURCES
        service.cpp
        serviceref.cpp
        beattracker.cpp
        audiocollector.cpp
        audioprovider.cpp
        cavaprovider.cpp
        tickingservice.cpp
        sensorslib.cpp
        cpu.cpp
        gpu.cpp
        memory.cpp
        diskinfo.cpp
        storage.cpp
        lyriccandidate.cpp
        lyrics.cpp
        sessionmanager.cpp
        networkusage.cpp
        processes.cpp
        hyprdevices.cpp
        hyprextras.cpp
        discordrpc.cpp
        downloads.cpp
        adbdiscovery.cpp
        kdeconnectdaemon.cpp
        recorder.cpp
        kwin.cpp
        kwinshortcuts.cpp
        plasmawindows.cpp
    LIBRARIES
        Qt::Concurrent
        Qt::DBus
        Qt::Network
        Qt::WaylandClient
        PkgConfig::Pipewire
        PkgConfig::Aubio
        PkgConfig::Cava
        Sensors::Sensors
        caelestia::caelestia
        caelestia-util
        caelestia-core
        caelestia-config
        caelestia-kwin-protocols
    DEPENDENCIES
        Caelestia
        Caelestia.Config
)
