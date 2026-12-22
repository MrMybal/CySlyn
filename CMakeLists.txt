cmake_minimum_required(VERSION 3.24)

project(CySlyn
    VERSION 0.1.1
    DESCRIPTION "Standalone C++20 windowing, displays/HDR, OS lifecycle and GPU surface layer of Cyngine"
    LANGUAGES C CXX
)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

option(CYSLYN_BUILD_TESTS "Build CySlyn contract and regression tests" OFF)
option(CYSLYN_BUILD_EXAMPLES "Build CySlyn example programs" OFF)
option(CYSLYN_SANITIZE_ADDRESS "Enable AddressSanitizer (and UBSan where supported)" OFF)
option(CYSLYN_WITH_SDL3 "Build the private SDL3 platform backend (OFF = Null/Headless only)" ON)
option(CYSLYN_BUILD_VULKAN_SURFACE "Build the opt-in CySlyn::VulkanSurface target" ON)
option(CYSLYN_WARNINGS_AS_ERRORS "Treat CySlyn warnings as errors" OFF)
option(CYSLYN_INSTALL "Generate CySlyn install rules" ${PROJECT_IS_TOP_LEVEL})
option(CYSLYN_INSTALL_DOCUMENTATION "Install the generated offline manual when available" ON)
option(CYSLYN_TRACE "Instrument CySlyn with the application's common CyInsightLib runtime" OFF)
set(CYSLYN_VULKAN_HEADERS_DIR "" CACHE PATH "Vulkan-Headers include dir for tests/examples only (auto-detected, optional)")

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/CyInsightProvider.cmake")
if(CYSLYN_TRACE)
    cyslyn_resolve_cyinsightlib()
endif()

