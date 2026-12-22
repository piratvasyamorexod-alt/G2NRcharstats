#include "mouse_win32.hpp"
#include "status_layout.hpp"
#include "archolos_training.hpp"
#include "stats_mouse_handoff.hpp"

#include <array>
#include <cstdint>
#include <cstring>
#include <string_view>
#include <utility>

namespace GOTHIC_NAMESPACE {
namespace {

int TraceMouseFlag() { return zinput ? zinput->GetDeviceEnabled(zINPUT_MOUSE) : -1; }


using CharStats::Cell;
using CharStats::Pane;

constexpr unsigned long TextInk = 0xFFF0DFBB;
constexpr unsigned long ValueInk = 0xFFFFEAC4;
constexpr unsigned long BronzeInk = 0xFFDDB67D;
constexpr unsigned long LineInk = 0xFF655740;
constexpr unsigned long XpTrackInk = 0xFF423626;
constexpr unsigned short StatusLogicalKey = 0x14; // Used by the native status menu.

struct Box {
    int left = 0, top = 0, right = 0, bottom = 0;
    int Width() const { return right - left; }
    int Height() const { return bottom - top; }
    bool Contains(POINT p) const {
        return left <= p.x && p.x < right && top <= p.y && p.y < bottom;
    }
    bool operator==(const Box&) const = default;
};

bool IsOdysseePageOption(const zSTRING& section, const zSTRING& key) {
    return !_stricmp(section.ToChar(), "MOD_ODYSSEE") && !_stricmp(key.ToChar(), "showMoreInfo");
}

zCMenuItemChoice* FindOdysseePager(zCMenu& menu) {
    for (int i = 0; i < menu.m_listItems.GetNumInList(); ++i) {
        auto* item = menu.m_listItems[i];
        if (item && item->GetType() == MENU_ITEM_CHOICEBOX
            && !std::strcmp(item->GetName().ToChar(), "MENU_ITEM_SWITCH_HANDICRAFT_CHOICE")
            && IsOdysseePageOption(item->m_parOnChgSetOptionSection, item->m_parOnChgSetOption)) {
            return static_cast<zCMenuItemChoice*>(item);
        }
    }
    return nullptr;
}

std::optional<std::vector<Cell>> Capture(zCMenu& menu, const zCMenuItemChoice* pager, int page) {
    std::vector<Cell> cells;
    bool hasPageRows = false;
    for (int i = 0; i < menu.m_listItems.GetNumInList(); ++i) {
        auto* item = menu.m_listItems[i];
        if (!item) continue;
        const std::string id = item->GetName().ToChar();
        if (item == pager) {
            cells.push_back({item->m_parPosX, item->m_parPosY, id, {}, false, true});
            continue;
        }
        if (pager && id == "MENU_ITEM_SWITCH_HANDICRAFT") continue;

        const bool nativeVisible = item->owner && !item->m_bDontRender && item->GetIsVisible();
        const bool usesPageOption = pager &&
            IsOdysseePageOption(item->m_parHideIfOptionSectionSet, item->m_parHideIfOptionSet);
        const int hideOnPage = usesPageOption ? item->m_parHideOnValue : -1;
        if (!CharStats::VisibleOnPage(nativeVisible, hideOnPage, page)) continue;
        if (item->GetType() != MENU_ITEM_TEXT || (item->m_parItemFlags & IT_MULTILINE)) return std::nullopt;
        std::string text = item->GetText(0).ToChar();
        if (text.find_first_not_of(" \t\r\n") == std::string::npos) continue;
        if (text.find_first_of("\r\n") != std::string::npos) return std::nullopt;
        cells.push_back({item->m_parPosX, item->m_parPosY, id, std::move(text),
                         id.ends_with("_HEADING"), false});
        hasPageRows |= hideOnPage == 0 || hideOnPage == 1;
    }
    if (pager && !hasPageRows) return std::nullopt;
    return cells;
}

void InitSprite(zCView& view, const char* name) {
    view.InsertBack(zSTRING(name));
    view.SetAlphaBlendFunc(zRND_ALPHA_FUNC_BLEND);
    view.SetTransparency(255);
}

void Place(zCView& view, Box box) {
    view.pposx = box.left;
    view.pposy = box.top;
    view.psizex = box.Width();
    view.psizey = box.Height();
}

zCOLOR Ink(unsigned long value) {
    zCOLOR color;
    color.dword = value;
    return color;
}

enum class HintStat { Training, ArcholosTraining, Armor, Diving, Experience, MagicKnowledge, Lockpicking };

struct Hint {
    HintStat stat;
    int counter = 0;
};

std::optional<Hint> StatForHint(std::string_view id, bool odyssee, bool standardTraining, bool extended) {
    if (extended) {
        const auto stat = std::ranges::find(CharStats::ArcholosTrainingStats, id,
                                           &CharStats::ArcholosTrainingStat::title);
        if (stat != CharStats::ArcholosTrainingStats.end()) {
            return Hint{HintStat::ArcholosTraining, stat->counter};
        }
    }
    if (standardTraining) {
        if (id == "MENU_ITEM_ATTRIBUTE_1_TITLE") return Hint{HintStat::Training, 81};
        if (id == "MENU_ITEM_ATTRIBUTE_2_TITLE") return Hint{HintStat::Training, 82};
        if (id == "MENU_ITEM_TALENT_1_TITLE") return Hint{HintStat::Training, 84};
        if (id == "MENU_ITEM_TALENT_2_TITLE") return Hint{HintStat::Training, 85};
        if (id == "MENU_ITEM_TALENT_3_TITLE") return Hint{HintStat::Training, 86};
        if (id == "MENU_ITEM_TALENT_4_TITLE") return Hint{HintStat::Training, 87};
    }
    if (id == "MENU_ITEM_ARMOR_1_TITLE") return Hint{HintStat::Armor};
    if (id == "MENU_ITEM_EXP_TITLE") return Hint{HintStat::Experience};
    if (odyssee) {
        if (id == "MENU_ITEM_ATTRIBUTE_8_TITLE") return Hint{HintStat::Diving};
        if (id == "MENU_ITEM_ATTRIBUTE_5_TITLE") return Hint{HintStat::MagicKnowledge};
        if (id == "MENU_ITEM_TALENT_5_TITLE") return Hint{HintStat::Lockpicking};
    }
    return std::nullopt;
}

std::optional<int> ScriptInt(const char* name) {
    auto* symbol = parser ? parser->GetSymbol(zSTRING(name)) : nullptr;
    if (!symbol || symbol->type != zPAR_TYPE_INT || symbol->ele != 1
        || symbol->HasFlag(zPAR_FLAG_CLASSVAR)) return std::nullopt;
    int value = 0;
    symbol->GetValue(value, 0);
    return value;
}

bool VerifiedArcholosTrainingRoutine(const char* name, int length, std::uint32_t expected) {
    auto* function = parser ? parser->GetSymbol(zSTRING(name)) : nullptr;
    if (!function || function->type != zPAR_TYPE_FUNC || !function->HasFlag(zPAR_FLAG_CONST)
        || function->ele != 3) return false;
    int start = -1;
    function->GetStackPos(start, 0);
    if (start < 0 || !parser->stack.stack || start > parser->stack.stacksize
        || length > parser->stack.stacksize - start) return false;
    return CharStats::TrainingRoutineFingerprint(
        {parser->stack.stack + start, static_cast<std::size_t>(length)},
        static_cast<std::uint32_t>(start)) == expected;
}

std::span<const unsigned char> ReadScriptCode() {
    if (!parser || !parser->compiled || !parser->stack.stack) return {};
    const int size = parser->stack.GetDynSize();
    if (size <= 0 || size > parser->stack.stacksize || size > 32 * 1024 * 1024) return {};
    return {parser->stack.stack, static_cast<std::size_t>(size)};
}

std::optional<int> InternalRoutineAddress(const char* name, unsigned arity) {
    auto* function = parser ? parser->GetSymbol(zSTRING(name)) : nullptr;
    if (!function || function->type != zPAR_TYPE_FUNC || !function->HasFlag(zPAR_FLAG_CONST)
        || function->HasFlag(zPAR_FLAG_EXTERNAL) || function->ele != arity) return {};
    int start = -1;
    function->GetStackPos(start, 0);
    return start >= 0 ? std::optional<int>(start) : std::nullopt;
}

bool VerifiedNativeBody(const char* name, unsigned arity, std::size_t length,
                        std::array<std::uint32_t, 2> supported) {
    const auto body = ReadScriptCode();
    const auto start = InternalRoutineAddress(name, arity);
    if (!start || static_cast<std::size_t>(*start) > body.size()
        || length > body.size() - *start) return false;
    std::uint32_t hash = 2166136261u;
    for (const auto byte : body.subspan(*start, length)) hash = (hash ^ byte) * 16777619u;
    return hash == supported[0] || hash == supported[1];
}

void RestoreVerifiedArcholosBase(std::vector<Cell>& cells, const oCNpc& hero,
                                bool verifiedPeakCounters) {
    // STATUSSCREENSHOW_HOOK reads precisely AIVAR 81–87. It leaves equality
    // blank. Here both columns are displayed deliberately, including equality.
    const auto peak = ScriptInt("PEAK_ISACTIVE");
    for (std::size_t i = 0; i < CharStats::ArcholosTrainingStats.size(); ++i) {
        const auto& training = CharStats::ArcholosTrainingStats[i];
        const auto& stat = CharStats::NativeStatRows[i];
        if (ScriptInt(training.scriptCounter) != training.counter) continue;
        const bool weapon = stat.group == CharStats::NativeStatGroup::Fighting;
        std::optional<int> base = hero.aiscriptvars[training.counter];
        if (weapon && peak && *peak == 1) {
            const auto delta = verifiedPeakCounters
                ? ScriptInt(CharStats::PeakTrainingDeltas[i - 3]) : std::nullopt;
            base = delta ? CharStats::OriginalBaseDuringPeak(*base, *delta) : std::nullopt;
        }
        CharStats::SetNativeBaseCell(cells, stat, base && *base >= 0
            ? std::to_string(*base) + (weapon ? "%" : "") : std::string{});
    }

    // HP's native Base is not an LP stat; it is the original max HP reference
    // computed by the same status script before comparing actual maximum HP.
    const auto earnedHp = ScriptInt("COUNTHOWMANYHPPERLEVEL");
    const auto shrineCost = ScriptInt("BELIARSHRINECOST");
    if (earnedHp && shrineCost) {
        const auto hp = static_cast<long long>(*earnedHp) + 40 - *shrineCost;
        if (hp >= 0 && hp <= 0x7FFFFFFF) {
            CharStats::SetNativeBaseCell(cells, CharStats::NativeStatRows.back(), std::to_string(hp));
        }
    }
}

bool VerifiedPeakTrainingCounters() {
    // Exact 2.0 and 2.0.1 apply/remove pair. No script is run or modified.
    return VerifiedNativeBody("SPELL_CAST_PEAK", 0, 623, {0xc7006696, 0x3217f887})
        && VerifiedNativeBody("BUFF_PEAK_REMOVE", 1, 265, {0xa7d9c256, 0xc9f5582b});
}

std::optional<int> NativeWeaponTeacherLimit() {
    if (!VerifiedNativeBody("B_TEACHFIGHTTALENTPERCENT", 5, 1359, {0x9d059330, 0x42034ec1})) return {};
    const auto address = InternalRoutineAddress("B_TEACHFIGHTTALENTPERCENT", 5);
    const int cap = parser->GetIndex(zSTRING("VOLFZACKE_LEARNING_LIMIT_TALENT"));
    const auto value = ScriptInt("VOLFZACKE_LEARNING_LIMIT_TALENT");
    auto* symbol = cap >= 0 ? parser->GetSymbol(cap) : nullptr;
    if (!address || !value || !symbol || !symbol->HasFlag(zPAR_FLAG_CONST)) return {};
    return CharStats::KnownArcholosWeaponTeacherLimit(ReadScriptCode(), *address, cap, *value);
}

bool VerifiedOdysseeDifficulty() {
    auto* function = parser ? parser->GetSymbol("DIFFICULTY_SELECT_FUNC") : nullptr;
    if (!function || function->type != zPAR_TYPE_FUNC || !function->HasFlag(zPAR_FLAG_CONST)) return false;
    int start = -1;
    function->GetStackPos(start, 0);
    constexpr int length = 1013;
    if (start != 2609165 || !parser->stack.stack || parser->stack.stacksize < start + length) return false;
    std::uint32_t hash = 2166136261u;
    for (int i = 0; i < length; ++i) hash = (hash ^ parser->stack.stack[start + i]) * 16777619u;
    return hash == 0x51d58efb;
}

std::optional<int> ReadOdysseeDifficulty() {
    constexpr std::array attributes{50, 70, 100, 120, 140};
    constexpr std::array protection{50, 60, 100, 110, 125};
    constexpr std::array flags{"DIFFICULTYSEHRLEICHT", "DIFFICULTYLEICHT", "DIFFICULTYMITTEL",
                               "DIFFICULTYSCHWER", "DIFFICULTYSEHRSCHWER"};
    const auto index = ScriptInt("DIFFICULTYINT");
    if (!index || *index < 0 || *index >= static_cast<int>(flags.size())
        || ScriptInt("DIFFICULTY_ATTRIBUTE") != attributes[*index]
        || ScriptInt("DIFFICULTY_PROTECTION") != protection[*index]) return std::nullopt;
    for (int i = 0; i < static_cast<int>(flags.size()); ++i) {
        if (ScriptInt(flags[i]) != static_cast<int>(i == *index)) return std::nullopt;
    }
    return index;
}

bool loadedSave = false;
std::optional<int> savedDifficulty;
std::optional<int>* difficultyBeingLoaded = nullptr;

int __fastcall ReadStatusGlobals(zCParser*, void*, zCArchiver&);
auto StatusGlobalsHook = Union::CreateHook(
    SIGNATURE_OF(&zCParser::LoadGlobalVars), &ReadStatusGlobals, Union::HookType::Hook_Detours);

int __fastcall ReadStatusGlobals(zCParser* self, void* edx, zCArchiver& archive) {
    const int result = StatusGlobalsHook(self, edx, archive);
    if (difficultyBeingLoaded && self == parser && archive.InSaveGame() && VerifiedOdysseeDifficulty()) {
        // Snapshot what the archive restored before world init can reapply the INI.
        *difficultyBeingLoaded = ReadOdysseeDifficulty();
    }
    return result;
}

void __fastcall LoadStatusSave(oCGame*, void*, int, int);
auto StatusLoadHook = Union::CreateHook(
    SIGNATURE_OF(&oCGame::LoadSavegame), &LoadStatusSave, Union::HookType::Hook_Detours);

void __fastcall LoadStatusSave(oCGame* game, void* edx, int slot, int globals) {
    if (game != ogame || !globals) {
        StatusLoadHook(game, edx, slot, globals);
        return;
    }
    std::optional<int> next;
    auto* previous = std::exchange(difficultyBeingLoaded, &next);
    StatusLoadHook(game, edx, slot, globals);
    difficultyBeingLoaded = previous;
    loadedSave = true;
    savedDifficulty = next;
}

void __fastcall StartStatusGame(oCGame*, void*, int, const zSTRING&);
auto StatusStartHook = Union::CreateHook(
    SIGNATURE_OF(&oCGame::LoadGame), &StartStatusGame, Union::HookType::Hook_Detours);

void __fastcall StartStatusGame(oCGame* game, void* edx, int slot, const zSTRING& world) {
    if (game == ogame && !difficultyBeingLoaded) {
        loadedSave = false;
        savedDifficulty.reset();
    }
    StatusStartHook(game, edx, slot, world);
}

void RestoreTrainingColumns(std::vector<Cell>& cells, const oCNpc& hero) {
    // Odyssee's script-driven training cells may still be empty during the capture.
    constexpr std::array totals{"MENU_ITEM_ATTRIBUTE_1", "MENU_ITEM_ATTRIBUTE_2", "MENU_ITEM_ATTRIBUTE_3"};
    for (std::size_t i = 0; i < totals.size(); ++i) {
        const std::string id = std::string(totals[i]) + "_SKILL";
        const std::string learned = std::to_string(hero.aiscriptvars[81 + i]);
        const auto native = std::ranges::find(cells, id, &Cell::id);
        if (native != cells.end()) {
            native->text = learned;
        } else if (const auto total = std::ranges::find(cells, totals[i], &Cell::id); total != cells.end()) {
            cells.push_back({total->x - 500, total->y, id, learned, false, false});
        }
    }
}

std::string MenuText(bool russian, const wchar_t* ru, const char* en) {
    if (!russian) return en;
    const int size = WideCharToMultiByte(1251, 0, ru, -1, nullptr, 0, nullptr, nullptr);
    if (size <= 0) return en;
    std::string text(size, '\0');
    if (!WideCharToMultiByte(1251, 0, ru, -1, text.data(), size, nullptr, nullptr)) return en;
    text.pop_back();
    return text;
}

void RestoreSavedDifficulty(std::vector<Cell>& cells) {
    const auto title = std::ranges::find(cells, "MENU_ITEM_ATTRIBUTE_30_TITLE", &Cell::id);
    if (title == cells.end() || title->text != MenuText(true, L"Сложность", "")) return;
    constexpr std::array labels{L"Легко", L"Норма", L"Смелый(Средний)", L"Тяжело", L"Легенда"};
    const auto difficulty = VerifiedOdysseeDifficulty()
        ? (loadedSave ? savedDifficulty : ReadOdysseeDifficulty()) : std::nullopt;
    auto label = difficulty ? MenuText(true, labels[*difficulty], "-") : "-";
    const auto value = std::ranges::find(cells, "MENU_ITEM_ATTRIBUTE_30", &Cell::id);
    if (value != cells.end()) value->text = std::move(label);
    else cells.push_back({title->x + 1, title->y, "MENU_ITEM_ATTRIBUTE_30", std::move(label), false, false});
}

std::optional<std::string> NextOdysseeTalent(oCNpc& hero, bool strength, bool russian) {
    const auto difficulty = ScriptInt("DIFFICULTYINT");
    if (!difficulty || *difficulty < 0 || *difficulty > 2) return std::nullopt;

    struct Talent {
        const char* flag;
        const wchar_t* russianName;
        const char* englishName;
        int threshold;
    };
    constexpr std::array melee{
        Talent{"STARKERSCHWERTKAEMPFERGELERNT", L"Сильный боец меча", "Strong Swordsman", 70},
        Talent{"SCHWERTMEISTERGELERNT", L"Мастер меча", "Sword Master", 90},
        Talent{"ORKTOETERGELERNT", L"Убийца орков", "Orc Slayer", 120},
    };
    constexpr std::array ranged{
        Talent{"WILDJAEGERGELERNT", L"Дикий охотник", "Wild Hunter", 70},
        Talent{"MEISTERSCHUETZEGELERNT", L"Мастер стрельбы", "Master Marksman", 90},
        Talent{"ORKJAEGERGELERNT", L"Охотник на орков", "Orc Hunter", 120},
    };

    for (const auto& talent : strength ? melee : ranged) {
        const auto learned = ScriptInt(talent.flag);
        if (!learned) return std::nullopt;
        if (*learned != 0) continue;
        const int missing = talent.threshold - hero.GetAttribute(strength ? NPC_ATR_STRENGTH : NPC_ATR_DEXTERITY);
        auto text = MenuText(russian, talent.russianName, talent.englishName);
        if (missing <= 0) return text + MenuText(russian, L"  стат набран", "  stat met");
        const auto stat = strength ? MenuText(russian, L" силы", " strength")
                                   : MenuText(russian, L" ловкости", " dexterity");
        return text + MenuText(russian, L"  еще ", "  need ") + std::to_string(missing) + stat;
    }
    return std::nullopt;
}

std::vector<std::string> HintLines(Hint hint, oCNpc& hero, bool russian,
                                   bool archolosAttributePrice, bool archolosWeaponPrice, bool verifiedPeakCounters,
                                    std::optional<int> weaponTeacherLimit) {
    std::vector<std::string> lines;
    const auto label = [russian](const wchar_t* ru, const char* en) { return MenuText(russian, ru, en); };
    const auto add = [&](const wchar_t* ru, const char* en, auto value, std::string suffix = {}) {
        lines.push_back(label(ru, en) + "  " + std::to_string(value) + suffix);
    };

    switch (hint.stat) {
    case HintStat::ArcholosTraining: {
        constexpr int first = CharStats::ArcholosTrainingStats.front().counter;
        const int index = hint.counter - first;
        constexpr std::array attributes{NPC_ATR_STRENGTH, NPC_ATR_DEXTERITY, NPC_ATR_MANAMAX};
        constexpr std::array weapons{NPC_HITCHANCE_1H, NPC_HITCHANCE_2H,
                                     NPC_HITCHANCE_BOW, NPC_HITCHANCE_CROSSBOW};
        if (index < 0 || static_cast<std::size_t>(index) >= CharStats::ArcholosTrainingStats.size()) break;
        const auto& stat = CharStats::ArcholosTrainingStats[index];
        if (ScriptInt(stat.scriptCounter) != stat.counter) break;
        const int base = hero.aiscriptvars[stat.counter];
        if (base < 0) break;
        const bool weapon = static_cast<std::size_t>(index) >= attributes.size();
        const int current = weapon ? hero.GetHitChance(weapons[index - static_cast<int>(attributes.size())])
                                   : hero.GetAttribute(attributes[index]);
        const char* unit = weapon ? "%" : "";
        if (weapon && (archolosWeaponPrice || verifiedPeakCounters) && ScriptInt("PEAK_ISACTIVE") == 1) {
            if (verifiedPeakCounters) {
                const auto delta = ScriptInt(CharStats::PeakTrainingDeltas[index - attributes.size()]);
                const auto before = delta ? CharStats::OriginalBaseDuringPeak(base, *delta) : std::nullopt;
                if (before) add(L"Обучено без «Вершины»:", "Trained before Peak:", *before, unit);
            }
            add(L"Под действием «Вершины»:", "With Peak active:", current, unit);
            lines.push_back(label(L"Цена обучения после окончания эффекта", "Training cost shown after Peak expires"));
            break;
        }
        add(L"База для обучения:", "Training base:", base, unit);
        const auto fightCap = weapon && archolosWeaponPrice ? ScriptInt("FIGHTCAP") : std::nullopt;
        const int effective = fightCap && *fightCap > 0 ? (std::min)(current, *fightCap) : current;
        if (index == 2) add(L"Макс. мана с бонусами:", "Maximum mana with bonuses:", effective, unit);
        else add(L"С бонусами:", "Current with bonuses:", effective, unit);
        const auto hardcoreTeaching = weapon ? ScriptInt("HARDCORE_TEACHING") : std::optional<int>(0);
        if (!(weapon ? archolosWeaponPrice : archolosAttributePrice)
            || !hardcoreTeaching || (*hardcoreTeaching != 0 && *hardcoreTeaching != 1)) break;
        const auto limit = weapon ? weaponTeacherLimit : std::nullopt;
        if (!CharStats::TrainingAmountReachable(base, 1, limit)) {
            add(L"Предел обучения достигнут:", "Training limit reached:", *limit, unit);
            break;
        }
        const auto price = CharStats::ArcholosTrainingPrice(base, weapon, *hardcoreTeaching == 1);
        auto cost = label(L"Цена: +1", "Cost: +1") + unit + " = " + std::to_string(price.onePoint);
        if (CharStats::TrainingAmountReachable(base, 5, limit)) {
            cost += ", +5" + std::string(unit) + " = " + std::to_string(price.fivePoints);
        }
        lines.push_back(std::move(cost) + label(L" ОО", " LP"));
        const auto next = CharStats::ReachableTrainingThreshold(price.nextThreshold, limit);
        if (next) {
            const auto threshold = label(L" (при базе ", " (at base ")
                + std::to_string(*next) + unit + ")";
            add(L"До подорожания:", "Until price increases:", *next - base,
                (weapon ? label(L" п.п.", " pp") : std::string{}) + threshold);
        } else if (limit) {
            add(L"До предела обучения:", "To training limit:", *limit - base, label(L" п.п.", " pp"));
        } else {
            lines.push_back(label(L"Дальше цена не растёт", "No further price increases"));
        }
        break;
    }
    case HintStat::Training: {
        const int learned = hero.aiscriptvars[hint.counter];
        constexpr std::array thresholds{30, 60, 90, 120};
        const auto next = std::ranges::upper_bound(thresholds, learned);
        if (next == thresholds.end()) {
            lines.push_back(label(L"Дальше цена не растет", "No further price increases"));
        } else {
            add(L"До подорожания", "Until the price increases", *next - learned);
        }
        if (hint.counter == 81 || hint.counter == 82) {
            if (auto talent = NextOdysseeTalent(hero, hint.counter == 81, russian)) {
                lines.push_back(std::move(*talent));
            }
        }
        break;
    }
    case HintStat::Experience:
        if (hero.experience_points_next_level > 0) {
            const auto remaining = hero.experience_points_next_level -
                (std::min)(hero.experience_points, hero.experience_points_next_level);
            add(L"До следующего уровня", "To next level", remaining, label(L" опыта", " XP"));
        }
        break;
    case HintStat::MagicKnowledge:
        if (const auto knowledge = ScriptInt("WISSENLP")) {
            lines.push_back(label(L"Бонус к урону до защиты", "Bonus damage before armor"));
            lines.push_back(label(L"Ледяная стрела  +", "Ice Bolt  +") + std::to_string(*knowledge / 4));
            lines.push_back(label(L"Удар молнии  +", "Lightning  +") + std::to_string(*knowledge / 2));
        }
        break;
    case HintStat::Lockpicking: {
        const int dex = hero.GetAttribute(NPC_ATR_DEXTERITY);
        add(L"Поломка отмычки при ошибке", "Lockpick breaks on error", 100 - std::clamp(dex, 0, 100), "%");
        constexpr std::array thresholds{60, 130, 200, 250};
        for (int i = 3; i >= 0; --i) {
            const std::string flag = "TALENT_SCHLOESSERKNACKEN" + std::to_string(i + 2);
            if (ScriptInt(flag.c_str()) != 1) continue;
            const int missing = thresholds[i] - dex;
            if (missing > 0) {
                lines.push_back(label(L"До замков ", "Locks ") + std::to_string(i + 2) +
                    label(L" уровня  еще ", "  need ") + std::to_string(missing) +
                    label(L" ловкости", " dexterity"));
            }
            break;
        }
        break;
    }
    case HintStat::Armor:
        add(L"От рубящего", "Edge protection", hero.GetProtectionByIndex(oEDamageIndex_Edge));
        add(L"От дробящего", "Blunt protection", hero.GetProtectionByIndex(oEDamageIndex_Blunt));
        break;
    case HintStat::Diving: {
        float swim = 0.0f, capacity = 0.0f, remaining = 0.0f;
        hero.GetSwimDiveTime(swim, capacity, remaining);
        if (capacity >= 1000.0f && capacity <= 3600000.0f) {
            add(L"Запас воздуха", "Air capacity", static_cast<int>(capacity / 1000.0f),
                label(L" сек.", " sec."));
        }
        break;
    }
    }
    return lines;
}

class StatsPanel : public zCView {
    zCView solid{0, 0, 8, 8};
    zCView cursor{0, 0, 8, 8};
    zCView hintText{0, 0, 8, 8};
    std::array<std::vector<Cell>, 2> pages;
    int activePage = 0, maxLines = 0;
    bool paged = false, initialized = false;
    bool extendedNativeStatus = false, verifiedNativeBaseColumns = false;
    bool archolosAttributePrice = false, archolosWeaponPrice = false;
    bool verifiedPeakCounters = false;
    std::optional<int> weaponTeacherLimit;
    CharStats::ExtendedHeadings extendedHeadings;
    std::optional<std::pair<int, int>> nativeXp;
    Box xpTrack{};
    Box bounds;
    std::array<Box, 2> bodies{};
    std::array<int, 2> first{};
    std::array<int, 2> scrollLimit{};
    std::array<Box, 2> tracks{}, thumbs{};
    std::array<Box, 2> tabs{};
    std::vector<Box> sectionRules;
    Box closeButton;
    bool closeHovered = false;
    int divider = 0;
    int headerY = 0;
    bool dirty = true;
    bool hasCyrillicFont = false, nativeStatusPolish = false;
    bool odyssee = false, standardTraining = false;

