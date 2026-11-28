# Convenience wrapper around the NDK toolchain: cmake -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/android-arm64-v8a.cmake
# Requires ANDROID_NDK_HOME (or ANDROID_NDK_ROOT). scripts/build_android.py finds the NDK automatically.
if(DEFINED ENV{ANDROID_NDK_HOME})
    set(_cyslyn_ndk "$ENV{ANDROID_NDK_HOME}")
elseif(DEFINED ENV{ANDROID_NDK_ROOT})
    set(_cyslyn_ndk "$ENV{ANDROID_NDK_ROOT}")
else()
    message(FATAL_ERROR "Set ANDROID_NDK_HOME to the Android NDK root (or use scripts/build_android.py)")
endif()
set(ANDROID_ABI "arm64-v8a" CACHE STRING "Android ABI")
set(ANDROID_PLATFORM "android-24" CACHE STRING "Minimum Android API level")
set(SDL_ANDROID_JAR OFF CACHE BOOL "The APK ships SDL3's Java sources itself")
include("${_cyslyn_ndk}/build/cmake/android.toolchain.cmake")
