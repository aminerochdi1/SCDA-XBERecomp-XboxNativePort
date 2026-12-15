# UWP (Xbox Dev Mode) build, included from the top-level CMakeLists.txt when SCDA_UWP is ON.
#
# SCDA_HOST_ONLY (default ON): build SCDA.exe for an app container against stand-in generated headers and an import
# library made from the public config TOMLs (uwp/gen_stub_symbols.py). No XBE and no recompiled code: the executable
# delay loads SCDA.dll, which a test package leaves out (it starts, logs that the game code is missing and exits).
# This is what the public repository's CI builds and packages (uwp/package/make_package.ps1).
#
# SCDA_HOST_ONLY=OFF: the full build, private, from your own XBE. xbe_recomp (a desktop tool: configure the top level
# with SCDA_RECOMP_ONLY=ON, without SCDA_UWP) translates it into SCDA_GENERATED_DIR first; this builds SCDA.exe
# against that code's symbols and SCDA.dll from it, as the PC build does (src/app/game_code.cpp's flags).
# uwp/ci/uwp-full.yml runs the two steps; keep the XBE, the generated code and the package to yourself.
#
# Toolchain: clang with the MSVC target and the Windows SDK, as the PC build (the hooks use GNU attributes), from a
# Visual Studio developer prompt whose LIB lists VC's lib\x64\store first (the app C runtime, vcruntime140_app). uwp/shim comes first on the include path: its windows.h maps the desktop-only calls
# (uwp/shim/uwp_win32.h) and its SDL3/SDL.h stands in for SDL's gamepads over Windows.Gaming.Input.

