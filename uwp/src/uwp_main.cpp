// UWP entry point and the app:: window functions for Xbox Dev Mode, in place of src/app/main.cpp, splash.cpp,
// handover.cpp and cursor.cpp (Win32 windows, display modes and cursors do not exist in an app container).
//
// CoreApplication makes the CoreWindow. kernel::Boot starts the guest threads and the renderer, which presents
// through a swap chain made for this CoreWindow (gpu/d3d12.cpp under SCDA_UWP); Run() then dispatches the window's
// events until it closes. What sat beside the exe on PC (assets, logs, hdd, scda.toml) is in the app's LocalState.
#include <windows.h>

#include <winrt/base.h>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.ApplicationModel.Activation.h>
#include <winrt/Windows.ApplicationModel.Core.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Display.h>
#include <winrt/Windows.Graphics.Display.Core.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.UI.Core.h>

#include <atomic>
#include <chrono>
#include <cwchar>
#include <string>
#include <cmath>
#include <filesystem>
#include <string_view>
#include <thread>

#include <imgui.h>

#include "app/app.h"
#include "core/input.h"
#include "core/log.h"
#include "gpu/backend.h"
#include "image_symbols.h"
#include "kernel/kernel.h"
#include "uwp_platform.h"

using namespace winrt;
using namespace winrt::Windows::ApplicationModel;
using namespace winrt::Windows::ApplicationModel::Activation;
using namespace winrt::Windows::ApplicationModel::Core;
using namespace winrt::Windows::Graphics::Display;
using namespace winrt::Windows::UI::Core;

namespace uwp {
namespace {
CoreWindow g_window{nullptr};
std::atomic<bool> g_close{false};
std::atomic<uint32_t> g_width{1920}, g_height{1080}, g_refresh{60};
std::wstring g_command_line = L"SCDA.exe";  // set at activation, before Run starts the game

// the TV's mode where there is one (the console), else the window's bounds in raw pixels
void Measure(float view_w, float view_h) {
    try {
        if (auto hdmi = winrt::Windows::Graphics::Display::Core::HdmiDisplayInformation::GetForCurrentView()) {
            if (auto mode = hdmi.GetCurrentDisplayMode()) {
                g_width = mode.ResolutionWidthInRawPixels();
                g_height = mode.ResolutionHeightInRawPixels();
                g_refresh = uint32_t(std::lround(mode.RefreshRate()));
                return;
            }
        }
    } catch (...) {
    }
    double scale = 1.0;
    try {
        scale = DisplayInformation::GetForCurrentView().RawPixelsPerViewPixel();
    } catch (...) {
    }
    g_width = uint32_t(std::lround(view_w * scale));
    g_height = uint32_t(std::lround(view_h * scale));
}
}  // namespace

const wchar_t* CommandLine() { return g_command_line.c_str(); }

void Restart(const std::wstring& args) {
    LOGR("Relaunch: restarting the app (%ls)", args.c_str());
    logx::Flush();
    // from a guest thread, which has no COM apartment: the request goes from a multithreaded one of its own
    AppRestartFailureReason r = AppRestartFailureReason::Other;
    std::thread([&] {
        try {
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
            r = CoreApplication::RequestRestartAsync(args).get();
        } catch (winrt::hresult_error const& e) {
            LOGE("relaunch: %ls", e.message().c_str());
        }
    }).join();
    // a granted restart ends this process; RestartPending means one is already on its way
    if (r == AppRestartFailureReason::RestartPending)
        for (;;) std::this_thread::sleep_for(std::chrono::seconds(1));
    LOGE("relaunch: restart refused (%d)", int(r));
}

void* CoreWindowAbi() { return g_window ? winrt::get_abi(g_window) : nullptr; }
uint32_t WindowWidth() { return g_width.load(); }
uint32_t WindowHeight() { return g_height.load(); }

std::filesystem::path LocalState() {
    static const std::filesystem::path p =
        std::wstring_view(winrt::Windows::Storage::ApplicationData::Current().LocalFolder().Path());
    return p;
}

std::filesystem::path PackageDir() {
    static const std::filesystem::path p =
        std::wstring_view(winrt::Windows::ApplicationModel::Package::Current().InstalledLocation().Path());
    return p;
}
}  // namespace uwp

namespace app {

std::filesystem::path ExeDir() { return uwp::LocalState(); }
int Instance() { return 0; }
void* Window() { return uwp::CoreWindowAbi(); }

std::recursive_mutex& UiLock() {
    static std::recursive_mutex m;
    return m;
}

// the TV's mode is the console's own: nothing to apply, but the renderer resizes on this count
void ApplyDisplay() { g_display_applied++; }
void OpenGameWindow(bool apply) {
    if (apply) ApplyDisplay();
}

void Pace() {
    using clock = std::chrono::steady_clock;
    static clock::time_point next = clock::now();
    uint32_t cap = Get().fps_cap;
    if (cap == kFpsCapRefresh) cap = uwp::g_refresh.load();
    if (std::string_view(IMAGE_XBE) == "sc4_adv.xbe" && cap > kVersusMaxFps) cap = kVersusMaxFps;
    auto now = clock::now();
    if (!cap) {
        next = now;
        return;
    }
    auto period = std::chrono::nanoseconds(1000000000ull / cap);
    next += period;
    if (next < now - period) next = now;
    while (clock::now() + std::chrono::milliseconds(2) < next) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    while (clock::now() < next) std::this_thread::yield();
}

}  // namespace app

