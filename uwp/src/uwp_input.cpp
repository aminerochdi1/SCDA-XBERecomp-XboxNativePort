// The keyboard on the console: CoreWindow key and character events, kept as a key table for GetAsyncKeyState's
// stand-in (uwp/shim/uwp_win32.h) and passed on as the Win32 window procedure did (src/app/main.cpp).
#include <windows.h>

#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Core.h>

#include <atomic>

#include "app/app.h"
#include "core/input.h"
#include "uwp_platform.h"

using namespace winrt::Windows::UI::Core;

namespace uwp {

namespace {
std::atomic<bool> g_keys[256];
std::atomic<bool> g_active{true};

void KeyPressed(int vk, bool repeat) {
    if (repeat || app::ConsoleOpen()) {
        // the console takes every key but its own toggles
    } else if (input::HostKey(input::KeyEvent::SettingsPanel, vk)) {
        app::ToggleMenu();
        return;
    } else if (!app::MenuOpen() && input::HostKey(input::KeyEvent::HideHud, vk)) {
        app::g_hide_hud = !app::g_hide_hud;
        return;
    } else if (!app::MenuOpen() && input::HostKey(input::KeyEvent::ToggleTextures, vk)) {
        app::ToggleTextureReplacement();
        return;
    }
    if (vk == VK_ESCAPE && app::MenuOpen() && !app::Capturing()) app::ToggleMenu();
    else if (vk == VK_ESCAPE && app::ConsoleOpen()) app::ToggleConsole();
    if (input::ConsoleKey(vk) && !app::MenuOpen() && !repeat) app::ToggleConsole();
}

// the controller's own key events (Navigation* 0x88-0x8F, Gamepad* 0xC3-0xDA): it is read through
// Windows.Gaming.Input, so these are no keyboard keys
bool PadKey(int vk) { return (vk >= 0x88 && vk <= 0x8F) || (vk >= 0xC3 && vk <= 0xDA); }
}  // namespace

bool KeyDown(int vk) { return vk > 0 && vk < 256 && g_keys[vk].load(std::memory_order_relaxed); }
bool WindowActive() { return g_active.load(std::memory_order_relaxed); }

void AttachInput(CoreWindow const& window) {
    window.KeyDown([](auto&&, KeyEventArgs const& a) {
        int vk = int(a.VirtualKey());
        if (vk <= 0 || vk >= 256 || PadKey(vk)) return;
        bool repeat = a.KeyStatus().WasKeyDown;
        g_keys[vk] = true;
        KeyPressed(vk, repeat);
        a.Handled(true);
    });
    window.KeyUp([](auto&&, KeyEventArgs const& a) {
        int vk = int(a.VirtualKey());
        if (vk > 0 && vk < 256 && !PadKey(vk)) g_keys[vk] = false;
        a.Handled(true);
    });
    window.CharacterReceived([](auto&&, CharacterReceivedEventArgs const& a) { input::OnChar(a.KeyCode()); });
    window.Activated([](auto&&, WindowActivatedEventArgs const& a) {
        bool active = a.WindowActivationState() != CoreWindowActivationState::Deactivated;
        g_active = active;
        if (!active) {
            for (auto& k : g_keys) k = false;
            input::ReleaseCursor();
        }
    });
}

}  // namespace uwp