    struct HintRow {
        Box bounds;
        Hint hint;
        const Cell* title;
        const Cell* rank = nullptr;
    };
    std::vector<HintRow> hintRows;
    const HintRow* hovered = nullptr;
    bool hintPrepared = false;
    Box hintBox;

    std::array<Pane, 2> Panes(const std::vector<Cell>& cells) const {
        return CharStats::MakePanes(cells, extendedNativeStatus ? &extendedHeadings : nullptr);
    }

    int Width(const std::string& text) {
        return GetFont()->GetFontX(zSTRING(text.c_str()));
    }

    int Text(int x, int y, const std::string& source, int limit,
             unsigned long ink, bool alignRight = false) {
        std::string text = source;
        if (hasCyrillicFont) {
            std::replace(text.begin(), text.end(), '\xA8', '\xC5');
            std::replace(text.begin(), text.end(), '\xB8', '\xE5');
        }
        int width = Width(text);
        if (width > limit) {
            const int dots = Width("...");
            if (dots >= limit) return 0;
            while (!text.empty() && Width(text) + dots > limit) text.pop_back();
            text += "...";
            width = Width(text);
        }
        if (alignRight) x -= width;
        const zSTRING line(text.c_str());
        auto color = Ink(ink);
        auto shadow = Ink(0xFF0A0907);
        CreateText(anx(x - bounds.left), any(y - bounds.top), line, 0.0f, color, FALSE, TRUE);
        CreateText(anx(x - bounds.left + 1), any(y - bounds.top + 1), line, 0.0f, shadow, FALSE, TRUE);
        return width;
    }

