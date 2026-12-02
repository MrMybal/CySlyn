# Resolve one process-wide runtime. Only called for opt-in instrumented builds.
function(cyslyn_resolve_cyinsightlib)
    if(NOT TARGET CyInsightLib::CyInsightLib)
        find_package(CyInsightLib 0.1.0 CONFIG QUIET)
    endif()
    if(NOT TARGET CyInsightLib::CyInsightLib)
        include(FetchContent)
        FetchContent_Declare(CyInsightLib
            GIT_REPOSITORY https://github.com/MrMybal/CyInsightLib.git
            GIT_TAG fc67532b4e4d4a848820e537b594ccb003ef3895
            GIT_SUBMODULES ""
        )
        # Function scope keeps dependency settings away from SDL3 and the host.
        set(BUILD_SHARED_LIBS ON)
        set(CYINSIGHTLIB_ENABLED ON)
        set(CYINSIGHTLIB_BUILD_TESTS OFF)
        set(CYINSIGHTLIB_BUILD_EXAMPLE OFF)
        set(CYINSIGHTLIB_BUILD_BENCHMARK OFF)
        # A standalone instrumented installation also needs the common package.
        set(CYINSIGHTLIB_INSTALL ${CYSLYN_INSTALL})
        FetchContent_MakeAvailable(CyInsightLib)
    endif()
    get_target_property(_definitions CyInsightLib::CyInsightLib INTERFACE_COMPILE_DEFINITIONS)
    if("CYINSIGHTLIB_ENABLED=0" IN_LIST _definitions OR
       "CYINSIGHTLIB_ENABLED=$<BOOL:OFF>" IN_LIST _definitions OR
       "CYINSIGHTLIB_ENABLED=$<BOOL:FALSE>" IN_LIST _definitions OR
       "CYINSIGHTLIB_ENABLED=$<BOOL:0>" IN_LIST _definitions)
        message(FATAL_ERROR "CYSLYN_TRACE requires an enabled CyInsightLib runtime")
    endif()
endfunction()

function(cyslyn_instrument TARGET_NAME)
    target_compile_definitions(${TARGET_NAME} PRIVATE CYSLYN_TRACE_ENABLED=$<BOOL:${CYSLYN_TRACE}>)
    if(CYSLYN_TRACE)
        target_link_libraries(${TARGET_NAME} PRIVATE CyInsightLib::CyInsightLib)
    endif()
endfunction()

function(cyslyn_deploy_trace_runtime TARGET_NAME)
    if(WIN32 AND CYSLYN_TRACE)
        get_target_property(_type CyInsightLib::CyInsightLib TYPE)
        if(_type STREQUAL "SHARED_LIBRARY")
            add_custom_command(TARGET ${TARGET_NAME} POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    $<TARGET_FILE:CyInsightLib::CyInsightLib> $<TARGET_FILE_DIR:${TARGET_NAME}>
                VERBATIM
            )
        endif()
    endif()
endfunction()
