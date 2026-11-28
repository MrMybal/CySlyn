# SPDX-License-Identifier: MIT
# Copyright (c) 2026 MrMybal CyberAlien
#
# Resolves the private SDL3 dependency of CySlyn WITHOUT any network access.
# Resolution order (first match wins):
#   1. An existing SDL3::SDL3-static target (parent super-build such as Cyngine, or CyPylor added first).
#   2. CYSLYN_SDL3_SOURCE_DIR (cache variable or environment variable): local SDL3 source tree.
#   3. Vendored copy in <CySlyn>/third_party/sdl3 (if it contains SDL3's CMakeLists.txt).
#   4. Shared Cyngine checkout <CySlyn>/../third_party/SDL3.
#   5. find_package(SDL3 CONFIG COMPONENTS SDL3-static) (system / vcpkg / CMAKE_PREFIX_PATH).
# Result: target SDL3::SDL3-static and CYSLYN_SDL3_ORIGIN / CYSLYN_SDL3_FROM_SOURCE / CYSLYN_SDL3_VERSION.

set(CYSLYN_SDL3_SOURCE_DIR "" CACHE PATH "Local SDL3 source tree (zlib). Empty = auto-detect, never downloads")
option(CYSLYN_SDL3_MINIMAL "When CySlyn builds SDL3 itself, disable subsystems unused by CySlyn/CyPylor (audio, render, gpu, camera)" ON)

function(_cyslyn_is_sdl3_tree dir out)
    if(EXISTS "${dir}/CMakeLists.txt" AND EXISTS "${dir}/include/SDL3/SDL.h")
        set(${out} TRUE PARENT_SCOPE)
    else()
        set(${out} FALSE PARENT_SCOPE)
    endif()
endfunction()

function(_cyslyn_sdl3_version_from_tree dir out)
    file(STRINGS "${dir}/include/SDL3/SDL_version.h" _lines REGEX "^#define SDL_(MAJOR|MINOR|MICRO)_VERSION")
    set(_v "")
    foreach(_part MAJOR MINOR MICRO)
        foreach(_line IN LISTS _lines)
            if(_line MATCHES "SDL_${_part}_VERSION[ \t]+([0-9]+)")
                list(APPEND _v "${CMAKE_MATCH_1}")
            endif()
        endforeach()
    endforeach()
    list(JOIN _v "." _joined)
    set(${out} "${_joined}" PARENT_SCOPE)
endfunction()

macro(_cyslyn_add_sdl3_subdirectory dir origin)
    # Only the static library, installed next to CySlyn so the exported CySlyn::Core can find it again.
    set(SDL_SHARED OFF CACHE BOOL "Build a shared version of SDL3" FORCE)
    set(SDL_STATIC ON CACHE BOOL "Build a static version of SDL3" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "Build the SDL3_test library" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "Build the SDL3 test directory" FORCE)
    set(SDL_EXAMPLES OFF CACHE BOOL "Build the SDL3 examples" FORCE)
    set(SDL_INSTALL ${CYSLYN_INSTALL} CACHE BOOL "Enable installation of SDL3" FORCE)
    set(SDL_INSTALL_DOCS OFF CACHE BOOL "Install SDL3 docs" FORCE)
    set(SDL_INSTALL_CPACK OFF CACHE BOOL "SDL3 CPack" FORCE)
    set(SDL_DISABLE_UNINSTALL ON CACHE BOOL "Disable SDL3 uninstall target" FORCE)
    if(CYSLYN_SDL3_MINIMAL)
        foreach(_sub AUDIO RENDER GPU CAMERA)
            set(SDL_${_sub} OFF CACHE BOOL "SDL3 ${_sub} subsystem (disabled by CYSLYN_SDL3_MINIMAL)" FORCE)
        endforeach()
    endif()
    # Video, events, joystick, gamepad, haptic, sensor, hidapi, power, dialog, vulkan stay ON for CyPylor.
    set(_cyslyn_saved_shared ${BUILD_SHARED_LIBS})
    set(BUILD_SHARED_LIBS OFF)
    add_subdirectory("${dir}" "${CMAKE_BINARY_DIR}/_deps/sdl3-build")
    set(BUILD_SHARED_LIBS ${_cyslyn_saved_shared})
    if(NOT TARGET SDL3::SDL3-static)
        message(FATAL_ERROR "CySlyn: ${dir} did not define SDL3::SDL3-static")
    endif()
    _cyslyn_sdl3_version_from_tree("${dir}" CYSLYN_SDL3_VERSION)
    set(CYSLYN_SDL3_ORIGIN "${origin}")
    set(CYSLYN_SDL3_FROM_SOURCE TRUE)
    set(CYSLYN_SDL3_SOURCE_PATH "${dir}")