    void PaintPane(const Pane& pane, int index, Box box, int line, int gutter) {
        const int visible = (std::max)(1, box.Height() / line);
        const int rows = static_cast<int>(pane.rows.size());
        scrollLimit[index] = (std::max)(0, rows - visible);
        first[index] = std::clamp(first[index], 0, scrollLimit[index]);
        if (scrollLimit[index] > 0) {
            const int thumb = (std::max)(10, box.Height() * visible / rows);
            const int y = box.top + (box.Height() - thumb) * first[index] / scrollLimit[index];
            tracks[index] = {box.right - 3, box.top, box.right, box.bottom};
            thumbs[index] = {box.right - 4, y, box.right + 1, y + thumb};
            box.right -= gutter;
        }

        const auto findWidths = [&](const CharStats::Row* only) {
            std::vector<int> widths;
            for (const auto& row : pane.rows) {
                if ((only && &row != only) || row.size() <= 1) continue;
                widths.resize((std::max)(widths.size(), row.size() - 1));
                for (std::size_t j = 0; j + 1 < row.size(); ++j) {
                    widths[j] = (std::max)(widths[j], Width(row[row.size() - 1 - j]->text));
                }
            }
            int total = 0;
            for (const int width : widths) total += width + gutter;
            const int available = (std::max)(1, box.Width() * (only ? 70 : 51) / 100);
            if (total > available) {
                for (int& width : widths) width = (std::max)(1, width * available / total);
            }
            return widths;
        };

        // Preserve the established stock/Odyssee layout. Archolos has a long
        // standalone XP value that must not squeeze unrelated numeric cells.
        const auto oldWidths = extendedNativeStatus ? std::vector<int>{} : findWidths(nullptr);
        const auto baseTitle = MenuText(hasCyrillicFont, L"База", nativeStatusPolish ? "Baza" : "Base");
        const auto totalTitle = MenuText(hasCyrillicFont, L"Итого", nativeStatusPolish ? "Razem" : "Total");
        const auto group = index == 0 ? CharStats::NativeStatGroup::Attributes
                                      : CharStats::NativeStatGroup::Fighting;
        int baseNeed = Width(baseTitle), totalNeed = Width(totalTitle);
        if (verifiedNativeBaseColumns) {
            for (const auto& row : pane.rows) {
                const auto* stat = CharStats::FindNativeStatRow(row.front()->id);
                if (!stat || stat->group != group) continue;
                if (const auto* base = CharStats::RowCell(row, stat->base)) baseNeed = (std::max)(baseNeed, Width(base->text));
                if (const auto* total = CharStats::RowCell(row, stat->total)) totalNeed = (std::max)(totalNeed, Width(total->text));
            }
        }

        const int labelHeight = (std::min)(line, GetFont()->GetFontY());
        for (int i = first[index]; i < rows && i < first[index] + visible; ++i) {
            const auto& row = pane.rows[i];
            const auto* label = row.front();
            const int y = box.top + (i - first[index]) * line;
            if (label->heading && i != first[index]) {
                sectionRules.push_back({box.left, y - 2, box.right, y - 1});
            }
            const auto* stat = verifiedNativeBaseColumns ? CharStats::FindNativeStatRow(label->id) : nullptr;
            const auto* total = stat ? CharStats::RowCell(row, stat->total) : nullptr;
            const auto* rank = stat && !stat->rank.empty() ? CharStats::RowCell(row, stat->rank) : nullptr;
            const bool columnHeading = verifiedNativeBaseColumns
                && label->id == (index == 0 ? "MENU_ITEM_ATTRIBUTE_HEADING" : "MENU_ITEM_FIGHT_HEADING");

            int labelWidth = 0;
            if (columnHeading || (stat && total)) {
                const auto widths = CharStats::FitStatColumns(box.Width(), gutter, Width(label->text),
                    baseNeed, totalNeed, rank ? Width(rank->text) : 0);
                const int totalX = box.right;
                const int baseX = totalX - widths.total - gutter;
                const auto* base = stat ? CharStats::RowCell(row, stat->base) : nullptr;
                Text(totalX, y, columnHeading ? totalTitle : total->text, widths.total,
                     columnHeading ? BronzeInk : ValueInk, true);
                Text(baseX, y, columnHeading ? baseTitle : base ? base->text : "-", widths.base, BronzeInk, true);
                if (rank && widths.rank) {
                    Text(baseX - widths.base - gutter, y, rank->text, widths.rank, TextInk, true);
                }
                labelWidth = Text(box.left, y, label->text, widths.label, label->heading ? BronzeInk : TextInk);
            } else if (extendedNativeStatus && label->id == "MENU_ITEM_LEVEL_NEXT_TITLE" && row.size() == 2) {
                const auto [caption, progress] = CharStats::FitExperienceDisplay(label->text,
                    MenuText(hasCyrillicFont, L"След. ур.", nativeStatusPolish ? "Nast. poz." : "Next lvl."),
                    row.back()->text, box.Width(), gutter, [this](const std::string& value) { return Width(value); });
                const int progressWidth = (std::min)(Width(progress), (std::max)(0, box.Width() - gutter));
                labelWidth = Text(box.left, y, caption, box.Width() - progressWidth - gutter, TextInk);
                Text(box.right, y, progress, progressWidth, ValueInk, true);
                if (nativeXp) {
                    xpTrack = {box.right - progressWidth, y + labelHeight + 1, box.right,
                               (std::min)(y + line, box.bottom) - 1};
                }
            } else {
                const auto rowWidths = extendedNativeStatus ? findWidths(&row) : std::vector<int>{};
                const auto& widths = extendedNativeStatus ? rowWidths : oldWidths;
                int valueX = box.right;
                for (std::size_t j = 0; j + 1 < row.size(); ++j) {
                    const auto* value = row[row.size() - 1 - j];
                    const auto color = extendedNativeStatus && value->id.ends_with("_BASE") ? BronzeInk : ValueInk;
                    Text(valueX, y, value->text, widths[j], color, true);
                    valueX -= widths[j] + gutter;
                }
                labelWidth = Text(box.left, y, label->text, valueX - box.left,
                                  label->heading ? BronzeInk : TextInk);
            }
            if (labelWidth <= 0) continue;
            if (const auto hint = StatForHint(label->id, odyssee, standardTraining, extendedNativeStatus)) {
                const int right = hint->stat == HintStat::ArcholosTraining ? box.right : box.left + labelWidth;
                hintRows.push_back({{box.left, y, right, (std::min)(box.bottom, y + labelHeight)},
                                    *hint, label, rank});
            }
        }
    }

