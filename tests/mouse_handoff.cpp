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
    const std::vector<std::string> original{"MENU_ITEM_LEVEL", "MENU_ITEM_EXP"};
    auto extended = original;
    extended.insert(extended.end(), {"MENU_ITEM_LEVEL_BADGE", "MENU_ITEM_PLAYERGUILD",
        "MENU_ITEM_MANAREGEN_SKILL", "MENU_ITEM_MAGIC_BONUS_DAMAGE_WATER_SKILL"});
    if (CharStats::HasExtendedStatus(original) || !CharStats::HasExtendedStatus(extended)) return 8;
    extended.pop_back();
    if (CharStats::HasExtendedStatus(extended)) return 9;

    std::vector<CharStats::Cell> protection{
        {10, 20, "MENU_ITEM_ARMOR_3_BASE", "18%", false, false},
        {20, 20, "MENU_ITEM_ARMOR_3_BASE_SLASH", " / ", false, false},
        {30, 20, "MENU_ITEM_ARMOR_3_BASE_EXTRA", "6%", false, false},
        {10, 40, "MENU_ITEM_ARMOR_4_BASE", "12%", false, false},
    };
    CharStats::JoinSupplementalProtection(protection);
    if (protection.size() != 2 || protection[0].text != "18% / 6%"
        || protection[1].text != "12%") return 10;
    CharStats::JoinSupplementalProtection(protection);
    if (protection.size() != 2 || protection[0].text != "18% / 6%") return 11;
    if (CharStats::ProgressPixels(30, 100, 200) != 60
        || CharStats::ProgressPixels(-1, 100, 200) != 0
        || CharStats::ProgressPixels(20, 0, 100) != 0
        || CharStats::ProgressPixels(101, 100, 200) != 200
        || CharStats::ProgressPixels(2147483647, 2147483647, 1000) != 1000)
        return 12;
    return 0;
}
