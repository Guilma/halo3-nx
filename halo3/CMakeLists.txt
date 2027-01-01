# halo3 - ReXGlue Recompiled Project
#
# REXSDK_DIR is the SDK's folder: sdk/ in this repository.

cmake_minimum_required(VERSION 3.25)
# The version of nx-mod's halo3-nx this fork includes.
set(HALO3_VERSION "1.0.3")
project(halo3 VERSION ${HALO3_VERSION} LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The Xbox 360's vector unit flushes denormals to zero and its scalar unit does not, so the recompiled code changes the
# processor's mode whenever one follows the other, and a Cortex-A57 empties its pipeline each time. With this, denormals
# are kept everywhere: a vector result under 1.2e-38 stays that small instead of zero. For every target, or for none.
option(HALO3_SINGLE_FP_MODE "One floating-point mode for scalar and vector code" ON)
if(HALO3_SINGLE_FP_MODE)
    add_compile_definitions(REX_SINGLE_FP_MODE=1)
endif()

set(REXSDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../sdk" CACHE PATH "ReXGlue SDK")
# The game's particle programs as C++ (tools/particles.sh). Without the file they are interpreted, which is slower.
set(HALO3_PARTICLES "${CMAKE_CURRENT_SOURCE_DIR}/generated/particles.inc")
if(EXISTS "${HALO3_PARTICLES}")
    set(REXGLUE_X360_EXPORT_COMPILADOS "${HALO3_PARTICLES}" CACHE FILEPATH "" FORCE)
else()
    message(WARNING "No ${HALO3_PARTICLES}: particles will be slower. Run tools/particles.sh.")
    set(REXGLUE_X360_EXPORT_COMPILADOS "" CACHE FILEPATH "" FORCE)
endif()
add_subdirectory("${REXSDK_DIR}" rexglue-sdk)
if(NOT REXGLUE_PLATFORM_SWITCH)
    # On a PC the engine would translate the game as part of the build, over what tools/codegen.sh made of it.
    function(rexglue_add_codegen)
    endfunction()
endif()
rexglue_project(halo3 OUTPUT_DIR generated/default)

# Sources
set(HALO3_SOURCES
    src/main.cpp
    src/halo3_settings.cpp
    src/halo3_hooks.cpp
    src/halo3_mixer.cpp
    src/halo3_relojes.cpp  # the console's clocks
    src/halo3_menu.cpp  # the in-game menu: its settings
    src/halo3_menu_vista.cpp  # and how it looks
    src/halo3_link.cpp  # System Link: the datagrams between consoles
    src/halo3_network.cpp  # and the console's network, name and keyboard
    src/halo3_matchmaking.cpp  # the main menu's MATCHMAKING over System Link: what to join
    src/halo3_matchmaking_game.cpp  # and what it asks of the game
    src/halo3_config.cpp  # adds the settings a player's halo3.toml lacks
    src/halo3_first_run.cpp  # halo3.toml and icon.jpg
)

if(REXGLUE_PLATFORM_SWITCH)
    list(APPEND HALO3_SOURCES
        src/halo3_gpu.cpp
        src/halo3_shaders.cpp
        src/halo3_traductor.cpp  # XenosRecomp's GLSL mode, built in (one file: its defines shape its classes)
        src/halo3_shader_library.cpp  # the library file format
        src/halo3_captura.cpp  # PNG captures for testing
    )
else()
    # Without a picture, for tests (tools/pc/README.md)
    list(APPEND HALO3_SOURCES ../tools/pc/halo3_pc.cpp ../tools/pc/halo3_profile.cpp "${REXSDK_DIR}/src/x360/deko/settings.cpp")
    add_library(rexhid-commands SHARED ../tools/pc/halo3_pad.cpp)
    target_link_libraries(rexhid-commands PRIVATE rex::sdk)
    rexglue_apply_target_settings(rexhid-commands)
    rexglue_link_host_allocator(rexhid-commands)
endif()

option(HALO3_CHECK "On a PC: compare the replaced sound and unpacking functions with the game's" OFF)
# A replaced function of one of the game's sound libraries is part of that library.
if(TARGET halo3_Q10)
    if(HALO3_CHECK AND NOT REXGLUE_PLATFORM_SWITCH)
        target_sources(halo3_Q10 PRIVATE ../tools/pc/halo3_sound_check.cpp)
    else()
        target_sources(halo3_Q10 PRIVATE src/halo3_equalizer.cpp)
    endif()
endif()

if(HALO3_CHECK AND NOT REXGLUE_PLATFORM_SWITCH)
    list(APPEND HALO3_SOURCES ../tools/pc/halo3_unpack_check.cpp)
else()
    list(APPEND HALO3_SOURCES src/halo3_unpack.cpp)  # the map files' data
endif()

if(WIN32)
    add_executable(halo3 WIN32 ${HALO3_SOURCES})
else()
    add_executable(halo3 ${HALO3_SOURCES})
endif()

if(REXGLUE_PLATFORM_SWITCH)
    rexglue_setup_target(halo3)
else()
    rexglue_setup_target(halo3 EXCLUDE rexgpu-xenos-vulkan)  # its picture needs more of the computer
endif()
if(WIN32)
    target_link_libraries(halo3 PRIVATE ws2_32)  # src/halo3_link.cpp
endif()
if(TARGET rexhid-commands)
    target_link_libraries(halo3 PRIVATE rexhid-commands)
    target_link_options(halo3 PRIVATE -Wl,--wrap=sub_82088FA0)
endif()

# The run-time translator's prelude (src/halo3_traductor.cpp): shaders/XenosRecomp/shader_common.glsl as a string,
# rewritten only when the file changes.
set(HALO3_PRELUDIO "${CMAKE_CURRENT_SOURCE_DIR}/../shaders/XenosRecomp/shader_common.glsl")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${HALO3_PRELUDIO}")
file(READ "${HALO3_PRELUDIO}" HALO3_PRELUDIO_GLSL)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generado/halo3_preludio_glsl.h"
     CONTENT "// Generated from shaders/XenosRecomp/shader_common.glsl by halo3/CMakeLists.txt.\n#pragma once\ninline constexpr char kPreludioGlsl[] = R\"preludio(@HALO3_PRELUDIO_GLSL@)preludio\";\n"
     @ONLY)
# The settings file a first start writes, and a release carries: halo3.toml as a string (src/halo3_first_run.cpp).
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/halo3.toml")
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/halo3.toml" HALO3_TOML)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generado/halo3_toml.h"
     CONTENT "// Generated from halo3.toml by halo3/CMakeLists.txt.\n#pragma once\ninline constexpr char kHalo3Toml[] = R\"toml(@HALO3_TOML@)toml\";\n"
     @ONLY)