    void Paint() {
        ClrPrintwin();
        ClearHover();
        hintRows.clear();
        bodies = {};
        tracks = {};
        thumbs = {};
        tabs = {};
        sectionRules.clear();
        xpTrack = {};
        scrollLimit = {};
        const auto panes = Panes(pages[activePage]);
        const int margin = CharStats::PanelMargin(screen->psizey);
        const int line = CharStats::LineHeight(GetFont()->GetFontY());
        const int gutter = (std::max)(6, margin / 2);
        const bool split = panes[1].heading || panes[1].page || !panes[1].rows.empty();
        divider = split ? bounds.left + bounds.Width() * 43 / 100 : 0;

        const int closeRight = bounds.right - margin;
        headerY = bounds.top + margin + line + 2;
        closeButton = {closeRight - line - 8, bounds.top + margin, closeRight, headerY - 2};

        for (int i = 0; i < (split ? 2 : 1); ++i) {
            const auto& pane = panes[i];
            const int left = i == 0 ? bounds.left + margin : divider + margin;
            const int right = i == 0 && split ? divider - margin : bounds.right - margin;
            if (pane.page) {
                const std::array<std::string, 2> labels = hasCyrillicFont
                    ? std::array<std::string, 2>{"\xcd\xe0\xe2\xfb\xea\xe8", "\xd0\xe5\xec\xe5\xf1\xeb\xe0"}
                    : std::array<std::string, 2>{"Skills", "Crafts"};
                const int width = ((std::min)(right, closeButton.left) - left - 2 * gutter) / 2;
                for (int j = 0; j < 2; ++j) {
                    const int x = left + j * (width + gutter);
                    tabs[j] = {x, bounds.top + margin / 2, x + width, headerY};
                    const int labelX = x + (std::max)(0, (width - Width(labels[j])) / 2);
                    Text(labelX, bounds.top + margin, labels[j], width, j == activePage ? ValueInk : BronzeInk);
                }
            } else if (pane.heading) {
                Text(left, bounds.top + margin, pane.heading->text,
                     (std::min)(right, closeButton.left) - left - gutter, BronzeInk);
            }
            bodies[i] = {left, headerY + gutter, right, bounds.bottom - margin};
            PaintPane(pane, i, bodies[i], line, gutter);
        }
    }

