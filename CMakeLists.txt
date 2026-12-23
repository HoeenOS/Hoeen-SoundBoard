cmake_minimum_required(VERSION 3.16)
file(STRINGS VERSION HOEEN_VERSION LIMIT_COUNT 1)
project(hoeen-soundboard VERSION ${HOEEN_VERSION} LANGUAGES C CXX)

# The background service of Hoeen Sound Board: the sound engine of Soundux (GPL-3.0) without its
# web view, X11 hotkeys and update check. The window and the shell extension use it over D-Bus.

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(PkgConfig REQUIRED)
pkg_check_modules(GIO REQUIRED IMPORTED_TARGET gio-2.0>=2.72 glib-2.0>=2.72)
# the microphone's noise suppression
pkg_check_modules(RNNOISE REQUIRED IMPORTED_TARGET rnnoise)
find_package(Threads REQUIRED)

file(GLOB SOURCES CONFIGURE_DEPENDS src/*.cpp src/core/*/*.cpp src/ui/*.cpp src/ui/impl/dbus/*.cpp
    src/helper/audio/*.cpp src/helper/audio/miniaudio.c src/helper/misc/*.cpp src/platform/shortcuts.cpp)
if(WIN32)
    enable_language(RC)
    list(APPEND SOURCES src/platform/windows.cpp src/helper/audio/cable/cable.cpp src/noise/noise.c
        ${HOEEN_RESOURCES}/service.rc) # with the icon, made by build-aux/windows/build.sh
elseif(APPLE)
    enable_language(OBJC OBJCXX)
    list(APPEND SOURCES src/platform/macos.mm src/helper/audio/cable/cable.cpp src/noise/noise.c)
else()
    # Headers only: libpipewire is opened at run time, without PipeWire sounds still play on the speakers
    pkg_check_modules(PIPEWIRE REQUIRED libpipewire-0.3>=0.3.26)
    # only the microphone's mute switch (playing opens the library itself: miniaudio)
    pkg_check_modules(PULSE REQUIRED IMPORTED_TARGET libpulse)
    file(GLOB_RECURSE LINUX_SOURCES CONFIGURE_DEPENDS src/helper/audio/linux/*.cpp)
    list(APPEND SOURCES src/platform/linux.cpp ${LINUX_SOURCES})
endif()
add_executable(hoeen-soundboard-service ${SOURCES})

target_include_directories(hoeen-soundboard-service SYSTEM PRIVATE
    lib/json/single_include
    lib/ladspa
    lib/miniaudio
    lib/fancypp/include
    lib/lockpp/lock/include
    ${PIPEWIRE_INCLUDE_DIRS})
target_include_directories(hoeen-soundboard-service PRIVATE src)

target_compile_definitions(hoeen-soundboard-service PRIVATE
    HOEEN_SOUNDBOARD_VERSION="${PROJECT_VERSION}"
    MA_NO_ENCODING MA_NO_GENERATION)
target_compile_options(hoeen-soundboard-service PRIVATE -Wall -Wextra -Wno-unused-parameter)
target_link_libraries(hoeen-soundboard-service PRIVATE PkgConfig::GIO Threads::Threads)

if(WIN32)
    # a program without a console window; the compiler's own libraries inside it
    target_link_options(hoeen-soundboard-service PRIVATE -mwindows -static-libgcc -static-libstdc++
        -Wl,-Bstatic -lwinpthread -Wl,-Bdynamic)
    target_link_libraries(hoeen-soundboard-service PRIVATE PkgConfig::RNNOISE shell32 user32 ole32)
    install(TARGETS hoeen-soundboard-service DESTINATION bin)
elseif(APPLE)
    set_source_files_properties(src/platform/macos.mm PROPERTIES COMPILE_OPTIONS -fobjc-arc)
    set_source_files_properties(src/helper/audio/miniaudio.c PROPERTIES LANGUAGE OBJC)
    target_link_libraries(hoeen-soundboard-service PRIVATE PkgConfig::RNNOISE "-framework Cocoa" "-framework Carbon"
        "-framework CoreAudio" "-framework AudioToolbox")
    # miniaudio links them itself then: opened at run time a signed application may not
    target_compile_definitions(hoeen-soundboard-service PRIVATE MA_NO_RUNTIME_LINKING)
    install(TARGETS hoeen-soundboard-service DESTINATION bin)
else()
    target_compile_definitions(hoeen-soundboard-service PRIVATE
        MA_ENABLE_ONLY_SPECIFIC_BACKENDS MA_ENABLE_PULSEAUDIO MA_ENABLE_ALSA)
    target_link_libraries(hoeen-soundboard-service PRIVATE PkgConfig::PULSE ${CMAKE_DL_LIBS} m)

    # a plugin of its own for PipeWire's filter chain
    add_library(hoeen-noise MODULE src/noise/noise.c)
    set_target_properties(hoeen-noise PROPERTIES PREFIX "")
    target_include_directories(hoeen-noise SYSTEM PRIVATE lib/ladspa)
    target_compile_options(hoeen-noise PRIVATE -O2 -Wall -Wextra)
    target_link_libraries(hoeen-noise PRIVATE PkgConfig::RNNOISE)

    install(TARGETS hoeen-soundboard-service hoeen-noise DESTINATION lib/hoeen-soundboard)
endif()
