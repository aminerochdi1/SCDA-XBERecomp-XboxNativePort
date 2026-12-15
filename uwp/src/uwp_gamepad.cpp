// SDL3's gamepad calls (uwp/shim/SDL3/SDL.h) over Windows.Gaming.Input, for src/core/input.cpp. Controllers are
// polled: PumpEvents compares Gamepad::Gamepads() with the ones it knew and queues added and removed events, as SDL
// does from its joystick thread.
#include <windows.h>

#include <winrt/base.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Gaming.Input.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <vector>

#include <SDL3/SDL.h>

using winrt::Windows::Gaming::Input::Gamepad;
using winrt::Windows::Gaming::Input::GamepadButtons;
using winrt::Windows::Gaming::Input::GamepadReading;
using winrt::Windows::Gaming::Input::GamepadVibration;

struct SDL_Gamepad {
    SDL_JoystickID id;
    Gamepad pad{nullptr};
};

namespace {

struct Known {
    SDL_JoystickID id;
    Gamepad pad;
};

std::mutex g_lock;
std::vector<Known> g_known;
std::deque<SDL_Event> g_events;
SDL_JoystickID g_next_id = 1;
const char* g_error = "";

void Queue(uint32_t type, SDL_JoystickID id) {
    SDL_Event e{};
    e.gdevice.type = type;
    e.gdevice.which = id;
    g_events.push_back(e);
}

Gamepad Find(SDL_JoystickID id) {
    for (auto& k : g_known)
        if (k.id == id) return k.pad;
    return nullptr;
}

GamepadReading Read(SDL_Gamepad* p) { return p && p->pad ? p->pad.GetCurrentReading() : GamepadReading{}; }

int16_t Scale(double v) { return int16_t(std::clamp(v, -1.0, 1.0) * 32767.0); }

}  // namespace

bool SDL_Init(uint32_t) { return true; }
bool SDL_SetHint(const char*, const char*) { return true; }
int SDL_GetVersion() { return 0; }
const char* SDL_GetError() { return g_error; }
void SDL_free(void* p) { std::free(p); }

void SDL_PumpEvents() {
    std::lock_guard lock(g_lock);
    std::vector<Gamepad> now;
    for (auto const& p : Gamepad::Gamepads()) now.push_back(p);
    for (auto it = g_known.begin(); it != g_known.end();) {
        if (std::find(now.begin(), now.end(), it->pad) == now.end()) {
            Queue(SDL_EVENT_GAMEPAD_REMOVED, it->id);
            it = g_known.erase(it);
        } else {
            ++it;
        }
    }
    for (auto& p : now) {
        bool seen = std::any_of(g_known.begin(), g_known.end(), [&](const Known& k) { return k.pad == p; });
        if (seen) continue;
        g_known.push_back({g_next_id++, p});
        Queue(SDL_EVENT_GAMEPAD_ADDED, g_known.back().id);
    }
}

int SDL_PeepEvents(SDL_Event* events, int count, SDL_EventAction action, uint32_t min_type, uint32_t max_type) {
    std::lock_guard lock(g_lock);
    int n = 0;
    for (auto it = g_events.begin(); it != g_events.end() && n < count;) {
        if (it->type < min_type || it->type > max_type) {
            ++it;
            continue;
        }
        events[n++] = *it;
        it = action == SDL_GETEVENT ? g_events.erase(it) : std::next(it);
    }
    return n;
}

SDL_JoystickID* SDL_GetGamepads(int* count) {
    SDL_PumpEvents();
    std::lock_guard lock(g_lock);
    g_events.clear();  // the ones there now are listed, as SDL_Init's initial adds would be
    auto* ids = static_cast<SDL_JoystickID*>(std::calloc(g_known.size() + 1, sizeof(SDL_JoystickID)));
    for (size_t i = 0; i < g_known.size(); i++) ids[i] = g_known[i].id;
    if (count) *count = int(g_known.size());
    return ids;
}

