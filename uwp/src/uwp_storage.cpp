// The game's disc image chosen with the system file picker, for an .iso outside the app's folders (a USB drive).
//
// An app container cannot open such a path with CreateFile, but the picker grants this app the file, and the
// FutureAccessList keeps that grant across launches. kernel::Disc gets a Win32 handle to it through
// IStorageItemHandleAccess and reads it as it reads any image. LocalState\assets still comes first (app::FindGame).
#include <windows.h>
#include <unknwn.h>

#include <winrt/base.h>
#include <winrt/Windows.ApplicationModel.Core.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.AccessCache.h>
#include <winrt/Windows.Storage.Pickers.h>
#include <winrt/Windows.UI.Core.h>

#include <chrono>
#include <thread>

#include "core/log.h"
#include "uwp_platform.h"

using namespace winrt;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::Storage;
using namespace winrt::Windows::Storage::AccessCache;
using namespace winrt::Windows::Storage::Pickers;
using namespace winrt::Windows::UI::Core;

// IStorageItemHandleAccess from windowsstoragecom.h (SDK 26100), declared here because that header pulls in
// shobjidl_core.h, which does not compile for WINAPI_FAMILY_APP. The enums are 32-bit (v1_enum).
struct __declspec(uuid("5CA296B2-2C25-4D22-B785-B885C8201E6A")) __declspec(novtable) ScdaStorageItemHandleAccess
    : ::IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Create(DWORD access, DWORD sharing, DWORD options, ::IUnknown* oplock_handler,
                                             HANDLE* handle) = 0;
};
constexpr DWORD kHaoRead = 0x120089;       // HAO_READ
constexpr DWORD kHsoShareRead = 0x1;       // HSO_SHARE_READ
constexpr DWORD kHoOverlapped = 0x40000000;  // HO_OVERLAPPED

namespace uwp {
namespace {

constexpr wchar_t kToken[] = L"scda-iso";  // the picked image in the FutureAccessList
StorageFile g_iso{nullptr};
std::filesystem::path g_iso_path;
CoreDispatcher g_dispatcher{nullptr};
IAsyncOperation<StorageFile> g_pick{nullptr};  // the menu's picker, kept alive until it completes
IAsyncOperation<winrt::Windows::ApplicationModel::Core::AppRestartFailureReason> g_restart{nullptr};

// on the UI thread, which must not block: let the window's events run until the operation ends
template <typename Op>
auto Wait(Op const& op) {
    auto window = CoreWindow::GetForCurrentThread();
    while (op.Status() == AsyncStatus::Started) {
        if (window) window.Dispatcher().ProcessEvents(CoreProcessEventsOption::ProcessAllIfPresent);
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
    return op.GetResults();  // throws the operation's error
}

void Keep(StorageFile const& file) {
    g_iso = file;
    g_iso_path = file.Path().empty() ? std::filesystem::path(std::wstring_view(file.Name()))
                                     : std::filesystem::path(std::wstring_view(file.Path()));
    StorageApplicationPermissions::FutureAccessList().AddOrReplace(kToken, file);
    LOGR("Game: picked %ls", g_iso_path.c_str());
}

FileOpenPicker MakePicker() {
    FileOpenPicker picker;
    picker.ViewMode(PickerViewMode::List);
    picker.SuggestedStartLocation(PickerLocationId::ComputerFolder);
    picker.FileTypeFilter().Append(L".iso");
    return picker;
}

}  // namespace

void SetDispatcher(CoreDispatcher const& dispatcher) { g_dispatcher = dispatcher; }
CoreDispatcher Dispatcher() { return g_dispatcher; }

std::filesystem::path PickedIso() {
    if (g_iso) return g_iso_path;
    try {
        auto list = StorageApplicationPermissions::FutureAccessList();
        if (!list.ContainsItem(kToken)) return {};
        StorageFile file = Wait(list.GetFileAsync(kToken));
        g_iso = file;
        g_iso_path = file.Path().empty() ? std::filesystem::path(std::wstring_view(file.Name()))
                                         : std::filesystem::path(std::wstring_view(file.Path()));
    } catch (winrt::hresult_error const& e) {
        // a USB drive that is not plugged in: the entry stays for the next launch, the picker asks meanwhile
        LOGR("Game: the picked disc image is not available: %ls", e.message().c_str());
        return {};
    }
    return g_iso_path;
}

bool PickIso() {
    try {
        StorageFile file = Wait(MakePicker().PickSingleFileAsync());
        if (!file) {
            LOGR("Game: no disc image picked");
            return false;
        }
        Keep(file);
        return true;
    } catch (winrt::hresult_error const& e) {
        LOGE("game: file picker: %ls", e.message().c_str());
        return false;
    }
}

void ChooseIso() {
    if (!g_dispatcher || g_pick) return;
    // the picker must start on the UI thread; the menu draws on the renderer's
    g_dispatcher.RunAsync(CoreDispatcherPriority::Normal, [] {
        try {
            g_pick = MakePicker().PickSingleFileAsync();
            g_pick.Completed([](IAsyncOperation<StorageFile> const& op, AsyncStatus status) {
                StorageFile file{nullptr};
                if (status == AsyncStatus::Completed) file = op.GetResults();
                g_pick = nullptr;
                if (!file) return;
                Keep(file);
                // a fresh start loads the new image; the game running now keeps its own until then
                logx::Flush();
                g_restart = winrt::Windows::ApplicationModel::Core::CoreApplication::RequestRestartAsync(L"");
                g_restart.Completed([](auto const& r, AsyncStatus) {
                    auto reason = r.GetResults();
                    if (reason != winrt::Windows::ApplicationModel::Core::AppRestartFailureReason::RestartPending)
                        LOGE("game: restart after picking refused (%d), restart the app", int(reason));
                });
            });
        } catch (winrt::hresult_error const& e) {
            g_pick = nullptr;
            LOGE("game: file picker: %ls", e.message().c_str());
        }
    });
}

void* OpenPickedIso(const std::filesystem::path& path) {
    if (!g_iso || path != g_iso_path) return INVALID_HANDLE_VALUE;
    ScdaStorageItemHandleAccess* access = nullptr;
    HRESULT hr = static_cast<::IUnknown*>(winrt::get_abi(g_iso))
                     ->QueryInterface(__uuidof(ScdaStorageItemHandleAccess), reinterpret_cast<void**>(&access));
    if (FAILED(hr) || !access) {
        LOGE("game: %ls: no handle access (0x%08x)", path.c_str(), unsigned(hr));
        return INVALID_HANDLE_VALUE;
    }
    HANDLE h = INVALID_HANDLE_VALUE;
    hr = access->Create(kHaoRead, kHsoShareRead, kHoOverlapped, nullptr, &h);
    access->Release();
    if (FAILED(hr) || !h) {
        LOGE("game: %ls: cannot open (0x%08x)", path.c_str(), unsigned(hr));
        return INVALID_HANDLE_VALUE;
    }
    return h;
}

}  // namespace uwp
