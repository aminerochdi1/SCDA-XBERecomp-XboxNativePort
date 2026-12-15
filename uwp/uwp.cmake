# UWP (Xbox Dev Mode) build, included from the top-level CMakeLists.txt when SCDA_UWP is ON.
#
# SCDA_HOST_ONLY (default ON): compile the host and the game hooks for an app container against stand-in generated
# headers made from the public config TOMLs (uwp/gen_stub_symbols.py). No XBE, no recompiled code, nothing linked:
# this is the public repository's CI check of the UWP platform layer.
#
# Toolchain: clang with the MSVC target and the Windows SDK, as the PC build (the hooks use GNU attributes), from a
# Visual Studio developer prompt. uwp/shim comes first on the include path: its windows.h maps the desktop-only calls
# (uwp/shim/uwp_win32.h) and its SDL3/SDL.h stands in for SDL's gamepads over Windows.Gaming.Input.

option(SCDA_HOST_ONLY "Compile-check the host against stub symbols, without the XBE" ON)
if(NOT SCDA_HOST_ONLY)
    message(FATAL_ERROR "SCDA_UWP: full builds need generated code from your own XBE and are not wired up yet")
endif()

include(FetchContent)
FetchContent_Declare(tomlplusplus GIT_REPOSITORY https://github.com/marzer/tomlplusplus.git GIT_TAG v3.4.0 GIT_SHALLOW TRUE)
FetchContent_Declare(imgui GIT_REPOSITORY https://github.com/ocornut/imgui.git GIT_TAG v1.91.0 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(tomlplusplus imgui)
find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)

# the PC host, without what the console cannot run (uwp/src/uwp_stubs.cpp says what stands in)
file(GLOB UWP_HOST_SOURCES CONFIGURE_DEPENDS src/*/*.cpp)
list(FILTER UWP_HOST_SOURCES EXCLUDE REGEX "/src/(game|versus)/")
list(FILTER UWP_HOST_SOURCES EXCLUDE REGEX "/src/app/(main|splash|handover|cursor|game_code)\\.cpp$")
list(FILTER UWP_HOST_SOURCES EXCLUDE REGEX "/src/gpu/(d3d11|vulkan|vulkan_api|spirv|fsr)\\.cpp$")
list(FILTER UWP_HOST_SOURCES EXCLUDE REGEX "/src/audio/(voice|voice_link)\\.cpp$")
list(FILTER UWP_HOST_SOURCES EXCLUDE REGEX "/src/core/gyro\\.cpp$")
file(GLOB UWP_PLATFORM_SOURCES CONFIGURE_DEPENDS uwp/src/*.cpp)

set(UWP_IMGUI_SOURCES
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_dx12.cpp)

# C++/WinRT's headers ship in the Windows SDK beside um and shared
if(NOT SCDA_CPPWINRT_DIR AND DEFINED ENV{WindowsSdkDir} AND DEFINED ENV{WindowsSDKVersion})
    string(REGEX REPLACE "\\\\$" "" sdk_version "$ENV{WindowsSDKVersion}")
    set(SCDA_CPPWINRT_DIR "$ENV{WindowsSdkDir}Include/${sdk_version}/cppwinrt")
endif()
if(NOT EXISTS "${SCDA_CPPWINRT_DIR}/winrt/base.h")
    message(FATAL_ERROR "SCDA_UWP: C++/WinRT headers not found, run from a VS developer prompt or set SCDA_CPPWINRT_DIR")
endif()

find_package(Git QUIET)
set(BUILD_INFO ${CMAKE_CURRENT_BINARY_DIR}/build_info.h)
add_custom_target(build_info
    COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_CURRENT_SOURCE_DIR} -DOUT=${BUILD_INFO} -DGIT=${GIT_EXECUTABLE}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tools/build_info.cmake
    BYPRODUCTS ${BUILD_INFO}
    VERBATIM)

function(scda_uwp_image target config game_dir)
    set(GEN ${CMAKE_CURRENT_BINARY_DIR}/stubgen/${game_dir})
    execute_process(
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/uwp/gen_stub_symbols.py
                ${CMAKE_CURRENT_SOURCE_DIR}/config/${config} ${GEN} ${CMAKE_CURRENT_SOURCE_DIR}/src
        COMMAND_ERROR_IS_FATAL ANY)
    set(XBE_HASH ${CMAKE_CURRENT_BINARY_DIR}/${target}_xbe.cpp)
    file(CONFIGURE OUTPUT ${XBE_HASH} CONTENT "extern const char kImageSha1[] = \"stub\";\n")

    file(GLOB GAME_SOURCES CONFIGURE_DEPENDS src/${game_dir}/*.cpp)
    add_library(${target} OBJECT ${UWP_HOST_SOURCES} ${UWP_PLATFORM_SOURCES} ${GAME_SOURCES} ${UWP_IMGUI_SOURCES}
                ${XBE_HASH})
    add_dependencies(${target} build_info)
    target_include_directories(${target} BEFORE PRIVATE uwp/shim)
    target_include_directories(${target} PRIVATE src uwp/src ${GEN} ${CMAKE_CURRENT_BINARY_DIR})
    target_include_directories(${target} SYSTEM PRIVATE ${imgui_SOURCE_DIR} ${SCDA_CPPWINRT_DIR})
    target_compile_definitions(${target} PRIVATE SCDA_UWP=1 WINAPI_FAMILY=WINAPI_FAMILY_APP _WIN32_WINNT=0x0A00
        UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_options(${target} PRIVATE -fno-strict-aliasing)
    target_link_libraries(${target} PRIVATE tomlplusplus::tomlplusplus)
endfunction()

scda_uwp_image(SCDA_UWP scda_v2.toml game)
