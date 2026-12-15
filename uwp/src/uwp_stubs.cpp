// What the UWP build leaves out of the PC host, and the calls into it that remain:
//  - Direct3D 11 and Vulkan: Direct3D 12 is the console's renderer, either setting starts it
//  - AMD FSR 3: not built (its shaders compile at run time with DXC, which an app container cannot load)
//  - headset voice and the wideband voice link: SDL3 audio capture and Opus
//  - gyro aiming: SDL3 sensors
//  - SPIR-V shaders (Vulkan's, through DXC) and ImGui's Win32 backend: the frame's size and time come from here
//  - building the game code on the player's machine (game_code.cpp): the package carries SCDA.dll, built ahead
#include <windows.h>

#include <algorithm>

#include <chrono>
#include <memory>
#include <string>
#include <vector>

#include <imgui.h>

#include "app/app.h"
#include "audio/audio.h"
#include "core/gyro.h"
#include "core/log.h"
#include "gpu/backend.h"
#include "gpu/backend_common.h"
#include "gpu/fsr.h"
#include "uwp_platform.h"

namespace gpu {
std::unique_ptr<Backend> CreateD3D11Backend() { return CreateD3D12Backend(); }
std::unique_ptr<Backend> CreateVulkanBackend() { return CreateD3D12Backend(); }
Microsoft::WRL::ComPtr<ID3DBlob> CompileSpirv(const std::string&, const std::string&, const std::string&,
                                              std::string& errors) {
    errors = "no SPIR-V on Xbox";
    return nullptr;
}
}  // namespace gpu

// imgui_impl_win32's per-frame part, which d3d12.cpp calls: the output's size and the time since the last frame
void ImGui_ImplWin32_NewFrame() {
    using clock = std::chrono::steady_clock;
    static clock::time_point last = clock::now();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(float(uwp::WindowWidth()), float(uwp::WindowHeight()));
    clock::time_point now = clock::now();
    io.DeltaTime = std::max(std::chrono::duration<float>(now - last).count(), 1e-4f);
    last = now;
}

namespace fsr {
void Load() {}
void SetDevice(ID3D12Device*) {}
void SetDevice(VkDevice_T*, VkPhysicalDevice_T*, void*) {}
bool OnVulkan() { return false; }
void Shutdown() {}
bool Upscaling() { return false; }
Status UpscalingStatus() { return Status::NotSupported; }
const char* StatusNote(Status s) { return s == Status::Ready ? "" : "(NOT ON XBOX)"; }
bool Upscale(ID3D12GraphicsCommandList*, const Frame&) { return false; }
bool Upscale(VkCommandBuffer_T*, const Frame&) { return false; }
}  // namespace fsr

namespace audio {
std::vector<std::string> Microphones() { return {}; }
VoiceStream* OpenMicrophone(const std::string&, uint32_t, uint32_t) { return nullptr; }
VoiceStream* OpenSpeaker(uint32_t, uint32_t) { return nullptr; }
uint32_t Available(VoiceStream*) { return 0; }
uint32_t Read(VoiceStream*, void*, uint32_t) { return 0; }
uint32_t Queued(VoiceStream*) { return 0; }
void Write(VoiceStream*, const void*, uint32_t) {}
void Close(VoiceStream*) {}
void StartVoiceLink(const std::string&) {}
void StopVoiceLink() {}
void VoiceSent(uint32_t) {}
bool TakeVoiceLinkPacket(uint32_t, const uint8_t*, int) { return false; }
bool VoiceLinkHeard() { return false; }
void SetMicOpen(bool) {}
}  // namespace audio

namespace gyro {
Turn Take(const Settings&) { return {}; }
void StartCalibration() {}
bool Calibrating() { return false; }
}  // namespace gyro

namespace dispatch {
bool Load(const std::filesystem::path& dll);  // cpu/dispatch.cpp
}

namespace app {

// SCDA.dll, the recompiled code, ships in the package beside the executable
bool PrepareGameCode(const GameFiles&) {
    if (dispatch::Load(L"SCDA.dll")) return true;
    uwp::Message(L"SCDA.dll, the recompiled game code, is not in the package.", L"Splinter Cell: Double Agent");
    return false;
}

// no splash, relaunch handover or custom cursor on the console
bool OpenSplash() { return false; }
void SplashFirstFrame() {}
void CloseSplash() {}
bool StartHandover() { return false; }
bool HandingOver() { return false; }
void FinishHandover() {}
void* MenuCursor() { return nullptr; }

}  // namespace app

namespace uwp {
void Message(const wchar_t* text, const wchar_t* caption) {
    LOGE("%ls: %ls", caption ? caption : L"", text ? text : L"");
    OutputDebugStringW(text ? text : L"");
    OutputDebugStringW(L"\n");
}
}  // namespace uwp