target_include_directories(halo3 PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generado")

# The driver derives from the SDK's Xenos driver base, and the icon uses its PNG decoder: headers in sdk/src.
target_include_directories(halo3 PRIVATE "${REXSDK_DIR}/src")

# Nintendo Switch: halo3.nro next to the ELF. On the SD card it goes in sdmc:/halo3-nx/ as halo3-nx.nro, beside
# the extracted disc (default.xex and its folders); src/halo3_app.h finds the game there.
# src/halo3_gpu.cpp stands in for the GPU and draws with the SDK's deko3d renderer.
if(REXGLUE_PLATFORM_SWITCH)
    # Link-time optimization of the recompiled game and this port (not the SDK libraries): with the direct calls of
    # tools/llamadas_directas.py the compiler can inline game functions across files. -flto=2: more jobs need more
    # memory than a phone or a small PC has.
    option(HALO3_LTO "Link-time optimization of the game's code" OFF)
    if(HALO3_LTO)
        foreach(_target halo3_recompiled halo3)
            if(TARGET ${_target})
                target_compile_options(${_target} PRIVATE -flto -fno-fat-lto-objects)
            endif()
        endforeach()
        target_link_options(halo3 PRIVATE -flto=2 -flto-partition=balanced)
    endif()
    # How often each path of the translated code ran in play (tools/pc/profile_build.py): the compiler then lays out and
    # inlines for what runs, and puts the rest aside. The counters hold the shape of the game's code: never publish them.
    set(HALO3_PROFILE "" CACHE PATH "Folder of .gcda counters recorded from the same translated code")
    if(HALO3_PROFILE)
        foreach(_target halo3_recompiled halo3_L360 halo3_Q10 halo3_WaveShell-Xbox halo3_WavesLibDLL)
            if(TARGET ${_target})
                # -fno-profile-values: recorded without values. -fprofile-correction: the threads' counts do not add up
                # exactly. -fprofile-partial-training: what was not played is compiled as usual, not for size. A function
                # whose shape is not the same on the PC that recorded it is compiled as usual too.
                target_compile_options(${_target} PRIVATE "-fprofile-use=${HALO3_PROFILE}"
                    "-fprofile-prefix-path=${CMAKE_BINARY_DIR}" -fno-profile-values -fprofile-correction
                    -fprofile-partial-training -Wno-missing-profile -Wno-coverage-mismatch)
            endif()
        endforeach()
    endif()
    # Plain guest memory accesses instead of volatile ones, with a compiler barrier per loop turn. Needs the step
    # tools/guest_memory.py on the generated code (tools/codegen.sh runs it).
    option(HALO3_PLAIN_MEMORY "Recompiled code accesses guest memory without volatile" OFF)
    if(HALO3_PLAIN_MEMORY)
        file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/generated/default/halo3_pch.h" _plain REGEX "REX_PLAIN_MEMORY")
        if(NOT _plain)
            message(FATAL_ERROR "HALO3_PLAIN_MEMORY: run tools/guest_memory.py --gen halo3/generated/default first")
        endif()
        target_compile_definitions(halo3_recompiled PRIVATE REX_PLAIN_MEMORY=1)
    endif()
    # Homebrew menu icon: the game's own title image as a 256x256 JPEG, made from your disc (assets/ is ignored; the
    # program also writes it as icon.jpg at its first run, for a forwarder):
    #   rexglue init --project-name x --xex-path X --project-root <tmp> achievements X assets   (writes assets/icons/title.png)
    # then scale icons/title.png to assets/icon.jpg. Without it the NRO gets libnx's default icon.
    set(HALO3_ICON "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon.jpg")
    set(HALO3_ICON_ARG)
    if(EXISTS "${HALO3_ICON}")
        set(HALO3_ICON_ARG ICON "${HALO3_ICON}")
    endif()
    target_link_libraries(halo3 PRIVATE jpeg)  # icon.jpg (switch-libjpeg-turbo)
    rexglue_switch_add_nro(halo3
        NAME "Halo 3"
        AUTHOR "nx-mod"
        VERSION "${HALO3_VERSION}"
        ${HALO3_ICON_ARG})
endif()
