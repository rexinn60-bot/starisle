cmake_minimum_required(VERSION 3.18)
project(starisle C CXX)
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# native_app_glue is compiled straight into the shared library (no static archive):
# nothing in our code references ANativeActivity_onCreate, so an archive member would
# never be pulled in and the .so would export no entry point.
add_library(starisle SHARED
        ../../src/world.cpp
        ../../src/renderer.cpp
        ../../src/game.cpp
        ../../src/audio.cpp
        jni_main.cpp
        ${ANDROID_NDK}/sources/android/native_app_glue/android_native_app_glue.c)

target_include_directories(starisle PRIVATE
        ../../src
        ${ANDROID_NDK}/sources/android/native_app_glue)
target_compile_options(starisle PRIVATE -O2 -fno-exceptions -fno-rtti -Wall)
target_link_options(starisle PRIVATE "-Wl,-u,ANativeActivity_onCreate")
target_link_libraries(starisle android log EGL GLESv3 aaudio)