function(cyslyn_apply_compiler_flags TARGET_NAME)
    target_compile_features(${TARGET_NAME} PUBLIC cxx_std_20)
    set_target_properties(${TARGET_NAME} PROPERTIES
        CXX_STANDARD 20
        CXX_STANDARD_REQUIRED ON
        CXX_EXTENSIONS OFF
        POSITION_INDEPENDENT_CODE ON
    )
    if(MSVC)
        target_compile_options(${TARGET_NAME} PRIVATE /W4 /permissive- /Zc:__cplusplus /utf-8)
        if(CYSLYN_WARNINGS_AS_ERRORS)
            target_compile_options(${TARGET_NAME} PRIVATE /WX)
        endif()
        if(CYSLYN_SANITIZE_ADDRESS)
            target_compile_options(${TARGET_NAME} PUBLIC /fsanitize=address)
        endif()
    else()
        target_compile_options(${TARGET_NAME} PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow)
        if(CYSLYN_WARNINGS_AS_ERRORS)
            target_compile_options(${TARGET_NAME} PRIVATE -Werror)
        endif()
        if(CYSLYN_SANITIZE_ADDRESS)
            target_compile_options(${TARGET_NAME} PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
            target_link_options(${TARGET_NAME} PUBLIC -fsanitize=address,undefined)
        endif()
    endif()
endfunction()

# ---------------------------------------------------------------------------
# Private SDL3 backend dependency (never downloaded)
# ---------------------------------------------------------------------------
set(CYSLYN_HAS_SDL3 FALSE)
if(CYSLYN_WITH_SDL3)
    include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/Sdl3Provider.cmake")
    cyslyn_resolve_sdl3()
    set(CYSLYN_HAS_SDL3 TRUE)
else()
    message(STATUS "CySlyn: SDL3 backend disabled (CYSLYN_WITH_SDL3=OFF): Null/Headless backend only")
endif()

# ---------------------------------------------------------------------------
# CySlyn::Core
# ---------------------------------------------------------------------------
add_library(cyslyn_core STATIC
    src/core/Core.cpp
    src/core/EventQueue.cpp
    src/core/WindowSystem.cpp
    src/platform/null/NullBackend.cpp
)
add_library(CySlyn::Core ALIAS cyslyn_core)
set_target_properties(cyslyn_core PROPERTIES EXPORT_NAME Core OUTPUT_NAME cyslyn_core)
cyslyn_apply_compiler_flags(cyslyn_core)
cyslyn_instrument(cyslyn_core)
target_include_directories(cyslyn_core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
target_compile_definitions(cyslyn_core PRIVATE CYSLYN_HAS_SDL3=$<BOOL:${CYSLYN_HAS_SDL3}>)

if(CYSLYN_HAS_SDL3)
    target_sources(cyslyn_core PRIVATE
        src/platform/sdl3/Sdl3Backend.cpp
        src/platform/sdl3/Sdl3Events.cpp
        src/platform/sdl3/Sdl3Hdr.cpp
    )
    # PRIVATE: SDL3 headers never reach consumers; static linking only needs the archive ($<LINK_ONLY:...>).
    target_link_libraries(cyslyn_core PRIVATE SDL3::SDL3-static)
    if(WIN32)
        # DXGI 1.6 output descriptions provide panel peak/min luminance (nits) for HdrCapabilities.
        target_link_libraries(cyslyn_core PRIVATE dxgi)
    endif()
endif()

set(CYSLYN_EXPORT_TARGETS cyslyn_core)

# ---------------------------------------------------------------------------
# CySlyn::VulkanSurface (opt-in, no Vulkan headers required to build or consume)
# ---------------------------------------------------------------------------
if(CYSLYN_BUILD_VULKAN_SURFACE)
    add_library(cyslyn_vulkan_surface STATIC src/gpu/VulkanSurface.cpp)
    add_library(CySlyn::VulkanSurface ALIAS cyslyn_vulkan_surface)
    set_target_properties(cyslyn_vulkan_surface PROPERTIES EXPORT_NAME VulkanSurface OUTPUT_NAME cyslyn_vulkan_surface)
    cyslyn_apply_compiler_flags(cyslyn_vulkan_surface)
    cyslyn_instrument(cyslyn_vulkan_surface)
    target_link_libraries(cyslyn_vulkan_surface PUBLIC cyslyn_core)
    list(APPEND CYSLYN_EXPORT_TARGETS cyslyn_vulkan_surface)
endif()

# ---------------------------------------------------------------------------
# CySlyn::CySlyn (main target = Core)
# ---------------------------------------------------------------------------
add_library(cyslyn INTERFACE)
add_library(CySlyn::CySlyn ALIAS cyslyn)
set_target_properties(cyslyn PROPERTIES EXPORT_NAME CySlyn)
target_link_libraries(cyslyn INTERFACE cyslyn_core)
list(APPEND CYSLYN_EXPORT_TARGETS cyslyn)

# ---------------------------------------------------------------------------
# Optional Vulkan-Headers (tests/examples only; the library itself never includes vulkan.h)
# ---------------------------------------------------------------------------
set(CYSLYN_VULKAN_INCLUDE "")
if(CYSLYN_BUILD_TESTS OR CYSLYN_BUILD_EXAMPLES)
    if(CYSLYN_VULKAN_HEADERS_DIR AND EXISTS "${CYSLYN_VULKAN_HEADERS_DIR}/vulkan/vulkan.h")
        set(CYSLYN_VULKAN_INCLUDE "${CYSLYN_VULKAN_HEADERS_DIR}")
    else()
        foreach(_vk_candidate
                "$ENV{VULKAN_SDK}/Include" "$ENV{VULKAN_SDK}/include"
                "${PROJECT_SOURCE_DIR}/../Cyveyl/third_party/vulkan-headers/include"
                "${PROJECT_SOURCE_DIR}/../CyFold/third_party/vulkan-headers/include")
            if(NOT CYSLYN_VULKAN_INCLUDE AND EXISTS "${_vk_candidate}/vulkan/vulkan.h")
                get_filename_component(CYSLYN_VULKAN_INCLUDE "${_vk_candidate}" ABSOLUTE)
            endif()
        endforeach()
    endif()
    if(CYSLYN_VULKAN_INCLUDE)
        message(STATUS "CySlyn: Vulkan-Headers for tests/examples: ${CYSLYN_VULKAN_INCLUDE}")
    else()
        message(STATUS "CySlyn: no Vulkan-Headers found; Vulkan instance/surface tests and example are skipped")
    endif()
endif()

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
if(CYSLYN_BUILD_TESTS)
    enable_testing()

    add_executable(cyslyn_trace_disabled_tests tests/TraceDisabledRegression.cpp)
    cyslyn_apply_compiler_flags(cyslyn_trace_disabled_tests)
    target_compile_definitions(cyslyn_trace_disabled_tests PRIVATE CYSLYN_TRACE_ENABLED=0)
    add_test(NAME cyslyn_traceDisabled COMMAND cyslyn_trace_disabled_tests)

    if(CYSLYN_TRACE)
        add_executable(cyslyn_cyinsight_tests tests/CyInsightRegression.cpp)
        cyslyn_apply_compiler_flags(cyslyn_cyinsight_tests)
        target_link_libraries(cyslyn_cyinsight_tests PRIVATE CySlyn::CySlyn
            CyInsightLib::CyInsightLib CyInsightLib::Trace)
        if(CYSLYN_BUILD_VULKAN_SURFACE)
            target_link_libraries(cyslyn_cyinsight_tests PRIVATE CySlyn::VulkanSurface)
        endif()
        target_compile_definitions(cyslyn_cyinsight_tests PRIVATE
            CYSLYN_TEST_VULKAN_SURFACE=$<BOOL:${CYSLYN_BUILD_VULKAN_SURFACE}>)
        cyslyn_deploy_trace_runtime(cyslyn_cyinsight_tests)
        add_test(NAME cyslyn_cyinsightNull COMMAND cyslyn_cyinsight_tests null
            "${CMAKE_CURRENT_BINARY_DIR}/cyslyn-null-$<CONFIG>.cytrace")
        if(CYSLYN_HAS_SDL3)
            add_test(NAME cyslyn_cyinsightSdl3 COMMAND cyslyn_cyinsight_tests sdl3
                "${CMAKE_CURRENT_BINARY_DIR}/cyslyn-sdl3-$<CONFIG>.cytrace")
            set_tests_properties(cyslyn_cyinsightSdl3 PROPERTIES RUN_SERIAL TRUE)
        endif()
    endif()

    # Every public header must compile alone, without SDL3/OS/Vulkan include paths (zero-leak contract).
    file(GLOB_RECURSE _cyslyn_public_headers RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}/include" CONFIGURE_DEPENDS
         "${CMAKE_CURRENT_SOURCE_DIR}/include/cyslyn/*.h")
    set(_cyslyn_header_tus)
    foreach(_header IN LISTS _cyslyn_public_headers)
        string(MAKE_C_IDENTIFIER "${_header}" _id)
        set(_tu "${CMAKE_CURRENT_BINARY_DIR}/header_checks/${_id}.cpp")
        file(CONFIGURE OUTPUT "${_tu}" CONTENT
"#include <${_header}>
#include <${_header}> // include guard check
#if defined(SDL_h_) || defined(SDL_stdinc_h_) || defined(SDL_video_h_)
#error \"${_header} leaks SDL3\"
#endif
#if defined(_WINDOWS_) || defined(_WINDEF_) || defined(VULKAN_H_) || defined(VULKAN_CORE_H_) || defined(_X11_XLIB_H_) || defined(__OBJC__)
#error \"${_header} leaks an OS or Vulkan header\"
#endif
int cyslyn_header_check_${_id}() { return 0; }
")
        list(APPEND _cyslyn_header_tus "${_tu}")
    endforeach()
    add_library(cyslyn_header_checks OBJECT ${_cyslyn_header_tus})
    cyslyn_apply_compiler_flags(cyslyn_header_checks)
    # Only the public include directory: no SDL3, no Vulkan, no OS SDK paths beyond the compiler defaults.
    target_include_directories(cyslyn_header_checks PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")

    add_executable(cyslyn_tests
        tests/Main.cpp
        tests/Contracts.cpp
        tests/NullBackendRegression.cpp
    )
    cyslyn_apply_compiler_flags(cyslyn_tests)
    if(MSVC)
        target_compile_options(cyslyn_tests PRIVATE /wd4127) # CHECK() on compile-time constants is intended
        target_compile_definitions(cyslyn_tests PRIVATE _CRT_SECURE_NO_WARNINGS) # std::getenv in test drivers
    endif()
    target_link_libraries(cyslyn_tests PRIVATE CySlyn::CySlyn)
    cyslyn_deploy_trace_runtime(cyslyn_tests)
    if(CYSLYN_BUILD_VULKAN_SURFACE)
        target_link_libraries(cyslyn_tests PRIVATE CySlyn::VulkanSurface)
        target_compile_definitions(cyslyn_tests PRIVATE CYSLYN_TEST_VULKAN_SURFACE=1)
    endif()
    target_compile_definitions(cyslyn_tests PRIVATE
        CYSLYN_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
        CYSLYN_TEST_SDL3=$<BOOL:${CYSLYN_HAS_SDL3}>
    )
    set(_cyslyn_suites contracts nullBackend)
    if(CYSLYN_HAS_SDL3)
        # The parity/smoke tests talk to SDL3 directly to cross-check CySlyn (test-only dependency).
        target_sources(cyslyn_tests PRIVATE
            tests/ScancodeParityRegression.cpp
            tests/Sdl3SmokeRegression.cpp
            tests/Sdl3EventsRegression.cpp
        )
        target_link_libraries(cyslyn_tests PRIVATE SDL3::SDL3-static)
        list(APPEND _cyslyn_suites scancodeParity sdl3Smoke sdl3Events)
        if(CYSLYN_BUILD_VULKAN_SURFACE)
            target_sources(cyslyn_tests PRIVATE tests/VulkanSurfaceRegression.cpp)
            list(APPEND _cyslyn_suites vulkanSurface)
            if(CYSLYN_VULKAN_INCLUDE)
                target_include_directories(cyslyn_tests PRIVATE "${CYSLYN_VULKAN_INCLUDE}")
                target_compile_definitions(cyslyn_tests PRIVATE CYSLYN_TEST_HAVE_VULKAN_HEADERS=1)
            endif()
        endif()
    endif()
    foreach(_suite IN LISTS _cyslyn_suites)
        add_test(NAME cyslyn_${_suite} COMMAND cyslyn_tests ${_suite})
        if(CYSLYN_SANITIZE_ADDRESS AND NOT MSVC)
            # Third-party (libX11 via SDL) caches only; see tests/lsan.supp.
            set_tests_properties(cyslyn_${_suite} PROPERTIES ENVIRONMENT
                "LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/tests/lsan.supp:print_suppressions=0;UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1")
        endif()
    endforeach()
    if(CYSLYN_HAS_SDL3)
        # CI-safe: the SDL3 smoke suite runs on SDL's offscreen/dummy driver unless CYSLYN_TEST_VIDEO_DRIVER is set.
        # SDL3 owns process-global state (event queue, hints): never run SDL suites concurrently.
        set_tests_properties(cyslyn_scancodeParity cyslyn_sdl3Smoke cyslyn_sdl3Events PROPERTIES RUN_SERIAL TRUE)
        if(CYSLYN_BUILD_VULKAN_SURFACE)
            set_tests_properties(cyslyn_vulkanSurface PROPERTIES RUN_SERIAL TRUE)
            if(CYSLYN_SANITIZE_ADDRESS AND NOT MSVC)
                # The Vulkan ICD is dlopen()ed/dlclose()d by the loader: its allocations cannot be symbolized or
                # suppressed by name. ASan (memory errors) and UBSan stay active; only leak checking is off here.
                set_tests_properties(cyslyn_vulkanSurface PROPERTIES ENVIRONMENT
                    "ASAN_OPTIONS=detect_leaks=0;UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1")
            endif()
        endif()
    endif()
endif()

# ---------------------------------------------------------------------------
# Examples
# ---------------------------------------------------------------------------
if(CYSLYN_BUILD_EXAMPLES)
    if(CYSLYN_TRACE)
        add_executable(cyslyn_example_TraceCapture examples/TraceCapture.cpp)
        cyslyn_apply_compiler_flags(cyslyn_example_TraceCapture)
        target_link_libraries(cyslyn_example_TraceCapture PRIVATE CySlyn::CySlyn CyInsightLib::CyInsightLib)
        cyslyn_deploy_trace_runtime(cyslyn_example_TraceCapture)
    endif()
    foreach(_example MultiWindowAndFullscreen MonitorHdrInspector LiveResize)
        add_executable(cyslyn_example_${_example} examples/${_example}.cpp)
        cyslyn_apply_compiler_flags(cyslyn_example_${_example})
        target_link_libraries(cyslyn_example_${_example} PRIVATE CySlyn::CySlyn)
        cyslyn_deploy_trace_runtime(cyslyn_example_${_example})
    endforeach()
    if(CYSLYN_BUILD_VULKAN_SURFACE AND CYSLYN_VULKAN_INCLUDE)
        add_executable(cyslyn_example_VulkanSurfaceBootstrap examples/VulkanSurfaceBootstrap.cpp)
        cyslyn_apply_compiler_flags(cyslyn_example_VulkanSurfaceBootstrap)
        target_link_libraries(cyslyn_example_VulkanSurfaceBootstrap PRIVATE CySlyn::CySlyn CySlyn::VulkanSurface)
        target_include_directories(cyslyn_example_VulkanSurfaceBootstrap PRIVATE "${CYSLYN_VULKAN_INCLUDE}")
        cyslyn_deploy_trace_runtime(cyslyn_example_VulkanSurfaceBootstrap)
    endif()
endif()

# ---------------------------------------------------------------------------
# Android: full static link closure check (libmain.so, NDK default -Wl,--no-undefined)
# ---------------------------------------------------------------------------
if(ANDROID AND CYSLYN_HAS_SDL3 AND CYSLYN_BUILD_VULKAN_SURFACE)
    option(CYSLYN_BUILD_ANDROID_LINK_CHECK "Link a libmain.so (SDL_main) against CySlyn + static SDL3" ON)
    if(CYSLYN_BUILD_ANDROID_LINK_CHECK)
        add_library(main SHARED tests/AndroidLinkCheck.cpp)
        cyslyn_apply_compiler_flags(main)
        target_link_libraries(main PRIVATE CySlyn::CySlyn CySlyn::VulkanSurface)
        target_link_options(main PRIVATE "-Wl,--no-undefined")
    endif()
endif()

# ---------------------------------------------------------------------------
# Install / export: find_package(CySlyn CONFIG REQUIRED)
# ---------------------------------------------------------------------------
if(CYSLYN_INSTALL)
    install(TARGETS ${CYSLYN_EXPORT_TARGETS}
        EXPORT CySlynTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
        INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    )
    install(DIRECTORY include/cyslyn DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
        FILES_MATCHING PATTERN "*.h" PATTERN "*.inl")
    install(EXPORT CySlynTargets
        NAMESPACE CySlyn::
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/CySlyn
    )
    configure_package_config_file(
        cmake/CySlynConfig.cmake.in
        "${CMAKE_CURRENT_BINARY_DIR}/CySlynConfig.cmake"
        INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/CySlyn
    )
    write_basic_package_version_file(
        "${CMAKE_CURRENT_BINARY_DIR}/CySlynConfigVersion.cmake"
        VERSION ${PROJECT_VERSION}
        COMPATIBILITY SameMinorVersion
    )
    install(FILES
        "${CMAKE_CURRENT_BINARY_DIR}/CySlynConfig.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/CySlynConfigVersion.cmake"
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/CySlyn
    )
    install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/CySlyn/licenses RENAME CySlyn-MIT.txt)
    install(FILES third_party/licenses/SDL3-zlib.txt DESTINATION ${CMAKE_INSTALL_DATADIR}/CySlyn/licenses)
    if(CYSLYN_TRACE)
        install(FILES third_party/licenses/CyInsightLib-MIT.txt DESTINATION ${CMAKE_INSTALL_DATADIR}/CySlyn/licenses)
    endif()
    if(CYSLYN_INSTALL_DOCUMENTATION AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Documentation/Documentation.html")
        install(DIRECTORY Documentation/ DESTINATION ${CMAKE_INSTALL_DATADIR}/CySlyn/Documentation)
    endif()
endif()