endmacro()

macro(cyslyn_resolve_sdl3)
    set(CYSLYN_SDL3_FROM_SOURCE FALSE)
    set(CYSLYN_SDL3_VERSION "")
    if(TARGET SDL3::SDL3-static)
        set(CYSLYN_SDL3_ORIGIN "existing target (super-build)")
    else()
        set(_cyslyn_explicit "${CYSLYN_SDL3_SOURCE_DIR}")
        if(NOT _cyslyn_explicit AND DEFINED ENV{CYSLYN_SDL3_SOURCE_DIR})
            set(_cyslyn_explicit "$ENV{CYSLYN_SDL3_SOURCE_DIR}")
        endif()
        if(_cyslyn_explicit)
            file(TO_CMAKE_PATH "${_cyslyn_explicit}" _cyslyn_explicit)
            _cyslyn_is_sdl3_tree("${_cyslyn_explicit}" _ok)
            if(NOT _ok)
                message(FATAL_ERROR "CySlyn: CYSLYN_SDL3_SOURCE_DIR='${_cyslyn_explicit}' is not an SDL3 source tree "
                                    "(expected CMakeLists.txt and include/SDL3/SDL.h). No download is attempted.")
            endif()
            _cyslyn_add_sdl3_subdirectory("${_cyslyn_explicit}" "CYSLYN_SDL3_SOURCE_DIR")
        else()
            set(_cyslyn_found_tree "")
            foreach(_candidate "${PROJECT_SOURCE_DIR}/third_party/sdl3" "${PROJECT_SOURCE_DIR}/../third_party/SDL3")
                get_filename_component(_candidate "${_candidate}" ABSOLUTE)
                _cyslyn_is_sdl3_tree("${_candidate}" _ok)
                if(_ok AND NOT _cyslyn_found_tree)
                    set(_cyslyn_found_tree "${_candidate}")
                endif()
            endforeach()
            if(_cyslyn_found_tree)
                set(CYSLYN_SDL3_SOURCE_DIR "${_cyslyn_found_tree}" CACHE PATH "Local SDL3 source tree (zlib). Empty = auto-detect, never downloads" FORCE)
                _cyslyn_add_sdl3_subdirectory("${_cyslyn_found_tree}" "auto-detected source tree")
            else()
                find_package(SDL3 CONFIG QUIET COMPONENTS SDL3-static)
                if(TARGET SDL3::SDL3-static)
                    set(CYSLYN_SDL3_ORIGIN "find_package(SDL3) at ${SDL3_DIR}")
                    set(CYSLYN_SDL3_VERSION "${SDL3_VERSION}")
                else()
                    message(FATAL_ERROR
                        "CySlyn: SDL3 not found and CySlyn never downloads dependencies.\n"
                        "Provide one of:\n"
                        "  -DCYSLYN_SDL3_SOURCE_DIR=<path to SDL3 source>\n"
                        "  a vendored copy in third_party/sdl3/\n"
                        "  an installed SDL3 (static) reachable through CMAKE_PREFIX_PATH\n"
                        "or configure with -DCYSLYN_WITH_SDL3=OFF for a Null/Headless-only build.")
                endif()
            endif()
        endif()
    endif()
    message(STATUS "CySlyn: SDL3 ${CYSLYN_SDL3_VERSION} from ${CYSLYN_SDL3_ORIGIN} (private backend, zlib licence)")
endmacro()
