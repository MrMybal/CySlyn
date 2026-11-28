# Out-of-tree consumer of an *installed* CySlyn (scripts/validate.py configures it with
# -DCMAKE_PREFIX_PATH=<prefix>). Mirrors what Cyveyl / CyPylor / Cyngine do.
cmake_minimum_required(VERSION 3.24)
project(CySlynConsumer LANGUAGES C CXX)

find_package(CySlyn 0.1 CONFIG REQUIRED COMPONENTS Core VulkanSurface)

add_executable(cyslyn_consumer main.cpp)
target_compile_features(cyslyn_consumer PRIVATE cxx_std_20)
target_link_libraries(cyslyn_consumer PRIVATE CySlyn::CySlyn CySlyn::VulkanSurface)
target_compile_definitions(cyslyn_consumer PRIVATE CONSUMER_HAS_SDL3=$<BOOL:${CySlyn_HAS_SDL3}>)
if(MSVC)
    target_compile_options(cyslyn_consumer PRIVATE /W4 /WX /permissive- /utf-8)
else()
    target_compile_options(cyslyn_consumer PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