namespace {

struct App : implements<App, IFrameworkViewSource, IFrameworkView> {
    IFrameworkView CreateView() { return *this; }

    void Initialize(CoreApplicationView const& view) {
        // a restart (kernel::Relaunch) comes back as a launch with its arguments
        view.Activated([](auto&&, IActivatedEventArgs const& args) {
            if (auto launch = args.try_as<ILaunchActivatedEventArgs>(); launch && !launch.Arguments().empty())
                uwp::g_command_line = L"SCDA.exe " + std::wstring(launch.Arguments());
            CoreWindow::GetForCurrentThread().Activate();
        });
    }

    void SetWindow(CoreWindow const& window) {
        uwp::g_window = window;
        uwp::Measure(window.Bounds().Width, window.Bounds().Height);
        window.Closed([](auto&&, auto&&) { uwp::g_close = true; });
        window.SizeChanged([](auto&&, WindowSizeChangedEventArgs const& a) {
            uwp::Measure(a.Size().Width, a.Size().Height);
            app::ApplyDisplay();
        });
        // B and the View button belong to the game, not to back navigation
        SystemNavigationManager::GetForCurrentView().BackRequested(
            [](auto&&, BackRequestedEventArgs const& a) { a.Handled(true); });
        uwp::AttachInput(window);
        uwp::SetDispatcher(window.Dispatcher());
    }

    void Load(hstring const&) {}

    void Run() {
        CoreWindow window = CoreWindow::GetForCurrentThread();
        window.Activate();

        // one log a session: a relaunch into a mission carries on its predecessor's
        bool relaunched = std::wcsstr(uwp::CommandLine(), L"--relaunched") != nullptr;
        logx::Init((app::ExeDir() / "logs").string(), "scda", relaunched);
        uwp::InstallCrashLog();
        app::Load();
        if (relaunched) LOGR("Relaunched");
        else app::LogSystem();

        // Startup failures stay on screen as a dialog that says why and offers the way on: pick an ISO, retry (a
        // fresh start, as a failed start may have left threads and memory behind) or exit. Nothing restarts by itself.
        uwp::QuietMessages(true);
        const std::wstring title = L"Splinter Cell: Double Agent";
        auto reason = [] {
            std::string e = logx::LastError();
            return std::wstring(e.begin(), e.end());
        };
        std::wstring log_hint = L"\n\nLog: LocalState\\logs\\" + std::filesystem::path(logx::Path()).filename().wstring() +
                                L" (Device Portal, File explorer, LocalAppData).";
        auto stopped = [&](const std::wstring& what) {
            int c = uwp::Choose(what + L"\n\n" + reason() + log_hint, title, {L"Retry", L"Pick ISO", L"Exit"});
            if (c == 1) uwp::PickIso();
            if (c == 0 || c == 1) uwp::RestartNow();
            logx::Flush();
        };

        // no game in LocalState\assets and no image picked before (or its USB drive is out)
        app::GameFiles game;
        while (!app::FindGame(game)) {
            int c = uwp::Choose(L"No game found.\n\nPick the disc image (.iso), on a USB drive for example. It is "
                                L"remembered for the next starts.\n\nOr put the game in LocalState\\assets: the .iso, or "
                                L"default.xbe with the Default and Media folders.",
                                title, {L"Pick ISO", L"Exit"});
            if (c != 0) {
                logx::Flush();
                return;
            }
            uwp::PickIso();  // cancelled: this dialog again
        }
        if (!app::PrepareGameCode(game)) return stopped(L"The game code could not be loaded.");

        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
        io.DisplaySize = ImVec2(float(uwp::WindowWidth()), float(uwp::WindowHeight()));

        input::Init(app::Window());
        input::LoadBindings();
        app::ApplyDisplay();
        uwp::ApplyPendingSaveImport();
        if (!kernel::Boot(std::move(game.xbe), IMAGE_XBE, game.dir.string(), (app::ExeDir() / "hdd").string()))
            return stopped(L"The game failed to start.");
        uwp::QuietMessages(false);  // from here a message is a dialog of its own

        while (!uwp::g_close.load()) window.Dispatcher().ProcessEvents(CoreProcessEventsOption::ProcessOneAndAllPending);
        gpu::SavePipelineCache();
        logx::Flush();
        kernel::Shutdown(0);
    }

    void Uninitialize() {}
};

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    winrt::init_apartment();
    CoreApplication::Run(make<App>());
    return 0;
}
