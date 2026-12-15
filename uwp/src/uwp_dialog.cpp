// On-screen messages for the console: a system MessageDialog (works with a controller) in place of MessageBox, and
// the choices the app offers when it cannot start (uwp_main.cpp). During startup the host's own MessageBox calls are
// only logged and kept, so the app shows one dialog with what to do next rather than one per message.
#include <windows.h>

#include <winrt/base.h>
#include <winrt/Windows.ApplicationModel.Core.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.Popups.h>

#include <atomic>
#include <chrono>
#include <future>
#include <memory>
#include <mutex>
#include <thread>

#include "core/log.h"
#include "uwp_platform.h"

using namespace winrt;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::UI::Core;
using namespace winrt::Windows::UI::Popups;

namespace uwp {
namespace {

std::atomic<bool> g_quiet{false};
std::mutex g_showing;  // one dialog at a time: a second ShowAsync while one is up fails

template <typename Op>
auto Wait(Op const& op) {
    auto window = CoreWindow::GetForCurrentThread();
    while (op.Status() == AsyncStatus::Started) {
        if (window) window.Dispatcher().ProcessEvents(CoreProcessEventsOption::ProcessAllIfPresent);
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
    return op.GetResults();
}

MessageDialog Make(const std::wstring& text, const std::wstring& title, const std::vector<std::wstring>& options) {
    MessageDialog dialog(text, title);
    for (size_t i = 0; i < options.size(); i++)
        dialog.Commands().Append(UICommand(options[i], nullptr, box_value(int32_t(i))));
    dialog.DefaultCommandIndex(0);
    dialog.CancelCommandIndex(uint32_t(options.size() - 1));  // B: the last choice
    return dialog;
}

int Index(IUICommand const& command, size_t count) {
    if (!command) return int(count) - 1;
    return unbox_value_or<int32_t>(command.Id(), int32_t(count) - 1);
}

}  // namespace

void QuietMessages(bool quiet) { g_quiet = quiet; }

int Choose(const std::wstring& text, const std::wstring& title, const std::vector<std::wstring>& options) {
    if (options.empty()) return -1;
    std::unique_lock<std::mutex> one(g_showing, std::try_to_lock);
    if (!one) return int(options.size()) - 1;  // another dialog is up: its answer stands for this one too
    try {
        if (CoreWindow::GetForCurrentThread()) return Index(Wait(Make(text, title, options).ShowAsync()), options.size());
        // from another thread (a game or renderer thread): shown on the UI thread, this one waits for the answer
        auto dispatcher = Dispatcher();
        if (!dispatcher) return int(options.size()) - 1;
        auto answer = std::make_shared<std::promise<int>>();
        auto result = answer->get_future();
        dispatcher.RunAsync(CoreDispatcherPriority::Normal, [=] {
            try {
                Make(text, title, options).ShowAsync().Completed(
                    [=](IAsyncOperation<IUICommand> const& op, AsyncStatus status) {
                        answer->set_value(status == AsyncStatus::Completed ? Index(op.GetResults(), options.size())
                                                                           : int(options.size()) - 1);
                    });
            } catch (winrt::hresult_error const& e) {
                LOGE("dialog: %ls", e.message().c_str());
                answer->set_value(int(options.size()) - 1);
            }
        });
        return result.get();
    } catch (winrt::hresult_error const& e) {
        LOGE("dialog: %ls", e.message().c_str());
        return int(options.size()) - 1;
    }
}

void Message(const wchar_t* text, const wchar_t* caption) {
    LOGE("%ls: %ls", caption ? caption : L"", text ? text : L"");
    OutputDebugStringW(text ? text : L"");
    OutputDebugStringW(L"\n");
    if (g_quiet) return;  // startup: uwp_main.cpp says why it stopped, with this as the reason
    Choose(text ? text : L"", caption ? caption : L"", {L"OK"});
}

extern "C" IMAGE_DOS_HEADER __ImageBase;  // this executable's own base, from the linker

namespace {
LONG CALLBACK CrashLog(EXCEPTION_POINTERS* e) {
    const DWORD code = e->ExceptionRecord->ExceptionCode;
    // the fatal kinds only: C++ throws and debugger notices go on as they would
    switch (code) {
        case EXCEPTION_ACCESS_VIOLATION:
        case EXCEPTION_ILLEGAL_INSTRUCTION:
        case EXCEPTION_PRIV_INSTRUCTION:
        case EXCEPTION_INT_DIVIDE_BY_ZERO:
        case EXCEPTION_STACK_OVERFLOW:
        case EXCEPTION_IN_PAGE_ERROR:
        case 0xC0000374:  // STATUS_HEAP_CORRUPTION
            break;
        default: return EXCEPTION_CONTINUE_SEARCH;
    }
    static std::atomic<int> logged{0};
    if (logged.fetch_add(1) >= 4) return EXCEPTION_CONTINUE_SEARCH;
    auto at = reinterpret_cast<uintptr_t>(e->ExceptionRecord->ExceptionAddress);
    MEMORY_BASIC_INFORMATION mbi{};
    uintptr_t base = VirtualQuery(reinterpret_cast<void*>(at), &mbi, sizeof(mbi)) && mbi.Type == MEM_IMAGE
                         ? reinterpret_cast<uintptr_t>(mbi.AllocationBase)
                         : 0;
    const char* module = !base ? "?" : base == reinterpret_cast<uintptr_t>(&__ImageBase) ? "SCDA.exe" : "a DLL";
    LOGE("crash: exception %08lx at %p (%s+%llx), access %llx of %llx", code, reinterpret_cast<void*>(at), module,
         (unsigned long long)(base ? at - base : 0),
         (unsigned long long)(e->ExceptionRecord->NumberParameters > 0 ? e->ExceptionRecord->ExceptionInformation[0] : 0),
         (unsigned long long)(e->ExceptionRecord->NumberParameters > 1 ? e->ExceptionRecord->ExceptionInformation[1] : 0));
    LOGE("crash: rip %llx rsp %llx rax %llx rcx %llx rdx %llx", (unsigned long long)e->ContextRecord->Rip,
         (unsigned long long)e->ContextRecord->Rsp, (unsigned long long)e->ContextRecord->Rax,
         (unsigned long long)e->ContextRecord->Rcx, (unsigned long long)e->ContextRecord->Rdx);
    logx::Flush();
    return EXCEPTION_CONTINUE_SEARCH;
}
}  // namespace

// AddVectoredExceptionHandler is not declared for apps (WINAPI_FAMILY_APP) though the system has it: looked up in
// the module that serves GetLastError (kernelbase or kernel32), without it no crash lines, nothing else changes
void InstallCrashLog() {
    MEMORY_BASIC_INFORMATION mbi{};
    if (!VirtualQuery(reinterpret_cast<void*>(&GetLastError), &mbi, sizeof(mbi)) || mbi.Type != MEM_IMAGE) return;
    using Add = PVOID(WINAPI*)(ULONG, LONG(CALLBACK*)(EXCEPTION_POINTERS*));
    auto add = reinterpret_cast<Add>(
        reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(mbi.AllocationBase), "AddVectoredExceptionHandler")));
    if (add && add(0, CrashLog)) LOGR("Crash log: on");
    else LOGR("Crash log: not available");
}

void RunOnUi(const std::function<void()>& fn) {
    auto dispatcher = Dispatcher();
    if (!dispatcher || CoreWindow::GetForCurrentThread()) {
        fn();
        return;
    }
    std::promise<void> done;
    dispatcher.RunAsync(CoreDispatcherPriority::High, [&] {
        fn();
        done.set_value();
    });
    done.get_future().wait();
}

bool RestartNow() {
    logx::Flush();
    try {
        using winrt::Windows::ApplicationModel::Core::AppRestartFailureReason;
        auto reason = Wait(winrt::Windows::ApplicationModel::Core::CoreApplication::RequestRestartAsync(L""));
        // granted: the system ends this process shortly
        if (reason == AppRestartFailureReason::RestartPending)
            for (;;) {
                if (auto w = CoreWindow::GetForCurrentThread())
                    w.Dispatcher().ProcessEvents(CoreProcessEventsOption::ProcessAllIfPresent);
                std::this_thread::sleep_for(std::chrono::milliseconds(16));
            }
        LOGE("restart refused (%d)", int(reason));
    } catch (winrt::hresult_error const& e) {
        LOGE("restart: %ls", e.message().c_str());
    }
    return false;
}

}  // namespace uwp