    void DrawSolid(Box box, unsigned long ink) {
        if (box.Width() <= 0 || box.Height() <= 0 || !solid.backTex) return;
        Place(solid, box);
        solid.SetColor(Ink(ink));
        solid.Blit();
    }

    void DrawCloseButton() {
        const auto ink = closeHovered ? ValueInk : BronzeInk;
        const int size = std::clamp(closeButton.Height() * 2 / 3, 8, 20);
        const int stroke = size >= 11 ? 2 : 1;
        const int x = closeButton.left + (closeButton.Width() - size) / 2;
        const int y = closeButton.top + (closeButton.Height() - size) / 2;
        const int diagonal = size - stroke;
        for (int i = 0; i <= diagonal; ++i) {
            DrawSolid({x + i, y + i, x + i + stroke, y + i + stroke}, ink);
            const int right = x + diagonal - i;
            DrawSolid({right, y + i, right + stroke, y + i + stroke}, ink);
        }
    }

    void ClearHover() {
        hovered = nullptr;
        hintPrepared = false;
        hintBox = {};
    }

    void BuildHint(const HintRow& row, oCNpc& hero) {
        auto details = HintLines(row.hint, hero, hasCyrillicFont,
                                       archolosAttributePrice, archolosWeaponPrice,
                                       verifiedPeakCounters, weaponTeacherLimit);
        if (row.rank) {
            details.insert(details.begin(), MenuText(hasCyrillicFont, L"Владение: ", "Rank: ") + row.rank->text);
        }
        if (details.empty() || !solid.backTex) return;
        const int padding = (std::max)(8, CharStats::PanelMargin(screen->psizey) / 2);
        const int line = CharStats::LineHeight(GetFont()->GetFontY());
        const int maxWidth = (std::min)(screen->psizex - 2 * padding, bounds.Width());
        std::vector<std::string> lines{row.title->text};
        for (auto detail : details) {
            while (Width(detail) > maxWidth - 2 * padding) {
                auto cut = detail.find_last_of(' ');
                while (cut != std::string::npos && cut > 0
                       && Width(detail.substr(0, cut)) > maxWidth - 2 * padding) {
                    cut = detail.find_last_of(' ', cut - 1);
                }
                if (cut == std::string::npos || cut == 0) return;
                lines.push_back(detail.substr(0, cut));
                detail.erase(0, cut + 1);
            }
            lines.push_back(std::move(detail));
        }
        int width = 0;
        for (const auto& text : lines) width = (std::max)(width, Width(text));
        width += 2 * padding;
        const int height = 2 * padding + line * static_cast<int>(lines.size());
        if (width > maxWidth || height > screen->psizey - 2 * padding) return;
        hintBox = {0, 0, width, height};
        Place(hintText, hintBox);
        hintText.ClrPrintwin();
        int textY = padding;
        for (const auto& text : lines) {
            auto ink = Ink(textY == padding ? BronzeInk : TextInk);
            hintText.CreateText(hintText.anx(padding), hintText.any(textY), zSTRING(text.c_str()),
                                0.0f, ink, FALSE, TRUE);
            textY += line;
        }
    }

public:
    StatsPanel() : zCView(0, 0, 8192, 8192) {
        InitSprite(*this, "G2NRS_PANEL.TGA");
        SetTransparency(248);
        InitSprite(solid, "G2NRS_SOLID.TGA");
        InitSprite(cursor, "G2NRS_CURSOR.TGA");
    }

