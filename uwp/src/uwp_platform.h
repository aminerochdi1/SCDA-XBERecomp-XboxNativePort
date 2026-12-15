// UWP platform services shared by uwp_*.cpp and the host files built under SCDA_UWP.
#pragma once
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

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
// MessageBox's stand-in: the log, then a dialog (uwp_dialog.cpp); during startup (QuietMessages) the log alone
void Message(const wchar_t* text, const wchar_t* caption);
void QuietMessages(bool quiet);
// a dialog with these buttons from any thread, waiting for the answer: the index picked; B picks the last
int Choose(const std::wstring& text, const std::wstring& title, const std::vector<std::wstring>& options);
bool RestartNow();
// runs fn on the UI thread (the CoreWindow's) and waits for it; at once when called there
void RunOnUi(const std::function<void()>& fn);
void InstallCrashLog();  // fatal exceptions to the log (code, address, module offset) before the app closes  // restarts the app from the UI thread; returns (false) only when refused
const wchar_t* CommandLine();  // GetCommandLineW's stand-in: "SCDA.exe" and the launch or restart arguments
// CoreApplication::RequestRestartAsync with these arguments, kernel::Relaunch's stand-in; returns only on failure
void Restart(const std::wstring& args);
std::filesystem::path LocalState();  // writable: logs, hdd, scda.toml, and the game's assets folder
std::filesystem::path PackageDir();  // the installed package, read only: SCDA.dll, or assets deployed with it

// the game's .iso picked with the system file picker (uwp_storage.cpp), kept across launches
std::filesystem::path PickedIso();  // the remembered image, or empty; on the UI thread
bool PickIso();                     // opens the picker and waits, on the UI thread; false when cancelled
void ChooseIso();                   // from any thread (the settings menu): picker, then restart with the new image
// save games to and from a file the user picks (a USB drive), uwp_saves.cpp; from any thread (the settings menu)
void ExportSaves();
void ImportSaves();             // checks the file, asks, then restarts; the import is applied on the next start
void ApplyPendingSaveImport();  // before the game boots: a waiting import replaces the saves (old ones backed up)
// the app's memory use and the limit the console gives it, in bytes (uwp_perf.cpp); false when unknown
bool AppMemory(uint64_t& used, uint64_t& limit);
void* OpenPickedIso(const std::filesystem::path& path);  // a read handle (overlapped), or INVALID_HANDLE_VALUE

#ifdef SCDA_UWP_HAS_WINRT
void AttachInput(winrt::Windows::UI::Core::CoreWindow const& window);  // uwp_input.cpp
void SetDispatcher(winrt::Windows::UI::Core::CoreDispatcher const& dispatcher);  // uwp_storage.cpp
winrt::Windows::UI::Core::CoreDispatcher Dispatcher();  // the UI thread's, null before SetWindow
#endif

}  // namespace uwp
