// The performance overlay's memory figure: what the console counts against this app, and its limit.
#include <windows.h>

#include <winrt/base.h>
#include <winrt/Windows.System.h>

#include <cstdint>

#include "uwp_platform.h"

namespace uwp {

bool AppMemory(uint64_t& used, uint64_t& limit) {
    try {
        using winrt::Windows::System::MemoryManager;
        used = MemoryManager::AppMemoryUsage();
        limit = MemoryManager::AppMemoryUsageLimit();
        return true;
    } catch (winrt::hresult_error const&) {
        return false;
    }
}

}  // namespace uwp