    bool Open(oCMenu_Status& menu, std::optional<int> rememberedPage) {
        if (!backTex || !screen || !screen->GetFont()) return false;
        auto* pager = FindOdysseePager(menu);
        auto a = Capture(menu, pager, 0);
        auto b = pager ? Capture(menu, pager, 1) : std::nullopt;
        if (!a || a->empty() || (pager && (!b || b->empty()))) return false;
        if (!pager) {
            std::vector<std::string> ids;
            for (int i = 0; i < menu.m_listItems.GetNumInList(); ++i) {
                auto* item = menu.m_listItems[i];
                if (item) ids.emplace_back(item->GetName().ToChar());
            }
            extendedNativeStatus = CharStats::HasExtendedStatus(ids);
        }
        if (extendedNativeStatus) CharStats::JoinSupplementalProtection(*a);
        pages[0] = std::move(*a);
        if (b) pages[1] = std::move(*b);
        paged = pager != nullptr;
        if (paged) {
            for (auto& page : pages) RestoreSavedDifficulty(page);
        }
        odyssee = paged && ScriptInt("REAL_STRENGTH") == 81 && ScriptInt("REAL_DEXTERITY") == 82
            && ScriptInt("REAL_TALENT_1H") == 84 && ScriptInt("REAL_TALENT_2H") == 85
            && ScriptInt("TALENT_SCHLOESSERKNACKEN3").has_value();
        standardTraining = odyssee && ScriptInt("ODY_CHECKSNCMODE_ENABLE") == 0
            && ScriptInt("REAL_TALENT_BOW") == 86 && ScriptInt("REAL_TALENT_CROSSBOW") == 87;
        if (standardTraining && oCNpc::player) {
            for (auto& page : pages) RestoreTrainingColumns(page, *oCNpc::player);
        }
        if (paged) {
            activePage = rememberedPage.value_or(pager->option == 1 ? 1 : 0);
        }
        auto* nativeFont = screen->GetFont();
        for (int i = 0; i < menu.m_listItems.GetNumInList(); ++i) {
            auto* item = menu.m_listItems[i];
            if (item && item->owner && item->GetIsVisible() && item->m_pFont) {
                nativeFont = item->m_pFont;
                break;
            }
        }
        SetFont(nativeFont);
        hintText.SetFont(nativeFont);
        hasCyrillicFont = std::ranges::any_of(pages[0], [](const Cell& cell) {
            return cell.heading && (std::count_if(cell.text.begin(), cell.text.end(),
                [](unsigned char c) { return c >= 0xC0; }) * 2 > static_cast<int>(cell.text.size()));
        });
        if (extendedNativeStatus) {
            archolosAttributePrice = VerifiedArcholosTrainingRoutine("B_GETLEARNCOSTATTRIBUTE", 1827, 0x2e28305c);
            archolosWeaponPrice = VerifiedArcholosTrainingRoutine("B_GETLEARNCOSTTALENT", 8633, 0x0af1182c);
            verifiedPeakCounters = VerifiedPeakTrainingCounters();
            verifiedNativeBaseColumns = VerifiedNativeBody("STATUSSCREENSHOW_HOOK", 0, 4488, {0xa242cd1b, 0x35e276f4})
                && std::ranges::all_of(CharStats::ArcholosTrainingStats, [](const auto& stat) {
                    return ScriptInt(stat.scriptCounter) == stat.counter;
                });
            if (verifiedNativeBaseColumns && oCNpc::player) {
                RestoreVerifiedArcholosBase(pages[0], *oCNpc::player, verifiedPeakCounters);
            }
            if (archolosWeaponPrice) weaponTeacherLimit = NativeWeaponTeacherLimit();
            const auto title = std::ranges::find(pages[0], "MENU_ITEM_STATUS_HEADING", &Cell::id);
            nativeStatusPolish = title != pages[0].end() && title->text.starts_with("POSTA");
            const bool polish = nativeStatusPolish;
            extendedHeadings.guild.text = MenuText(hasCyrillicFont, L"Гильдия", polish ? "Gildia" : "Guild");
            extendedHeadings.utility.text = MenuText(hasCyrillicFont, L"РЕМЁСЛА И УМЕНИЯ",
                                                    polish ? "SPECJALIZACJE" : "CRAFTS & UTILITY");
            extendedHeadings.magic.text = MenuText(hasCyrillicFont, L"МАГИЯ", polish ? "MAGIA" : "MAGIC");
        }
        for (const auto& page : pages) {
            for (const auto& pane : Panes(page)) {
                maxLines = (std::max)(maxLines, static_cast<int>(pane.rows.size()));
            }
        }
        initialized = true;
        return true;
    }

    void RefreshExtended(oCMenu_Status& menu) {
        if (!extendedNativeStatus) return;
        // The script fills the menu after construction. Copy the native totals
        // and restore only the identified omitted Base values, without executing scripts.
        if (auto latest = Capture(menu, nullptr, 0); latest && !latest->empty()) {
            CharStats::JoinSupplementalProtection(*latest);
            if (verifiedNativeBaseColumns && oCNpc::player) {
                RestoreVerifiedArcholosBase(*latest, *oCNpc::player, verifiedPeakCounters);
            }
            if (*latest != pages[0]) {
                ClearHover();
                hintRows.clear();
                pages[0] = std::move(*latest);
                maxLines = 0;
                for (const auto& pane : Panes(pages[0])) {
                    maxLines = (std::max)(maxLines, static_cast<int>(pane.rows.size()));
                }
                dirty = true;
            }
        }
        std::optional<std::pair<int, int>> nextXp;
        const auto progress = ScriptInt("STATUSSCREEN_EXPBAR_EXP");
        const auto maximum = ScriptInt("STATUSSCREEN_EXPBAR_NEXT");
        if (progress && maximum && *maximum > 0) nextXp.emplace(*progress, *maximum);
        if (nativeXp.has_value() != nextXp.has_value()) dirty = true;
        nativeXp = nextXp;
    }

