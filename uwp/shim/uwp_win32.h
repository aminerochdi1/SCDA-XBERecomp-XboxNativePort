// Stand-ins for desktop Win32 calls in an app container (Xbox Dev Mode). Each is a uwp_ function the desktop name is
// defined to, so it builds whether or not the SDK declares the original for WINAPI_FAMILY_APP:
//  - kernel calls go to their FromApp / 2 / Packaged forms, which behave the same for what the host asks of them
//  - window, cursor, monitor and process calls answer for the one full screen CoreWindow (uwp_main.cpp)
#pragma once
#if defined(__cplusplus) && defined(SCDA_UWP) && SCDA_UWP

#include <cstdint>
#include <cwchar>

namespace uwp {
void* CoreWindowAbi();
uint32_t WindowWidth();
uint32_t WindowHeight();
bool WindowActive();
bool KeyDown(int vk);
void Message(const wchar_t* text, const wchar_t* caption);
const wchar_t* CommandLine();
}  // namespace uwp

// memory: the guest space and its two physical views (kernel/memory.cpp)
inline LPVOID uwp_VirtualAlloc(LPVOID addr, SIZE_T size, DWORD type, DWORD protect) {
    return VirtualAllocFromApp(addr, size, type, protect);
}
inline HANDLE uwp_CreateFileMappingW(HANDLE file, LPSECURITY_ATTRIBUTES sa, DWORD protect, DWORD size_hi, DWORD size_lo,
                                     LPCWSTR name) {
    return CreateFileMappingFromApp(file, sa, protect, (ULONG64(size_hi) << 32) | size_lo, name);
}
inline LPVOID uwp_MapViewOfFileEx(HANDLE mapping, DWORD access, DWORD off_hi, DWORD off_lo, SIZE_T size, LPVOID base) {
    ULONG protect = (access & FILE_MAP_WRITE) ? PAGE_READWRITE : PAGE_READONLY;
    return MapViewOfFile3FromApp(mapping, GetCurrentProcess(), base, (ULONG64(off_hi) << 32) | off_lo, size, 0, protect,
                                 nullptr, 0);
}

// files
inline HANDLE uwp_CreateFileW(LPCWSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disposition,
                              DWORD flags, HANDLE) {
    CREATEFILE2_EXTENDED_PARAMETERS p{};
    p.dwSize = sizeof(p);
    p.dwFileAttributes = flags & 0x0000FFFF;
    p.dwFileFlags = flags & 0xFFF00000;
    p.dwSecurityQosFlags = flags & 0x000F0000;
    p.lpSecurityAttributes = sa;
    return CreateFile2(name, access, share, disposition, &p);
}
template <class... A>
inline HANDLE uwp_FindFirstChangeNotificationW(A&&...) {
    return INVALID_HANDLE_VALUE;
}
template <class... A>
inline BOOL uwp_FindNextChangeNotification(A&&...) {
    return FALSE;
}
template <class... A>
inline BOOL uwp_FindCloseChangeNotification(A&&...) {
    return TRUE;
}

// modules: only the package's own DLLs load; nothing else is looked up by module
inline HMODULE uwp_LoadLibraryW(LPCWSTR path) {
    const wchar_t* name = path;
    for (const wchar_t* c = path; *c; c++)
        if (*c == L'\\' || *c == L'/') name = c + 1;
    return LoadPackagedLibrary(name, 0);
}
template <class... A>
inline HMODULE uwp_GetModuleHandleW(A&&...) {
    return nullptr;
}
inline FARPROC uwp_GetProcAddress(HMODULE m, LPCSTR name) { return m ? GetProcAddress(m, name) : nullptr; }

// processes: none started on the console (kernel::Relaunch restarts the app instead); the command line is the
// activation's arguments
inline LPWSTR uwp_GetCommandLineW() { return const_cast<LPWSTR>(uwp::CommandLine()); }
template <class... A>
inline BOOL uwp_CreateProcessW(A&&...) {
    SetLastError(ERROR_NOT_SUPPORTED);
    return FALSE;
}
template <class... A>
inline BOOL uwp_AllowSetForegroundWindow(A&&...) {
    return TRUE;
}