SDL_Gamepad* SDL_OpenGamepad(SDL_JoystickID id) {
    std::lock_guard lock(g_lock);
    Gamepad pad = Find(id);
    if (!pad) {
        g_error = "no such gamepad";
        return nullptr;
    }
    return new SDL_Gamepad{id, pad};
}

void SDL_CloseGamepad(SDL_Gamepad* pad) { delete pad; }
SDL_JoystickID SDL_GetGamepadID(SDL_Gamepad* pad) { return pad ? pad->id : 0; }
const char* SDL_GetGamepadName(SDL_Gamepad*) { return "Xbox Controller"; }

bool SDL_GetGamepadButton(SDL_Gamepad* pad, SDL_GamepadButton button) {
    GamepadButtons b = Read(pad).Buttons;
    auto has = [&](GamepadButtons m) { return (b & m) == m; };
    switch (button) {
        case SDL_GAMEPAD_BUTTON_SOUTH: return has(GamepadButtons::A);
        case SDL_GAMEPAD_BUTTON_EAST: return has(GamepadButtons::B);
        case SDL_GAMEPAD_BUTTON_WEST: return has(GamepadButtons::X);
        case SDL_GAMEPAD_BUTTON_NORTH: return has(GamepadButtons::Y);
        case SDL_GAMEPAD_BUTTON_BACK: return has(GamepadButtons::View);
        case SDL_GAMEPAD_BUTTON_START: return has(GamepadButtons::Menu);
        case SDL_GAMEPAD_BUTTON_LEFT_STICK: return has(GamepadButtons::LeftThumbstick);
        case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return has(GamepadButtons::RightThumbstick);
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return has(GamepadButtons::LeftShoulder);
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return has(GamepadButtons::RightShoulder);
        case SDL_GAMEPAD_BUTTON_DPAD_UP: return has(GamepadButtons::DPadUp);
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return has(GamepadButtons::DPadDown);
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return has(GamepadButtons::DPadLeft);
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return has(GamepadButtons::DPadRight);
        case SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1: return has(GamepadButtons::Paddle1);
        case SDL_GAMEPAD_BUTTON_LEFT_PADDLE1: return has(GamepadButtons::Paddle3);
        case SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2: return has(GamepadButtons::Paddle2);
        case SDL_GAMEPAD_BUTTON_LEFT_PADDLE2: return has(GamepadButtons::Paddle4);
        default: return false;
    }
}

int16_t SDL_GetGamepadAxis(SDL_Gamepad* pad, SDL_GamepadAxis axis) {
    GamepadReading r = Read(pad);
    switch (axis) {
        case SDL_GAMEPAD_AXIS_LEFTX: return Scale(r.LeftThumbstickX);
        case SDL_GAMEPAD_AXIS_LEFTY: return Scale(-r.LeftThumbstickY);  // SDL: down positive
        case SDL_GAMEPAD_AXIS_RIGHTX: return Scale(r.RightThumbstickX);
        case SDL_GAMEPAD_AXIS_RIGHTY: return Scale(-r.RightThumbstickY);
        case SDL_GAMEPAD_AXIS_LEFT_TRIGGER: return Scale(r.LeftTrigger);
        case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER: return Scale(r.RightTrigger);
        default: return 0;
    }
}

// the motors run until set again (ms 0), as input.cpp asks
bool SDL_RumbleGamepad(SDL_Gamepad* pad, uint16_t low, uint16_t high, uint32_t) {
    if (!pad || !pad->pad) return false;
    GamepadVibration v{};
    v.LeftMotor = low / 65535.0;
    v.RightMotor = high / 65535.0;
    pad->pad.Vibration(v);
    return true;
}

int SDL_GetNumGamepadTouchpadFingers(SDL_Gamepad*, int) { return 0; }
bool SDL_GetGamepadTouchpadFinger(SDL_Gamepad*, int, int, bool* down, float*, float*, float*) {
    if (down) *down = false;
    return false;
}
