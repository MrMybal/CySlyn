cmake_minimum_required(VERSION 3.24)
project(CySlynTraceConsumer LANGUAGES CXX)
find_package(CySlyn 0.1 CONFIG REQUIRED COMPONENTS Core)
if(NOT CySlyn_TRACE_ENABLED)
    message(FATAL_ERROR "This consumer requires an instrumented CySlyn package")
endif()

# Exercise exactly the same external-session contract through the installed exports.
add_executable(cyslyn_trace_consumer ../CyInsightRegression.cpp)
target_compile_features(cyslyn_trace_consumer PRIVATE cxx_std_20)
target_link_libraries(cyslyn_trace_consumer PRIVATE CySlyn::CySlyn
    CyInsightLib::CyInsightLib CyInsightLib::Trace)
if(CySlyn_HAS_VULKAN_SURFACE)
    target_link_libraries(cyslyn_trace_consumer PRIVATE CySlyn::VulkanSurface)
endif()
target_compile_definitions(cyslyn_trace_consumer PRIVATE
    CYSLYN_TEST_VULKAN_SURFACE=$<BOOL:${CySlyn_HAS_VULKAN_SURFACE}>)
get_target_property(_runtime_type CyInsightLib::CyInsightLib TYPE)
if(WIN32 AND _runtime_type STREQUAL "SHARED_LIBRARY")
    add_custom_command(TARGET cyslyn_trace_consumer POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:CyInsightLib::CyInsightLib> $<TARGET_FILE_DIR:cyslyn_trace_consumer>
        VERBATIM)
endif()
enable_testing()
add_test(NAME cyslyn_installed_trace COMMAND cyslyn_trace_consumer null
    "${CMAKE_CURRENT_BINARY_DIR}/installed-$<CONFIG>.cytrace")