option(SCDA_HOST_ONLY "Compile-check the host against stub symbols, without the XBE" ON)
if(NOT SCDA_HOST_ONLY)
    set(SCDA_GENERATED_DIR "${CMAKE_CURRENT_SOURCE_DIR}/generated/game" CACHE PATH "xbe_recomp's output for default.xbe")
    set(SCDA_XBE "${CMAKE_CURRENT_SOURCE_DIR}/assets/default.xbe" CACHE FILEPATH "the xbe it was generated from")
    # objects of the generated code from an earlier build of the same xbe, recompiler and configs (the private
    # workflow's cache): SCDA.dll is linked from them instead of compiling the generated sources again
    set(SCDA_CODE_OBJECTS "" CACHE PATH "folder of x86_func_mapping.obj and x86_recomp.N.obj to link SCDA.dll from")
    set(needed image_symbols.h x86_recomp_shared.h imports.def exports.def)
    if(NOT SCDA_CODE_OBJECTS)
        list(APPEND needed x86_func_mapping.cpp)
    endif()
    foreach(f ${needed})
        if(NOT EXISTS "${SCDA_GENERATED_DIR}/${f}")
            message(FATAL_ERROR "SCDA_UWP: ${SCDA_GENERATED_DIR}/${f} is missing, run xbe_recomp on your xbe first")
        endif()
    endforeach()
    if(NOT EXISTS "${SCDA_XBE}")
        message(FATAL_ERROR "SCDA_UWP: ${SCDA_XBE} is missing")
    endif()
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
    if(SCDA_HOST_ONLY)
        set(GEN ${CMAKE_CURRENT_BINARY_DIR}/stubgen/${game_dir})
        execute_process(
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/uwp/gen_stub_symbols.py
                    ${CMAKE_CURRENT_SOURCE_DIR}/config/${config} ${GEN} ${CMAKE_CURRENT_SOURCE_DIR}/src
            COMMAND_ERROR_IS_FATAL ANY)
    else()
        set(GEN ${SCDA_GENERATED_DIR})
    endif()
    # the import library of SCDA.dll's functions, as xbe_recomp's imports.def makes it
    add_custom_command(OUTPUT ${GEN}/code.lib
        COMMAND ${LLVM_BIN}/lld-link.exe /lib /machine:x64 /def:${GEN}/imports.def /out:${GEN}/code.lib
        DEPENDS ${GEN}/imports.def
        VERBATIM)
    add_custom_target(${target}_code_lib DEPENDS ${GEN}/code.lib)
    set(XBE_HASH ${CMAKE_CURRENT_BINARY_DIR}/${target}_xbe.cpp)
    if(SCDA_HOST_ONLY)
        # no xbe in this build: the release's known SHA-1 (NA/EU default.xbe), so the game check reports a match
        set(SCDA_XBE_SHA1 "91290baf93c2f6ae735a3106c48734665c826d84" CACHE STRING "SHA-1 of the xbe SCDA.dll is from")
    else()
        file(SHA1 ${SCDA_XBE} SCDA_XBE_SHA1)
    endif()
    file(CONFIGURE OUTPUT ${XBE_HASH} CONTENT "extern const char kImageSha1[] = \"${SCDA_XBE_SHA1}\";\n")

    file(GLOB GAME_SOURCES CONFIGURE_DEPENDS src/${game_dir}/*.cpp)
    add_executable(${target} WIN32 ${UWP_HOST_SOURCES} ${UWP_PLATFORM_SOURCES} ${GAME_SOURCES} ${UWP_IMGUI_SOURCES}
                   ${XBE_HASH})
    add_dependencies(${target} build_info ${target}_code_lib)
    # its import library (what SCDA.dll links against) apart from the DLL's own, both named SCDA.lib
    set_target_properties(${target} PROPERTIES ENABLE_EXPORTS ON ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/exe_lib)
    target_include_directories(${target} BEFORE PRIVATE uwp/shim)
    target_include_directories(${target} PRIVATE src uwp/src ${GEN} ${CMAKE_CURRENT_BINARY_DIR})
    target_include_directories(${target} SYSTEM PRIVATE ${imgui_SOURCE_DIR} ${SCDA_CPPWINRT_DIR})
    target_compile_definitions(${target} PRIVATE SCDA_UWP=1 WINAPI_FAMILY=WINAPI_FAMILY_APP _WIN32_WINNT=0x0A00
        UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_options(${target} PRIVATE -fno-strict-aliasing)
    target_link_libraries(${target} PRIVATE tomlplusplus::tomlplusplus ${GEN}/code.lib delayimp WindowsApp d3d12 dxgi
        dxguid d3dcompiler xaudio2)
    target_link_options(${target} PRIVATE -fuse-ld=lld -g -Wl,/APPCONTAINER -Wl,/delayload:SCDA.dll)

    if(NOT SCDA_HOST_ONLY)
        # the recompiled code, without a C runtime: the executable passes on what the code calls (upstream's
        # <target>_code, as src/app/game_code.cpp compiles it on a PC)
        file(STRINGS ${CMAKE_CURRENT_SOURCE_DIR}/config/${config} partitions_line REGEX "^partitions *=")
        string(REGEX REPLACE "^partitions *= *([0-9]+).*" "\\1" partitions "${partitions_line}")
        set(names x86_func_mapping)
        math(EXPR last "${partitions} - 1")
        foreach(i RANGE ${last})
            list(APPEND names x86_recomp.${i})
        endforeach()
        set(GEN_SOURCES "")
        foreach(n ${names})
            if(SCDA_CODE_OBJECTS)
                if(NOT EXISTS ${SCDA_CODE_OBJECTS}/${n}.obj)
                    message(FATAL_ERROR "SCDA_UWP: ${SCDA_CODE_OBJECTS}/${n}.obj is missing")
                endif()
                list(APPEND GEN_SOURCES ${SCDA_CODE_OBJECTS}/${n}.obj)
            else()
                list(APPEND GEN_SOURCES ${GEN}/${n}.cpp)
            endif()
        endforeach()
        add_library(${target}_code SHARED ${GEN_SOURCES})
        set_target_properties(${target}_code PROPERTIES OUTPUT_NAME ${target} CXX_EXTENSIONS OFF LINKER_LANGUAGE CXX)
        target_include_directories(${target}_code PRIVATE src ${GEN})
        target_include_directories(${target}_code SYSTEM PRIVATE src/cpu/freestanding)
        target_compile_definitions(${target}_code PRIVATE X86_GAME_CODE)
        target_compile_options(${target}_code PRIVATE -fms-compatibility-version=19.40 -O2 -fno-strict-aliasing
            -nostdinc -nostdinc++ -w)
        target_link_libraries(${target}_code PRIVATE ${target})
        target_link_options(${target}_code PRIVATE -fuse-ld=lld -Wl,/noentry,/nodefaultlib,/opt:noicf,/APPCONTAINER
            -Wl,/def:${GEN}/exports.def)
    endif()
endfunction()

scda_uwp_image(SCDA scda_v2.toml game)
