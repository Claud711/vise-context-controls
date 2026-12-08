cmake_minimum_required(VERSION 3.24)
project(vise_ctx LANGUAGES CXX RC)

# Path to a VISE source checkout (https://github.com/letilav0/VISE): the SDK headers and
# vise-mnk's virtual controller bridges come from there.
set(VISE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/VISE" CACHE PATH "VISE source checkout")
if(NOT EXISTS "${VISE_DIR}/sdk/include/vise.h")
    message(FATAL_ERROR "VISE not found at ${VISE_DIR}: git clone https://github.com/letilav0/VISE third_party/VISE, or pass -DVISE_DIR=...")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
    add_compile_options(/W4 /permissive- /utf-8)
    # One self-contained .asi: no VC++ runtime DLL needed next to it.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

add_library(vise_ctx SHARED src/plugin.cpp src/version.rc)
set_target_properties(vise_ctx PROPERTIES PREFIX "" OUTPUT_NAME "vise-ctx" SUFFIX ".asi")
target_include_directories(vise_ctx PRIVATE src "${VISE_DIR}/sdk/include" "${VISE_DIR}/plugins/vise-mnk/src")
target_compile_definitions(vise_ctx PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(vise_ctx PRIVATE user32)

enable_testing()
add_executable(vise_ctx_tests tests/core_tests.cpp)
target_include_directories(vise_ctx_tests PRIVATE src)
add_test(NAME core COMMAND vise_ctx_tests "${CMAKE_CURRENT_SOURCE_DIR}/examples/vise-ctx.ini")