// the window: one CoreWindow filling the TV
template <class W>
inline BOOL uwp_GetClientRect(W, LPRECT r) {
    *r = RECT{0, 0, LONG(uwp::WindowWidth()), LONG(uwp::WindowHeight())};
    return TRUE;
}
inline HWND uwp_GetForegroundWindow() {
    return uwp::WindowActive() ? static_cast<HWND>(uwp::CoreWindowAbi()) : nullptr;
}
template <class W>
inline BOOL uwp_IsWindowVisible(W) {
    return TRUE;
}
template <class W>
inline BOOL uwp_IsIconic(W) {
    return FALSE;
}
template <class... A>
inline BOOL uwp_PostMessageW(A&&...) {
    return TRUE;
}
template <class... A>
inline LRESULT uwp_SendMessageW(A&&...) {
    return 0;
}
template <class... A>
inline HMONITOR uwp_MonitorFromWindow(A&&...) {
    return nullptr;
}
inline int uwp_MessageBoxW(HWND, LPCWSTR text, LPCWSTR caption, UINT) {
    uwp::Message(text, caption);
    return 1;  // IDOK
}

// keyboard: CoreWindow key events (uwp_input.cpp); the layout is the bind's own
inline SHORT uwp_GetAsyncKeyState(int vk) { return uwp::KeyDown(vk) ? SHORT(0x8000) : SHORT(0); }
template <class... A>
inline HKL uwp_GetKeyboardLayout(A&&...) {
    return nullptr;
}
template <class... A>
inline DWORD uwp_GetWindowThreadProcessId(A&&...) {
    return 0;
}
template <class... A>
inline UINT uwp_MapVirtualKeyExW(A&&...) {
    return 0;
}

// cursor: none on the console
template <class... A>
inline BOOL uwp_ClipCursor(A&&...) {
    return TRUE;
}
template <class... A>
inline BOOL uwp_GetClipCursor(A&&...) {
    return FALSE;
}
template <class... A>
inline BOOL uwp_GetCursorPos(A&&...) {
    return FALSE;
}
template <class... A>
inline BOOL uwp_ScreenToClient(A&&...) {
    return FALSE;
}
template <class... A>
inline int uwp_MapWindowPoints(A&&...) {
    return 0;
}
inline BOOL uwp_EqualRect(const RECT* a, const RECT* b) {
    return a->left == b->left && a->top == b->top && a->right == b->right && a->bottom == b->bottom;
}

#define VirtualAlloc uwp_VirtualAlloc
#define CreateFileMappingW uwp_CreateFileMappingW
#define MapViewOfFileEx uwp_MapViewOfFileEx
#define CreateFileW uwp_CreateFileW
#define FindFirstChangeNotificationW uwp_FindFirstChangeNotificationW
#define FindNextChangeNotification uwp_FindNextChangeNotification
#define FindCloseChangeNotification uwp_FindCloseChangeNotification
#define LoadLibraryW uwp_LoadLibraryW
#define GetModuleHandleW uwp_GetModuleHandleW
#define GetProcAddress uwp_GetProcAddress
#define CreateProcessW uwp_CreateProcessW
#define GetCommandLineW uwp_GetCommandLineW
#define AllowSetForegroundWindow uwp_AllowSetForegroundWindow
#define GetClientRect uwp_GetClientRect
#define GetForegroundWindow uwp_GetForegroundWindow
#define IsWindowVisible uwp_IsWindowVisible
#define IsIconic uwp_IsIconic
#define PostMessageW uwp_PostMessageW
#define SendMessageW uwp_SendMessageW
#define MonitorFromWindow uwp_MonitorFromWindow
#define MessageBoxW uwp_MessageBoxW
#define GetAsyncKeyState uwp_GetAsyncKeyState
#define GetKeyboardLayout uwp_GetKeyboardLayout
#define GetWindowThreadProcessId uwp_GetWindowThreadProcessId
#define MapVirtualKeyExW uwp_MapVirtualKeyExW
#define ClipCursor uwp_ClipCursor
#define GetClipCursor uwp_GetClipCursor
// GetCursorPos is mapped in core/input.cpp alone: ImGui has a GetCursorPos of its own
#define MapWindowPoints uwp_MapWindowPoints
#define ScreenToClient uwp_ScreenToClient
#define EqualRect uwp_EqualRect

// constants some SDKs keep to the desktop partition
#ifndef MAPVK_VK_TO_VSC
#define MAPVK_VK_TO_VSC 0
#define MAPVK_VK_TO_CHAR 2
#define MAPVK_VSC_TO_VK_EX 3
#endif
#ifndef WM_SETCURSOR
#define WM_SETCURSOR 0x0020
#endif
#ifndef HTCLIENT
#define HTCLIENT 1
#endif
#ifndef MB_ICONERROR
#define MB_ICONERROR 0x10L
#endif
#ifndef MONITOR_DEFAULTTONEAREST
#define MONITOR_DEFAULTTONEAREST 2
#endif

#endif
