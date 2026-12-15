// UWP platform services shared by uwp_*.cpp and the host files built under SCDA_UWP.
#pragma once
#include <cstdint>
#include <filesystem>
#include <string>

#if defined(__cplusplus) && __has_include(<winrt/Windows.UI.Core.h>)
#include <winrt/Windows.UI.Core.h>
#define SCDA_UWP_HAS_WINRT 1
#endif

namespace uwp {

void* CoreWindowAbi();   // ABI ICoreWindow*, which the host keeps where it kept the HWND (app::Window())
uint32_t WindowWidth();  // the output in pixels: the TV mode on the console, the CoreWindow on a PC
uint32_t WindowHeight();
bool WindowActive();     // the CoreWindow has focus (uwp_input.cpp)
bool KeyDown(int vk);    // a keyboard key held, Win32 virtual key codes (uwp_input.cpp)
void Message(const wchar_t* text, const wchar_t* caption);  // MessageBox's stand-in: the log and the debugger
const wchar_t* CommandLine();  // GetCommandLineW's stand-in: "SCDA.exe" and the launch or restart arguments
// CoreApplication::RequestRestartAsync with these arguments, kernel::Relaunch's stand-in; returns only on failure
void Restart(const std::wstring& args);
std::filesystem::path LocalState();  // writable: logs, hdd, scda.toml, and the game's assets folder
std::filesystem::path PackageDir();  // the installed package, read only: SCDA.dll, or assets deployed with it

#ifdef SCDA_UWP_HAS_WINRT
void AttachInput(winrt::Windows::UI::Core::CoreWindow const& window);  // uwp_input.cpp
#endif

}  // namespace uwp
