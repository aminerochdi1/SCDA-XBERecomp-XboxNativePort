# UWP (Xbox Dev Mode) build, included from the top-level CMakeLists.txt when SCDA_UWP is ON.
#
# SCDA_HOST_ONLY (default ON): build SCDA.exe for an app container against stand-in generated headers and an import
# library made from the public config TOMLs (uwp/gen_stub_symbols.py). No XBE and no recompiled code: the executable
# delay loads SCDA.dll, which a test package leaves out (it starts, logs that the game code is missing and exits).
# This is what the public repository's CI builds and packages (uwp/package/make_package.ps1).
#
# Toolchain: clang with the MSVC target and the Windows SDK, as the PC build (the hooks use GNU attributes), from a
# Visual Studio developer prompt whose LIB lists VC's lib\x64\store first (the app C runtime, vcruntime140_app). uwp/shim comes first on the include path: its windows.h maps the desktop-only calls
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

# no desktop import libraries: an app links WindowsApp.lib, the umbrella of what app containers may call
set(CMAKE_C_STANDARD_LIBRARIES "")
set(CMAKE_CXX_STANDARD_LIBRARIES "")
get_filename_component(LLVM_BIN ${CMAKE_CXX_COMPILER} DIRECTORY)

function(scda_uwp_image target config game_dir)
    set(GEN ${CMAKE_CURRENT_BINARY_DIR}/stubgen/${game_dir})
    execute_process(
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/uwp/gen_stub_symbols.py
                ${CMAKE_CURRENT_SOURCE_DIR}/config/${config} ${GEN} ${CMAKE_CURRENT_SOURCE_DIR}/src
        COMMAND_ERROR_IS_FATAL ANY)
    # the import library of SCDA.dll's functions, as xbe_recomp's imports.def makes it
    add_custom_command(OUTPUT ${GEN}/code.lib
        COMMAND ${LLVM_BIN}/lld-link.exe /lib /machine:x64 /def:${GEN}/imports.def /out:${GEN}/code.lib
        DEPENDS ${GEN}/imports.def
        VERBATIM)
    add_custom_target(${target}_code_lib DEPENDS ${GEN}/code.lib)
    set(XBE_HASH ${CMAKE_CURRENT_BINARY_DIR}/${target}_xbe.cpp)
    file(CONFIGURE OUTPUT ${XBE_HASH} CONTENT "extern const char kImageSha1[] = \"stub\";\n")

    file(GLOB GAME_SOURCES CONFIGURE_DEPENDS src/${game_dir}/*.cpp)
    add_executable(${target} WIN32 ${UWP_HOST_SOURCES} ${UWP_PLATFORM_SOURCES} ${GAME_SOURCES} ${UWP_IMGUI_SOURCES}
                   ${XBE_HASH})
    add_dependencies(${target} build_info ${target}_code_lib)
    set_target_properties(${target} PROPERTIES ENABLE_EXPORTS ON)
    target_include_directories(${target} BEFORE PRIVATE uwp/shim)
    target_include_directories(${target} PRIVATE src uwp/src ${GEN} ${CMAKE_CURRENT_BINARY_DIR})
    target_include_directories(${target} SYSTEM PRIVATE ${imgui_SOURCE_DIR} ${SCDA_CPPWINRT_DIR})
    target_compile_definitions(${target} PRIVATE SCDA_UWP=1 WINAPI_FAMILY=WINAPI_FAMILY_APP _WIN32_WINNT=0x0A00
        UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_options(${target} PRIVATE -fno-strict-aliasing)
    target_link_libraries(${target} PRIVATE tomlplusplus::tomlplusplus ${GEN}/code.lib delayimp WindowsApp d3d12 dxgi
        dxguid d3dcompiler xaudio2)
    target_link_options(${target} PRIVATE -fuse-ld=lld -g -Wl,/APPCONTAINER -Wl,/delayload:SCDA.dll)
endfunction()

scda_uwp_image(SCDA scda_v2.toml game)
