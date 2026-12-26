// Decorate the native pause-map cursor caption only. The blip name, sidebar, radar and
// waypoint keep their single-line label. See docs/ENGINE-ADDRESSES.md for the call site.
#include "map_tooltip.h"
#include "map_hooks.h"
#include "native_blip_names.h"

#include <windows.h>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>

namespace map_tooltip {
namespace {
using Caption = void (*)(void*, const char*, uint32_t);
using Resolve = const char* (*)(const char*, uint32_t);
std::atomic<void*> original{};
std::atomic<bool> ready{}, active{};
Resolve resolve = nullptr;
Log writeLine = nullptr;
struct Detail {
    char text[65]{};
    bool cash = false;
};
std::mutex guard;
std::map<int, Detail> details;

void disable(const char* reason) noexcept {
    active.store(false);
    if (ready.exchange(false) && writeLine) writeLine(reason);
}

template<size_t N> bool check(uintptr_t p, const char (&bytes)[N]) noexcept {
    __try { return std::memcmp(reinterpret_cast<void*>(p), bytes, N - 1) == 0; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

int selected(void* cursor, const char* literal, uint32_t key) noexcept {
    __try {
        const auto* pin = *reinterpret_cast<const unsigned char**>(static_cast<unsigned char*>(cursor) + 0x60);
        if (!pin || *reinterpret_cast<const char* const*>(pin + 0xC0) != literal ||
            *reinterpret_cast<const uint32_t*>(pin + 0xC8) != key) return 0;
        return *reinterpret_cast<const int*>(pin + 0x140);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        disable("disabled after a cursor access fault at 0x2325047");
        return 0;
    }
}

// The game copies the caption to its UI property before returning. Do not retain game strings.
// Allow only our own formatting tokens. Keep the whole original label or use the stock path.
bool compose(char (&out)[400], const char* literal, uint32_t key, const Detail& detail) noexcept {
    __try {
        const char* name = resolve(literal, key);
        if (!name || !*name || strnlen_s(name, 257) > 256) return false;
        // The title has a dedicated green dollar for tooltips. The overlay sprite
        // is padded and would look like a small badge next to the text.
        int n = std::snprintf(out, sizeof out, "%s~n~%s%s", name,
                              detail.cash ? "~BLIP_STYLE_TOOLTIP_CASH_DOLLAR~ " : "", detail.text);
        return n > 0 && n < static_cast<int>(sizeof out);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        disable("disabled after a label access fault at 0x232B930");
        return false;
    }
}

// TEST BRANCH ONLY: what the game keeps of the blip under the cursor, and the code that reads it.
uintptr_t testImage = 0;
void testFile(const char* name, const void* data, size_t size) noexcept {
    char dir[MAX_PATH]{}, path[MAX_PATH]{};
    if (!GetEnvironmentVariableA("APPDATA", dir, MAX_PATH)) return;
    std::snprintf(path, sizeof path, "%s\\ViMP\\client\\%s", dir, name);
    HANDLE f = CreateFileA(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD n = 0;
    WriteFile(f, data, static_cast<DWORD>(size), &n, nullptr);
    CloseHandle(f);
}
void testLine(const char* what, const unsigned char* at, int bytes) noexcept {
    char line[360];
    for (int row = 0; row < bytes; row += 0x40) {
        int n = std::snprintf(line, sizeof line, "test: %s +%03X:", what, row);
        for (int i = 0; i < 0x40 && n < 330; i += 4) {
            __try {
                const float f = *reinterpret_cast<const float*>(at + row + i);
                const uint32_t u = *reinterpret_cast<const uint32_t*>(at + row + i);
                if ((f > 1e-4f || f < -1e-4f) && f < 1e6f && f > -1e6f) n += std::snprintf(line + n, sizeof line - n, " %.6g", f);
                else n += std::snprintf(line + n, sizeof line - n, " x%X", u);
            } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
        }
        writeLine(line);
    }
}
void testDump(void* cursor) noexcept {
    static const void* last = nullptr;
    static uint64_t at = 0;
    static int count = 0;
    static bool code = false;
    if (!writeLine || count > 60) return;
    if (!code) {
        code = true;
        testFile("kod-kursora.bin", reinterpret_cast<void*>(testImage + 0x2300000), 0x40000);
    }
    __try {
        const auto* pin = *reinterpret_cast<const unsigned char**>(static_cast<unsigned char*>(cursor) + 0x60);
        const uint64_t now = GetTickCount64();
        if (!pin || (pin == last && now - at < 1500)) return;
        last = pin;
        at = now;
        ++count;
        POINT p{};
        GetCursorPos(&p);
        char line[100];
        std::snprintf(line, sizeof line, "test: hover %d pin %p mouse %ld,%ld", count, pin, p.x, p.y);
        writeLine(line);
        testLine("pin", pin, 0x280);
        testLine("cursor", static_cast<const unsigned char*>(cursor), 0x240);
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

void caption(void* cursor, const char* label, uint32_t key) noexcept {
    testDump(cursor);
    const auto next = reinterpret_cast<Caption>(original.load());
    if (active.load(std::memory_order_relaxed) && ready.load(std::memory_order_relaxed)) {
        const int id = selected(cursor, label, key);
        Detail detail;
        if (id > 0) {
            std::lock_guard lock(guard);
            if (auto it = details.find(id); it != details.end()) detail = it->second;
        }
        char text[400];
        if (detail.text[0] && compose(text, label, key, detail)) return next(cursor, text, key);
    }
    next(cursor, label, key);
}
} // namespace

const char* init(uintptr_t image, uint32_t build, Log log) noexcept {
    if (ready.load()) return nullptr;
    if (!image || build != 1794606036u || image > UINTPTR_MAX - 0x232B940) return "unsupported game build";
    if (!check(image + 0x2323356, "\x48\x89\xf1\x48\x8b\x56\x60\xe8\xae\x1c\x00\x00"))
        return "caption check failed at 0x2323356";
    if (!check(image + 0x232503A, "\x48\x8b\x97\xc0\x00\x00\x00\x48\x89\xf1\x41\x89\xd8"))
        return "caption check failed at 0x232503A";
    if (!check(image + 0x23259A0, "\x56\x57\x48\x83\xec\x28\x48\x89\xce\x48\x89\xd1\x44\x89\xc2\xe8\x7c\x5f\x00\x00"))
        return "caption check failed at 0x23259A0";
    if (!check(image + 0x232B930, "\x48\x85\xc9\x74\x04\x48\x89\xc8\xc3\x85\xd2\x74\x09\x89\xd1"))
        return "caption check failed at 0x232B930";
    resolve = reinterpret_cast<Resolve>(image + 0x232B930);
    writeLine = log;
    testImage = image;
    if (auto error = map_hooks::redirect(image, build, 0x2325047, 0x23259A0,
                                          reinterpret_cast<void*>(caption), original)) return error;
    ready.store(true);
    return nullptr;
}

void forget(int handle) noexcept {
    std::lock_guard lock(guard);
    details.erase(handle);
    if (details.empty()) active.store(false);
}

const char* set(int handle, std::string_view text, std::string_view icon) noexcept {
    if (handle <= 0) return "invalid_handle";
    if (icon != "none" && icon != "cash") return "invalid_icon";
    if (text.size() >= sizeof(Detail::text) ||
        (!text.empty() && !native_blip_names::validText(text.data(), text.size()))) return "invalid_text";
    if (!ready.load()) return "unsupported";
    if (text.empty()) {
        forget(handle);
        return nullptr;
    }
    Detail detail;
    std::memcpy(detail.text, text.data(), text.size());
    detail.cash = icon == "cash";
    try {
        std::lock_guard lock(guard);
        details.insert_or_assign(handle, detail);
        active.store(true);
        return nullptr;
    } catch (...) { return "map_storage"; }
}
} // namespace map_tooltip