    bool Update(bool besideDialogue) {
        if (!initialized || !screen || screen->psizex < 320 || screen->psizey < 240) return false;
        const auto [width, height] = CharStats::PanelSize(screen->psizex, screen->psizey,
                                                        GetFont()->GetFontY(), maxLines, extendedNativeStatus);
        const auto [top, panelHeight] = CharStats::PanelVertical(screen->psizey, height, besideDialogue);
        const Box next{(screen->psizex - width) / 2, top,
                       (screen->psizex + width) / 2, top + panelHeight};
        if (next != bounds) {
            bounds = next;
            Place(*this, bounds);
            dirty = true;
        }
        if (std::exchange(dirty, false)) Paint();
        return true;
    }

    bool CloseAt(POINT p) const { return closeButton.Contains(p); }
    void UpdateHover(std::optional<POINT> p) { closeHovered = p && CloseAt(*p); }
    bool HasPages() const { return paged; }
    bool HasExtendedNativeStatus() const { return extendedNativeStatus; }

    std::optional<int> PageAt(POINT p) const {
        for (int i = 0; i < 2; ++i) {
            if (tabs[i].Contains(p)) return i;
        }
        return std::nullopt;
    }

    void ShowPage(int page) {
        if (!paged || activePage == page) return;
        activePage = page;
        first[1] = 0;
        dirty = true;
    }

    void ScrollAt(POINT p, int steps) {
        for (int i = 0; i < 2; ++i) {
            if (!bodies[i].Contains(p)) continue;
            const int target = std::clamp(first[i] - 3 * std::clamp(steps, -8, 8), 0, scrollLimit[i]);
            dirty |= first[i] != target;
            first[i] = target;
        }
    }

    void Blit() override {
        const auto oldSource = zrenderer->GetAlphaBlendSource();
        zrenderer->SetAlphaBlendSource(zRND_ALPHA_SOURCE_MATERIAL);
        zCView::Blit();
        if (divider) DrawSolid({divider, headerY + 8, divider + 1, bodies[0].bottom}, LineInk);
        DrawSolid({bodies[0].left, headerY, (std::max)(bodies[0].right, bodies[1].right), headerY + 1}, LineInk);
        for (const auto& rule : sectionRules) DrawSolid(rule, LineInk);
        if (nativeXp && xpTrack.Width() > 0 && xpTrack.Height() > 0) {
            DrawSolid(xpTrack, XpTrackInk);
            Box fill = xpTrack;
            fill.right = fill.left + CharStats::ProgressPixels(nativeXp->first, nativeXp->second, fill.Width());
            DrawSolid(fill, BronzeInk);
        }
        if (paged) {
            const auto& tab = tabs[activePage];
            DrawSolid({tab.left, tab.bottom - 1, tab.right, tab.bottom + 2}, BronzeInk);
        }
        for (int i = 0; i < 2; ++i) {
            DrawSolid(tracks[i], LineInk);
            DrawSolid(thumbs[i], BronzeInk);
        }
        DrawCloseButton();
        zrenderer->SetAlphaBlendSource(oldSource);
    }

    void DrawFallbackCursor(POINT p) {
        if (!cursor.backTex) return;
        const int size = std::clamp(screen->psizey / 42, 16, 48);
        const auto oldSource = zrenderer->GetAlphaBlendSource();
        zrenderer->SetAlphaBlendSource(zRND_ALPHA_SOURCE_MATERIAL);
        Place(cursor, {p.x, p.y, p.x + size, p.y + size});
        cursor.Blit();
        zrenderer->SetAlphaBlendSource(oldSource);
    }

    void DrawHint(std::optional<POINT> position, bool besideDialogue) {
        if (!position || !oCNpc::player) {
            ClearHover();
            return;
        }
        const auto hit = std::ranges::find_if(hintRows, [&](const HintRow& row) {
            return row.bounds.Contains(*position);
        });
        if (hit == hintRows.end()) {
            ClearHover();
            return;
        }
        if (&*hit != hovered) {
            ClearHover();
            hovered = &*hit;
        }
        if (!std::exchange(hintPrepared, true)) BuildHint(*hovered, *oCNpc::player);
        if (hintBox.Width() <= 0) return;

        const int gap = std::clamp(screen->psizey / 64, 10, 24);
        const int width = hintBox.Width(), height = hintBox.Height();
        const int x = static_cast<int>(position->x), y = static_cast<int>(position->y);
        const int maxX = screen->psizex - width - 1;
        const int maxY = (besideDialogue ? bounds.bottom : screen->psizey) - height - 1;
        if (maxX < 1 || maxY < 1) return;
        const int left = std::clamp(x + gap <= maxX ? x + gap : x - width - gap, 1, maxX);
        const int top = std::clamp(y + gap <= maxY ? y + gap : y - height - gap, 1, maxY);
        const Box card{left, top, left + width, top + height};
        Place(hintText, card);
        const auto oldSource = zrenderer->GetAlphaBlendSource();
        zrenderer->SetAlphaBlendSource(zRND_ALPHA_SOURCE_MATERIAL);
        const auto& row = hovered->bounds;
        DrawSolid({row.left - 5, row.top, row.left - 3, row.bottom}, BronzeInk);
        DrawSolid(card, LineInk);
        DrawSolid({card.left + 1, card.top + 1, card.right - 1, card.bottom - 1}, 0xFF202318);
        zrenderer->SetAlphaBlendSource(oldSource);
        hintText.DrawItems();
    }
};

void ApplyMouseAcquisition() {
    // The report-version engine applies the ZenGin mouse flag to DirectInput here.
    reinterpret_cast<int(__cdecl*)()>(0x004D3D30)();
}

std::optional<int> odysseePage;

class StatusSession {
    oCMenu_Status& primary;
    StatsPanel panel;
    HWND window = StatsMouse::WindowRoot(hWndApp);
    StatsMouse::MouseEvents input;
    StatsMouse::StatsPointer cursor;
    RECT client{};
    bool opened = false, ready = false, closing = false, listening = false, cursorActive = false;
    bool drawingPanel = false;
    bool centerOnOpen = true, leftDown = false, rightDown = false;
    StatsMouse::MouseHandoff handoff;

    void ReleaseMouse() {
        if (!std::exchange(cursorActive, false)) return;
        MouseTrace::Log("mouse_leave", "flag=%d saved=%d", TraceMouseFlag(), handoff.WillRestore());
        cursor.Leave();
        if (handoff.End() && zinput && !zinput->GetDeviceEnabled(zINPUT_MOUSE)) {
            zinput->SetDeviceEnabled(zINPUT_MOUSE, TRUE);
            ApplyMouseAcquisition();
        }
        MouseTrace::Sample(window, TraceMouseFlag(), nullptr, false, "after_leave");
    }

    void ReleasePhysicalMouse(const char* phase, bool disable) {
        if (disable) zinput->SetDeviceEnabled(zINPUT_MOUSE, FALSE);
        HRESULT result{};
        const bool called = StatsMouse::UnacquireCurrent(reinterpret_cast<void***>(0x008D1D70), result);
        const bool fallback = !called || FAILED(result);
        MouseTrace::Log(phase, "called=%d hr=0x%08lX fallback=%d flag=%d",
            called, static_cast<unsigned long>(result), fallback, TraceMouseFlag());
        if (fallback) ApplyMouseAcquisition();
    }

    std::optional<POINT> ScreenPoint(std::optional<POINT> point) const {
        if (!point || !screen || !PtInRect(&client, *point)) return std::nullopt;
        return POINT{MulDiv(point->x - client.left, screen->psizex, client.right - client.left),
                     MulDiv(point->y - client.top, screen->psizey, client.bottom - client.top)};
    }

    void SelectPage(int page) {
        odysseePage = page;
        panel.ShowPage(page);
    }

    void BeginClose() {
        if (closing) return;
        closing = true;
        MouseTrace::Log("close_requested", "flag=%d", TraceMouseFlag());
        input.Discard();
    }

    std::optional<POINT> ClickPoint(std::optional<POINT> event, int key, bool& down) const {
        const bool held = (GetAsyncKeyState(key) & 0x8000) != 0;
        const bool pressed = held && !down;
        down = held;
        if (event) return ScreenPoint(event);
        POINT desktop{};
        if (pressed && GetCursorPos(&desktop)) return ScreenPoint(desktop);
        return std::nullopt;
    }

public:
    explicit StatusSession(oCMenu_Status& menu) : primary(menu) {}

