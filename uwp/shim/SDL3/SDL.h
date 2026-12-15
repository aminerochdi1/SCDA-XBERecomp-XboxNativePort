// The slice of SDL3's gamepad API that src/core/input.cpp uses, over Windows.Gaming.Input (uwp/src/uwp_gamepad.cpp).
// SDL3 has no UWP target, so the UWP build finds this header in place of SDL's. Names, values and semantics follow
// SDL 3.4's public headers for what is here; anything else is absent.
#pragma once
#include <cstdint>

using SDL_JoystickID = uint32_t;
struct SDL_Gamepad;

enum SDL_GamepadButton {
    SDL_GAMEPAD_BUTTON_INVALID = -1,
    SDL_GAMEPAD_BUTTON_SOUTH,
    SDL_GAMEPAD_BUTTON_EAST,
    SDL_GAMEPAD_BUTTON_WEST,
    SDL_GAMEPAD_BUTTON_NORTH,
    SDL_GAMEPAD_BUTTON_BACK,
    SDL_GAMEPAD_BUTTON_GUIDE,
    SDL_GAMEPAD_BUTTON_START,
    SDL_GAMEPAD_BUTTON_LEFT_STICK,
    SDL_GAMEPAD_BUTTON_RIGHT_STICK,
    SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,
    SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
    SDL_GAMEPAD_BUTTON_DPAD_UP,
    SDL_GAMEPAD_BUTTON_DPAD_DOWN,
    SDL_GAMEPAD_BUTTON_DPAD_LEFT,
    SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
    SDL_GAMEPAD_BUTTON_MISC1,
    SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1,
    SDL_GAMEPAD_BUTTON_LEFT_PADDLE1,
    SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2,
    SDL_GAMEPAD_BUTTON_LEFT_PADDLE2,
    SDL_GAMEPAD_BUTTON_TOUCHPAD,
    SDL_GAMEPAD_BUTTON_COUNT = 26
};

enum SDL_GamepadAxis {
    SDL_GAMEPAD_AXIS_INVALID = -1,
    SDL_GAMEPAD_AXIS_LEFTX,
    SDL_GAMEPAD_AXIS_LEFTY,
    SDL_GAMEPAD_AXIS_RIGHTX,
    SDL_GAMEPAD_AXIS_RIGHTY,
    SDL_GAMEPAD_AXIS_LEFT_TRIGGER,
    SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,
    SDL_GAMEPAD_AXIS_COUNT
};

enum SDL_EventType : uint32_t {
    SDL_EVENT_FIRST = 0,
    SDL_EVENT_GAMEPAD_ADDED = 0x653,
    SDL_EVENT_GAMEPAD_REMOVED,
    SDL_EVENT_LAST = 0xFFFF
};
enum SDL_EventAction { SDL_ADDEVENT, SDL_PEEKEVENT, SDL_GETEVENT };

struct SDL_GamepadDeviceEvent {
    uint32_t type;
    uint32_t reserved;
    uint64_t timestamp;
    SDL_JoystickID which;
};
union SDL_Event {
    uint32_t type;
    SDL_GamepadDeviceEvent gdevice;
    uint8_t padding[128];
};

constexpr uint32_t SDL_INIT_GAMEPAD = 0x00002000u;
#define SDL_HINT_JOYSTICK_THREAD "SDL_JOYSTICK_THREAD"
#define SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS "SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS"
#define SDL_HINT_JOYSTICK_WGI "SDL_JOYSTICK_WGI"
#define SDL_HINT_JOYSTICK_RAWINPUT "SDL_JOYSTICK_RAWINPUT"
#define SDL_HINT_XINPUT_ENABLED "SDL_XINPUT_ENABLED"
#define SDL_HINT_JOYSTICK_DIRECTINPUT "SDL_JOYSTICK_DIRECTINPUT"

#define SDL_VERSIONNUM_MAJOR(v) ((v) / 1000000)
#define SDL_VERSIONNUM_MINOR(v) (((v) / 1000) % 1000)
#define SDL_VERSIONNUM_MICRO(v) ((v) % 1000)

bool SDL_Init(uint32_t flags);
bool SDL_SetHint(const char* name, const char* value);
int SDL_GetVersion();  // what stands in: Windows.Gaming.Input, reported as 0.0.0
const char* SDL_GetError();
void SDL_free(void* p);

void SDL_PumpEvents();
int SDL_PeepEvents(SDL_Event* events, int count, SDL_EventAction action, uint32_t min_type, uint32_t max_type);

SDL_JoystickID* SDL_GetGamepads(int* count);  // SDL_free it
SDL_Gamepad* SDL_OpenGamepad(SDL_JoystickID id);
void SDL_CloseGamepad(SDL_Gamepad* pad);
SDL_JoystickID SDL_GetGamepadID(SDL_Gamepad* pad);
const char* SDL_GetGamepadName(SDL_Gamepad* pad);
bool SDL_GetGamepadButton(SDL_Gamepad* pad, SDL_GamepadButton button);
int16_t SDL_GetGamepadAxis(SDL_Gamepad* pad, SDL_GamepadAxis axis);  // sticks -32768..32767 down positive, triggers 0..32767
bool SDL_RumbleGamepad(SDL_Gamepad* pad, uint16_t low, uint16_t high, uint32_t ms);
int SDL_GetNumGamepadTouchpadFingers(SDL_Gamepad* pad, int touchpad);
bool SDL_GetGamepadTouchpadFinger(SDL_Gamepad* pad, int touchpad, int finger, bool* down, float* x, float* y,
                                  float* pressure);
