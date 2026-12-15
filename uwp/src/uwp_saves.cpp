// Save games to and from external storage (a USB drive). The game keeps its saves on its emulated hard disk in
// LocalState\hdd\E (UDATA: the saves, TDATA: the title's own data). The console has no folder picker and an app
// container cannot write a USB path directly, so the saves travel as one file the user names with the system file
// pickers: Export writes LocalState's saves into a .scdasave file, Import reads one back.
//
// An import is not applied while the game runs (it keeps its save files open): the file is checked, kept as
// LocalState\saves-import.scdasave, and the app restarts. ApplyPendingSaveImport, before the game boots, moves the
// current saves to hdd\E\saves-backup and unpacks the imported ones.
//
// .scdasave: "SCDASAV1", u32 file count, then per file u16 path length, the path (UTF-8, '/' separated, relative to
// E:, under UDATA/ or TDATA/), u64 size, the bytes. Little endian.
#include <windows.h>

#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Pickers.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.UI.Core.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include "core/log.h"
#include "uwp_platform.h"

using namespace winrt;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::Storage;
using namespace winrt::Windows::Storage::Pickers;
using namespace winrt::Windows::UI::Core;

namespace fs = std::filesystem;

namespace uwp {
namespace {

constexpr char kMagic[8] = {'S', 'C', 'D', 'A', 'S', 'A', 'V', '1'};
constexpr const char* kFolders[] = {"UDATA", "TDATA"};
constexpr uint64_t kMaxTotal = 512ull << 20;  // far more than the game's saves; a bad file stops here
constexpr wchar_t kTitle[] = L"Save games";

std::atomic<bool> g_busy{false};  // one export or import at a time
IAsyncOperation<StorageFile> g_pick{nullptr};  // kept alive until the picker completes

fs::path HardDisk() { return LocalState() / "hdd" / "E"; }
fs::path Pending() { return LocalState() / "saves-import.scdasave"; }

struct Entry {
    std::string path;  // relative to E:, '/' separated
    std::vector<uint8_t> data;
};

void Put(std::vector<uint8_t>& out, const void* p, size_t n) {
    auto b = static_cast<const uint8_t*>(p);
    out.insert(out.end(), b, b + n);
}

std::vector<uint8_t> Pack(const std::vector<Entry>& entries) {
    std::vector<uint8_t> out;
    Put(out, kMagic, sizeof(kMagic));
    uint32_t count = uint32_t(entries.size());
    Put(out, &count, 4);
    for (const Entry& e : entries) {
        uint16_t len = uint16_t(e.path.size());
        uint64_t size = e.data.size();
        Put(out, &len, 2);
        Put(out, e.path.data(), len);
        Put(out, &size, 8);
        Put(out, e.data.data(), e.data.size());
    }
    return out;
}

// a path the archive may hold: under UDATA/ or TDATA/, no way out of E:
bool SafePath(const std::string& p) {
    if (p.empty() || p.size() > 400 || p.front() == '/') return false;
    if (p.compare(0, 6, "UDATA/") != 0 && p.compare(0, 6, "TDATA/") != 0) return false;
    if (p.find_first_of("\\:") != std::string::npos) return false;
    size_t at = 0;
    while (at <= p.size()) {
        size_t end = p.find('/', at);
        if (end == std::string::npos) end = p.size();
        std::string part = p.substr(at, end - at);
        if (part.empty() || part == "." || part == "..") return false;
        at = end + 1;
    }
    return true;
}

bool Unpack(const uint8_t* p, size_t n, std::vector<Entry>& out, std::string& why) {
    size_t at = 0;
    auto take = [&](void* dst, size_t k) {
        if (n - at < k) return false;
        std::memcpy(dst, p + at, k);
        at += k;
        return true;
    };
    char magic[8];
    uint32_t count = 0;
    if (!take(magic, 8) || std::memcmp(magic, kMagic, 8) != 0 || !take(&count, 4)) {
        why = "not a save games file";
        return false;
    }
    uint64_t total = 0;
    for (uint32_t i = 0; i < count; i++) {
        uint16_t len = 0;
        uint64_t size = 0;
        Entry e;
        if (!take(&len, 2) || n - at < len) {
            why = "the file is cut short";
            return false;
        }
        e.path.assign(reinterpret_cast<const char*>(p + at), len);
        at += len;
        if (!take(&size, 8) || n - at < size || (total += size) > kMaxTotal) {
            why = "the file is cut short";
            return false;
        }
        if (!SafePath(e.path)) {
            why = "it names a file outside the save folders";
            return false;
        }
        e.data.assign(p + at, p + at + size);
        at += size;
        out.push_back(std::move(e));
    }
    if (out.empty()) {
        why = "it holds no saves";
        return false;
    }
    return true;
}

std::vector<Entry> Collect() {
    std::vector<Entry> out;
    fs::path root = HardDisk();
    for (const char* folder : kFolders) {
        std::error_code ec;
        if (!fs::is_directory(root / folder, ec)) continue;
        for (auto it = fs::recursive_directory_iterator(root / folder, ec); !ec && it != fs::recursive_directory_iterator();
             it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            Entry e;
            std::u8string rel = fs::relative(it->path(), root, ec).generic_u8string();
            e.path.assign(rel.begin(), rel.end());
            std::ifstream in(it->path(), std::ios::binary);
            e.data.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
            if (in.bad() || !SafePath(e.path)) continue;
            out.push_back(std::move(e));
        }
    }
    return out;
}

std::wstring Wide(const std::string& s) { return std::wstring(s.begin(), s.end()); }

void Say(const std::wstring& text) { Choose(text, kTitle, {L"OK"}); }

// the picker starts on the UI thread; its file is handled on a thread of its own, which may wait and show dialogs
void Pick(IAsyncOperation<StorageFile> (*start)(), void (*handle)(StorageFile)) {
    auto dispatcher = Dispatcher();
    if (!dispatcher || g_busy.exchange(true)) return;
    dispatcher.RunAsync(CoreDispatcherPriority::Normal, [=] {
        try {
            g_pick = start();
            g_pick.Completed([=](IAsyncOperation<StorageFile> const& op, AsyncStatus status) {
                StorageFile file{nullptr};
                if (status == AsyncStatus::Completed) file = op.GetResults();
                g_pick = nullptr;
                if (!file) {
                    g_busy = false;
                    return;
                }
                std::thread([=] {
                    winrt::init_apartment();  // a new thread: the multithreaded apartment, where .get() may wait
                    try {
                        handle(file);
                    } catch (winrt::hresult_error const& e) {
                        LOGE("saves: %ls", e.message().c_str());
                        Say(L"The save games could not be copied: " + std::wstring(e.message()));
                    }
                    g_busy = false;
                }).detach();
            });
        } catch (winrt::hresult_error const& e) {
            g_pick = nullptr;
            g_busy = false;
            LOGE("saves: file picker: %ls", e.message().c_str());
        }
    });
}

IAsyncOperation<StorageFile> StartExport() {
    FileSavePicker picker;
    picker.SuggestedStartLocation(PickerLocationId::ComputerFolder);
    picker.FileTypeChoices().Insert(L"SCDA save games", single_threaded_vector<hstring>({L".scdasave"}));
    wchar_t name[64];
    std::time_t now = std::time(nullptr);
    std::tm tm{};
    localtime_s(&tm, &now);
    std::wcsftime(name, std::size(name), L"SCDA saves %Y-%m-%d %H%M", &tm);
    picker.SuggestedFileName(name);
    return picker.PickSaveFileAsync();
}

void Export(StorageFile file) {
    std::vector<Entry> entries = Collect();
    if (entries.empty()) {
        Say(L"There are no save games on this console yet.");
        return;
    }
    std::vector<uint8_t> bytes = Pack(entries);
    FileIO::WriteBytesAsync(file, array_view<const uint8_t>(bytes)).get();
    LOGR("saves: %zu files exported to %ls", entries.size(), file.Path().c_str());
    Say(L"Saved " + std::to_wstring(entries.size()) + L" files to " + std::wstring(file.Name()) + L".");
}

IAsyncOperation<StorageFile> StartImport() {
    FileOpenPicker picker;
    picker.ViewMode(PickerViewMode::List);
    picker.SuggestedStartLocation(PickerLocationId::ComputerFolder);
    picker.FileTypeFilter().Append(L".scdasave");
    return picker.PickSingleFileAsync();
}

void Import(StorageFile file) {
    auto buffer = FileIO::ReadBufferAsync(file).get();
    std::vector<Entry> entries;
    std::string why;
    if (!Unpack(buffer.data(), buffer.Length(), entries, why)) {
        LOGE("saves: %ls: %s", file.Name().c_str(), why.c_str());
        Say(std::wstring(file.Name()) + L" cannot be imported: " + Wide(why) + L".");
        return;
    }
    int answer = Choose(L"Replace the save games on this console with the " + std::to_wstring(entries.size()) +
                            L" files in " + std::wstring(file.Name()) +
                            L"? The current ones are kept in a backup folder. The game restarts.",
                        kTitle, {L"Replace and restart", L"Cancel"});
    if (answer != 0) return;
    {
        std::ofstream out(Pending(), std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(buffer.data()), std::streamsize(buffer.Length()));
        if (!out) {
            Say(L"The save games could not be stored for the restart.");
            return;
        }
    }
    LOGR("saves: %zu files from %ls, applied at the restart", entries.size(), file.Name().c_str());
    RunOnUi([] { RestartNow(); });
}

}  // namespace

void ExportSaves() { Pick(StartExport, Export); }
void ImportSaves() { Pick(StartImport, Import); }

void ApplyPendingSaveImport() {
    std::error_code ec;
    fs::path pending = Pending();
    if (!fs::exists(pending, ec)) return;
    std::ifstream in(pending, std::ios::binary);
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();
    std::vector<Entry> entries;
    std::string why;
    if (!Unpack(bytes.data(), bytes.size(), entries, why)) {
        LOGE("saves: the import waiting for this start is unusable: %s", why.c_str());
        fs::remove(pending, ec);
        return;
    }
    fs::path root = HardDisk(), backup = root / "saves-backup";
    fs::remove_all(backup, ec);
    fs::create_directories(backup, ec);
    for (const char* folder : kFolders)
        if (fs::exists(root / folder, ec)) fs::rename(root / folder, backup / folder, ec);
    size_t written = 0;
    for (const Entry& e : entries) {
        fs::path dst = root / fs::path(std::u8string(e.path.begin(), e.path.end()));
        fs::create_directories(dst.parent_path(), ec);
        std::ofstream out(dst, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(e.data.data()), std::streamsize(e.data.size()));
        if (out) written++;
    }
    fs::remove(pending, ec);
    LOGR("saves: imported %zu of %zu files, the previous saves are in hdd\\E\\saves-backup", written, entries.size());
}

}  // namespace uwp