    ~StatusSession() {
        ReleaseMouse();
        input.Stop();
    }

    bool HandleKey(oCMenu_Status* menu, int key) {
        if (menu != &primary || !ready || zCMenu::GetActive() != menu) return false;
        if (key == KEY_ESCAPE || (zinput && zinput->GetFirstBindedLogicalKey(key) == StatusLogicalKey)) {
            BeginClose();
            return false;
        }
        if (closing) return true;
        if (!panel.HasPages()) return false;
        if (key == KEY_LEFT || key == KEY_RIGHT) {
            SelectPage(key == KEY_RIGHT ? 1 : 0);
            return true;
        }
        // The stock Odyssee item starts MENU_STATUS again on Enter.
        return key == KEY_RETURN || key == KEY_NUMPADENTER;
    }

    void BeforeFrame(zCMenu* menu) {
        if (menu != &primary || zCMenu::GetActive() != menu) return;
        if (input.TakeFocusLoss() || !StatsMouse::HasFocus(window)) {
            ReleaseMouse();
            input.Discard();
        }
        if (closing || !ready || !menu->m_screenInitDone || !zinput || !StatsMouse::HasFocus(window)
            || !StatsMouse::ClientBounds(window, client)) return;
        if (!cursorActive) {
            if (!listening) listening = input.Start(window);
            // Even if the Windows message hooks are unavailable, poll button edges.
            MouseTrace::Sample(window, TraceMouseFlag(), nullptr, false, "before_enter");
            const bool enabled = zinput->GetDeviceEnabled(zINPUT_MOUSE) != 0;
            handoff.Begin(enabled);
            ReleasePhysicalMouse("stats_entry_unacquire", enabled);
            cursor.Enter(window, client, std::exchange(centerOnOpen, false));
            leftDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
            rightDown = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
            cursorActive = true;
            MouseTrace::Log("mouse_enter", "flag=%d saved=%d hooks=%d", TraceMouseFlag(), handoff.WillRestore(), listening);
        }
        if (menu->m_exitState != zCMenu::NONE) return;
        const auto events = input.Take();
        const auto click = ClickPoint(events.leftClick, VK_LBUTTON, leftDown);
        const auto right = ClickPoint(events.rightClick, VK_RBUTTON, rightDown);
        if (right || (click && panel.CloseAt(*click))) {
            BeginClose();
            menu->HandleEvent(KEY_ESCAPE);
            return;
        }
        if (click) {
            if (const auto page = panel.PageAt(*click)) SelectPage(*page);
        }
        if (const auto wheel = ScreenPoint(events.wheelPosition); wheel && events.wheel) {
            panel.ScrollAt(*wheel, events.wheel);
        }
    }

    void AfterFrame(zCMenu* menu) {
        if (!cursorActive || closing || menu != &primary || zCMenu::GetActive() != menu
            || menu->m_exitState != zCMenu::NONE || !zinput || !StatsMouse::HasFocus(window)) return;
        // Native polling inside HandleFrame can close the inventory session
        // underneath us and restore the engine's mouse after BeforeFrame.
        if (handoff.TakeReturnedMouse(zinput->GetDeviceEnabled(zINPUT_MOUSE) != 0))
            ReleasePhysicalMouse("stats_return_unacquire", true);
    }

    bool ReplaceDraw(zCView* native) {
        if (native != primary.m_pWindow) {
            if (!drawingPanel || !panel.HasExtendedNativeStatus() || !native->backTex
                || zCMenu::GetActive() != &primary || !primary.m_screenInitDone) return false;
            // LeGo's experience bar belongs to independent views, not the native
            // menu window. Let the script own their lifecycle; suppress drawing
            // only these two exact textures while our replacement is visible.
            const char* name = native->backTex->GetObjectName().ToChar();
            return name && CharStats::IsExtendedExperienceTexture(name);
        }
        // ScreenDone can change the active menu while the old window still draws.
        if (ready && (closing || primary.m_exitState != zCMenu::NONE)) return true;
        if (zCMenu::GetActive() != &primary || !primary.m_screenInitDone) return false;
        if (!opened) {
            opened = true;
            ready = panel.Open(primary, odysseePage);
        }
        const auto& dialogue = oCInformationManager::GetInformationManager();
        const bool besideDialogue = player && dialogue.Player == player && dialogue.Npc && dialogue.Npc != player
            && !dialogue.IsDone && dialogue.DlgChoice && dialogue.DlgChoice != dialogue.DlgStatus
            && (dialogue.Mode == oCInformationManager::INFO_MGR_MODE_INFO
                || dialogue.Mode == oCInformationManager::INFO_MGR_MODE_CHOICE);
        if (!ready) return false;
        panel.RefreshExtended(primary);
        drawingPanel = panel.Update(besideDialogue);
        if (!drawingPanel) return false;
        POINT desktop{};
        const auto point = cursorActive && StatsMouse::HasFocus(window) && GetCursorPos(&desktop)
            ? ScreenPoint(desktop) : std::nullopt;
        panel.UpdateHover(point);
        panel.DrawItems();
        panel.DrawHint(point, besideDialogue);
        bool software = false;
        if (point) {
            CURSORINFO info{};
            info.cbSize = sizeof(info);
            if (!GetCursorInfo(&info) || !(info.flags & CURSOR_SHOWING) || !info.hCursor) {
                panel.DrawFallbackCursor(*point);
                software = true;
            }
        }
        MouseTrace::Sample(window, TraceMouseFlag(), point ? &*point : nullptr, software);
        return true;
    }
};

StatusSession* current = nullptr;

void __fastcall ShowStatus(oCStatusScreen*, void*);
auto ShowHook = Union::CreateHook(
    SIGNATURE_OF(&oCStatusScreen::Show), &ShowStatus, Union::HookType::Hook_Detours);

void __fastcall ShowStatus(oCStatusScreen* self, void* edx) {
    if (!self->m_pStatusMenu || !screen || current) {
        ShowHook(self, edx);
        return;
    }
    MouseTrace::Log("session_open", "flag=%d", TraceMouseFlag());
    StatusSession session(*self->m_pStatusMenu);
    current = &session;
    // The dialogue plugin recognizes this exact active menu as a foreground window.
    const HWND window = StatsMouse::WindowRoot(hWndApp);
    const bool advertised = window && SetPropW(window, L"G2NR.CharStats.Active", self->m_pStatusMenu);
    ShowHook(self, edx);
    if (advertised) RemovePropW(window, L"G2NR.CharStats.Active");
    MouseTrace::Log("native_show_return", "flag=%d", TraceMouseFlag());
    current = nullptr;
}

void __fastcall MenuFrame(zCMenu*, void*, int);
auto FrameHook = Union::CreateHook(
    SIGNATURE_OF(&zCMenu::HandleFrame), &MenuFrame, Union::HookType::Hook_Detours);

void __fastcall MenuFrame(zCMenu* self, void* edx, int render) {
    auto* session = current;
    if (session) session->BeforeFrame(self);
    FrameHook(self, edx, render);
    if (session && current == session) session->AfterFrame(self);
}

int __fastcall StatusKey(oCMenu_Status*, void*, int);
auto KeyHook = Union::CreateHook(
    SIGNATURE_OF(&oCMenu_Status::HandleEvent), &StatusKey, Union::HookType::Hook_Detours);

int __fastcall StatusKey(oCMenu_Status* self, void* edx, int key) {
    if (current && current->HandleKey(self, key)) return TRUE;
    return KeyHook(self, edx, key);
}

void __fastcall DrawView(zCView*, void*);
auto DrawHook = Union::CreateHook(
    SIGNATURE_OF(&zCView::DrawItems), &DrawView, Union::HookType::Hook_Detours);

void __fastcall DrawView(zCView* self, void* edx) {
    if (!current || !current->ReplaceDraw(self)) DrawHook(self, edx);
}

} // namespace
} // namespace GOTHIC_NAMESPACE
