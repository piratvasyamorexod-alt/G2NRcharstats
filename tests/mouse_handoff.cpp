#include "../src/stats_mouse_handoff.hpp"
#include "../src/status_layout.hpp"

static void* released;
static unsigned releaseCalls;
static HRESULT STDMETHODCALLTYPE ReleaseFake(void* device) {
    released = device;
    ++releaseCalls;
    return S_FALSE;
}

int main() {
    static_assert(sizeof(void*) == 4);
    void* slots[9]{};
    slots[8] = reinterpret_cast<void*>(&ReleaseFake);
    struct Device { void** slots; } mouse{slots};
    auto* current = &mouse;
    auto** global = reinterpret_cast<void***>(&current);
    HRESULT result{};
    if (!StatsMouse::UnacquireCurrent(global, result) || result != S_FALSE || released != &mouse) return 1;
    current = nullptr;
    if (StatsMouse::UnacquireCurrent(global, result) || releaseCalls != 1) return 2;

    StatsMouse::MouseHandoff handoff;
    // Standalone: the flag suppressed on entry is owned by this session.
    handoff.Begin(true);
    if (!handoff.WillRestore() || handoff.TakeReturnedMouse(false) || !handoff.End() || handoff.End()) return 3;

    // Nested: the inventory still owns the disabled flag. Leave it alone if
    // the inventory never hands back the device.
    handoff.Begin(false);
    if (handoff.WillRestore() || handoff.TakeReturnedMouse(false) || handoff.End()) return 4;

    // The native menu poll closes the underlying inventory, which restores
    // the flag after the status window has already acquired the Win32 cursor.
    handoff.Begin(false);
    if (!handoff.TakeReturnedMouse(true) || handoff.TakeReturnedMouse(true)
        || !handoff.WillRestore() || !handoff.End() || handoff.End()) return 5;

    // Alt+Tab/new session: a previous return must not suppress the next one.
    handoff.Begin(false);
    if (!handoff.TakeReturnedMouse(true) || !handoff.End()) return 6;
    for (const int viewport : {480, 720, 1080}) {
        const auto normal = CharStats::PanelVertical(viewport, viewport * 7 / 10, false);
        const auto beside = CharStats::PanelVertical(viewport, viewport * 7 / 10, true);
        if (normal.first <= beside.first || beside.second <= 0 || beside.first + beside.second >= viewport / 2) return 7;
    }
    return 0;
}
