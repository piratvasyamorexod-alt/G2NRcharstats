#pragma once

#include <Windows.h>
#include <atomic>
#include <cstdarg>
#include <cstdio>

namespace MouseTrace {

inline std::atomic<unsigned> lines{0};
inline constexpr const char* component = G2NR_MOUSE_TRACE_COMPONENT;

inline void Log(const char* event, const char* format = "", ...) {
    const DWORD savedError = GetLastError();
    if (lines.fetch_add(1, std::memory_order_relaxed) >= 4096) {
        SetLastError(savedError);
        return;
    }
    wchar_t path[MAX_PATH]{};
    const DWORD length = GetTempPathW(MAX_PATH, path);
    if (length && length < MAX_PATH) {
        constexpr wchar_t name[] = L"G2NRMouseTrace.log";
        if (length + sizeof(name) / sizeof(*name) <= MAX_PATH) {
            for (unsigned i = 0; i < sizeof(name) / sizeof(*name); ++i) path[length + i] = name[i];
            HANDLE file = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                      nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH, nullptr);
            if (file != INVALID_HANDLE_VALUE) {
                char detail[480]{};
                va_list args;
                va_start(args, format);
                vsnprintf(detail, sizeof(detail), format, args);
                va_end(args);
                char line[640]{};
                const auto count = snprintf(line, sizeof(line), "%llu pid=%lu tid=%lu %s %s %s\r\n",
                    GetTickCount64(), GetCurrentProcessId(), GetCurrentThreadId(), component, event, detail);
                DWORD written{};
                if (count > 0 && static_cast<unsigned>(count) < sizeof(line)) WriteFile(file, line, count, &written, nullptr);
                CloseHandle(file);
            }
        }
    }
    SetLastError(savedError);
}

inline BOOL Clip(const RECT* rect) {
    const BOOL result = ClipCursor(rect);
    Log("plugin_clip", "ok=%d rect=%ld,%ld,%ld,%ld", result, rect->left, rect->top, rect->right, rect->bottom);
    return result;
}

inline BOOL Warp(int x, int y) {
    const BOOL result = SetCursorPos(x, y);
    Log("plugin_warp", "ok=%d destination=%d,%d", result, x, y);
    return result;
}

inline void Sample(HWND window, int flag, const POINT* mapped, bool software, const char* phase = "sample") {
    static ULONGLONG last{};
    const ULONGLONG now = GetTickCount64();
    if (phase[0] == 's') {
        if (now - last < 160) return;
        last = now;
    }
    POINT desktop{};
    RECT clip{};
    CURSORINFO cursor{};
    cursor.cbSize = sizeof(cursor);
    const BOOL hasDesktop = GetCursorPos(&desktop), hasClip = GetClipCursor(&clip), hasCursor = GetCursorInfo(&cursor);
    Log(phase,
        "flag=%d hwnd=%p foreground=%p desktop=%d:%ld,%ld clip=%d:%ld,%ld,%ld,%ld "
        "system=%d:%lu:%p:%ld,%ld mapped=%d:%ld,%ld software=%d",
        flag, reinterpret_cast<void*>(window), reinterpret_cast<void*>(GetForegroundWindow()),
        hasDesktop, desktop.x, desktop.y, hasClip, clip.left, clip.top, clip.right, clip.bottom,
        hasCursor, cursor.flags, reinterpret_cast<void*>(cursor.hCursor), cursor.ptScreenPos.x, cursor.ptScreenPos.y,
        mapped != nullptr, mapped ? mapped->x : 0, mapped ? mapped->y : 0, software);
}

} // namespace MouseTrace
