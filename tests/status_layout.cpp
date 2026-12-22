#include "../src/status_layout.hpp"
#include "../src/archolos_training.hpp"

#include <iostream>

namespace {
using CharStats::Cell;
using CharStats::Pane;
using CharStats::Row;

const Row* FindRow(const Pane& pane, std::string_view label) {
    const auto row = std::find_if(pane.rows.begin(), pane.rows.end(),
        [&](const Row& row) { return row.front()->id == label; });
    return row == pane.rows.end() ? nullptr : &*row;
}

bool MatchesOrder(const Pane& pane, const std::vector<std::string_view>& expected) {
    if (pane.rows.size() != expected.size()) return false;
    for (std::size_t i = 0; i < expected.size(); ++i)
        if (pane.rows[i].front()->id != expected[i]) return false;
    return true;
}

bool Fits(int width, int height, int font, int rows) {
    const auto panel = CharStats::PanelSize(width, height, font, rows, true);
    const int margin = CharStats::PanelMargin(height);
    const int line = CharStats::LineHeight(font);
    const int gutter = (std::max)(6, margin / 2);
    return (panel.second - 2 * margin - line - 2 - gutter) / line >= rows;
}
}

int main() {
    // Stock menu IDs and values as in the early-ship save. Native positions put
    // the badge and the two progress strings in different unrelated rows.
    std::vector<Cell> cells{
        {50, 0, "MENU_ITEM_STATUS_HEADING", "CHARACTER", true, false},
        {4100, 0, "MENU_ITEM_TALENTS_HEADING", "SKILLS", true, false},
        {100, 100, "MENU_ITEM_PLAYERGUILD", "Town Guard", false, false},
        {100, 200, "MENU_ITEM_LEVEL_TITLE", "Level", false, false},
        {3600, 205, "MENU_ITEM_LEVEL", "0", false, false},
        {100, 300, "MENU_ITEM_CHAPTER_TITLE", "Chapter", false, false},
        {3600, 302, "MENU_ITEM_CHAPTER", "1", false, false},
        {100, 400, "MENU_ITEM_EXP_TITLE", "Experience", false, false},
        {3600, 405, "MENU_ITEM_EXP", "0", false, false},
        {100, 500, "MENU_ITEM_LEARN_TITLE", "Learning points", false, false},
        {3600, 503, "MENU_ITEM_LEARN", "0", false, false},
        {100, 600, "MENU_ITEM_ATTRIBUTE_HEADING", "ATTRIBUTES", true, false},
        {100, 700, "MENU_ITEM_ATTRIBUTE_1_TITLE", "Strength", false, false},
        {3600, 705, "MENU_ITEM_ATTRIBUTE_1", "10", false, false},
        {120, 1660, "MENU_ITEM_LEVEL_NEXT_TITLE", "Next level", false, false},
        {240, 1760, "MENU_ITEM_LEVEL_NEXT", "0 / 500 (0%)", false, false},
        {150, 1840, "MENU_ITEM_LEVEL_BADGE", "0", false, false},
        {4150, 100, "MENU_ITEM_FIGHT_HEADING", "FIGHTING", true, false},
    };
    for (int i = 1; i <= 4; ++i) {
        const auto stem = "MENU_ITEM_TALENT_" + std::to_string(i);
        cells.push_back({4150, 100 + i * 100, stem + "_TITLE", "Weapon", false, false});
        cells.push_back({7400, 105 + i * 100, stem + "_SKILL", "Rookie 10%", false, false});
    }
    constexpr int utilityIds[]{8, 12, 14, 5, 6, 13, 19, 21};
    int y = 600;
    for (const int id : utilityIds) {
        const auto stem = "MENU_ITEM_TALENT_" + std::to_string(id);
        cells.push_back({4150, y, stem + "_TITLE", "Craft skill", false, false});
        cells.push_back({7400, y + 5, stem + (id == 6 ? "_CHANCE" : "_SKILL"),
            id == 19 ? "0%" : "-", false, false});
        y += 100;
    }
    cells.insert(cells.end(), {
        {4150, 1410, "MENU_ITEM_MANAREGEN_TITLE", "Mana regeneration", false, false},
        {7400, 1420, "MENU_ITEM_MANAREGEN_SKILL", "5% | 5 m/2 sec.", false, false},
        {4150, 1510, "MENU_ITEM_TALENT_7_CIRCLE", "Circle:", false, false},
        {7400, 1510, "MENU_ITEM_TALENT_7_SKILL", "2", false, false},
        {4150, 1610, "MENU_ITEM_MAGIC_BONUS_DAMAGE_WATER_TITLE", "Bonus damage:", false, false},
        {7400, 1620, "MENU_ITEM_MAGIC_BONUS_DAMAGE_WATER_SKILL", "20", false, false},
    });

    const CharStats::ExtendedHeadings labels;
    const auto [character, skills] = CharStats::MakePanes(cells, &labels);
    if (!MatchesOrder(character, {"G2NRS_GUILD_TITLE", "MENU_ITEM_LEVEL_TITLE",
            "MENU_ITEM_CHAPTER_TITLE", "MENU_ITEM_LEARN_TITLE", "MENU_ITEM_EXP_TITLE",
            "MENU_ITEM_LEVEL_NEXT_TITLE", "MENU_ITEM_ATTRIBUTE_HEADING", "MENU_ITEM_ATTRIBUTE_1_TITLE"})) return 1;
    const auto progress = FindRow(character, "MENU_ITEM_LEVEL_NEXT_TITLE");
    const auto guild = FindRow(character, "G2NRS_GUILD_TITLE");
    if (!progress || progress->size() != 2 || (*progress)[1]->text != "0 / 500 (0%)"
        || !guild || guild->size() != 2 || (*guild)[1]->text != "Town Guard") return 2;
    if (!MatchesOrder(skills, {"MENU_ITEM_FIGHT_HEADING", "MENU_ITEM_TALENT_1_TITLE",
            "MENU_ITEM_TALENT_2_TITLE", "MENU_ITEM_TALENT_3_TITLE", "MENU_ITEM_TALENT_4_TITLE",
            "G2NRS_UTILITY_HEADING", "MENU_ITEM_TALENT_8_TITLE", "MENU_ITEM_TALENT_12_TITLE",
            "MENU_ITEM_TALENT_14_TITLE", "MENU_ITEM_TALENT_5_TITLE", "MENU_ITEM_TALENT_6_TITLE",
            "MENU_ITEM_TALENT_13_TITLE", "MENU_ITEM_TALENT_19_TITLE", "MENU_ITEM_TALENT_21_TITLE",
            "G2NRS_MAGIC_HEADING", "MENU_ITEM_MANAREGEN_TITLE", "MENU_ITEM_TALENT_7_CIRCLE",
            "MENU_ITEM_MAGIC_BONUS_DAMAGE_WATER_TITLE"})) return 3;
    const auto mana = FindRow(skills, "MENU_ITEM_MANAREGEN_TITLE");
    if (!mana || mana->size() != 2 || (*mana)[1]->text != "5% | 5 m/2 sec.") return 4;
    if (!Fits(1090, 662, 25, 18) || !Fits(1372, 805, 25, 18) || !Fits(1920, 1080, 31, 18)) return 5;

    // Other Gothic mods never filter these IDs or replace native wording/groups.
    const auto generic = CharStats::MakePanes(cells);
    if (!FindRow(generic[0], "MENU_ITEM_LEVEL_BADGE")
        || !FindRow(generic[0], "MENU_ITEM_LEVEL_NEXT")
        || FindRow(generic[1], "G2NRS_UTILITY_HEADING")) return 6;

    std::erase_if(cells, [](const Cell& cell) {
        return cell.id == "MENU_ITEM_PLAYERGUILD" || cell.id == "MENU_ITEM_LEVEL_NEXT";
    });
    cells.push_back({4150, 1690, "MENU_ITEM_NEW_TITLE", "Future skill", false, false});
    cells.push_back({7400, 1690, "MENU_ITEM_NEW_SKILL", "15%", false, false});
    const auto absent = CharStats::MakePanes(cells, &labels);
    if (FindRow(absent[0], "G2NRS_GUILD_TITLE") || FindRow(absent[0], "MENU_ITEM_LEVEL_NEXT_TITLE")
        || !FindRow(absent[1], "MENU_ITEM_NEW_TITLE")) return 7;

    for (const auto name : {"BAR_EXPSTATUS", "bar_expstatus_back.tga", "BAR_EXPSTATUS_BACK-C",
        "_WORK/DATA/TEXTURES/Bar_ExpStatus-C.TEX", "Textures\\BAR_EXPSTATUS_BACK.TEX"}) {
        if (!CharStats::IsExtendedExperienceTexture(name)) return 8;
    }
    for (const auto name : {"", "BAR_HEALTH.TGA", "NOT_BAR_EXPSTATUS.TGA",
        "BAR_EXPSTATUS_BACKUP.TGA", "oCStatusScreen"}) {
        if (CharStats::IsExtendedExperienceTexture(name)) return 9;
    }

    struct PriceCase {
        int base;
        bool weapon, hardcore;
        int price;
        std::optional<int> next;
    };
    const std::array prices{
        PriceCase{10, false, false, 1, 40}, PriceCase{39, false, false, 1, 40},
        PriceCase{40, false, true, 2, 80}, PriceCase{80, false, false, 3, 120},
        PriceCase{120, false, false, 4, 160}, PriceCase{160, false, false, 5, std::nullopt},
        PriceCase{20, true, false, 1, 30}, PriceCase{30, true, false, 2, 60},
        PriceCase{60, true, false, 3, 90}, PriceCase{90, true, false, 4, 120},
        PriceCase{19, true, true, 1, 20}, PriceCase{20, true, true, 2, 50},
        PriceCase{50, true, true, 3, 80}, PriceCase{80, true, true, 4, 120},
        PriceCase{120, true, true, 5, std::nullopt},
    };
    for (const auto& test : prices) {
        const auto actual = CharStats::ArcholosTrainingPrice(test.base, test.weapon, test.hardcore);
        if (actual.onePoint != test.price || actual.nextThreshold != test.next) return 10;
    }
    if (CharStats::ArcholosTrainingPrice(39, false, false).fivePoints != 9
        || CharStats::ArcholosTrainingPrice(78, false, true).fivePoints != 13
        || CharStats::ArcholosTrainingPrice(28, true, false).fivePoints != 8
        || CharStats::ArcholosTrainingPrice(49, true, true).fivePoints != 14
        || CharStats::ArcholosTrainingPrice(119, true, true).fivePoints != 24) return 10;

    constexpr std::array<unsigned char, 6> initial{75, 0x05, 0x01, 0, 0, 60};
    constexpr std::array<unsigned char, 6> relocated{75, 0x05, 0x02, 0, 0, 60};
    constexpr std::array<unsigned char, 6> changed{75, 0x00, 0x01, 0, 0, 60};
    const auto fingerprint = CharStats::TrainingRoutineFingerprint(initial, 0x100);
    if (!fingerprint || fingerprint != CharStats::TrainingRoutineFingerprint(relocated, 0x200)
        || fingerprint == CharStats::TrainingRoutineFingerprint(changed, 0x100)
        || CharStats::TrainingRoutineFingerprint(initial, 0x200)
        || CharStats::TrainingRoutineFingerprint(std::span(initial).first(3), 0x100)) return 11;
    // Screenshot proof: 13 is total Strength, 10 is the missing/contracted
    // training Base, and 8/10 mana must not be interpreted as Base/Total.
    std::vector<Cell> snapshot{
        {600, 900, "MENU_ITEM_ATTRIBUTE_1_TITLE", "Strength", false, false},
        {2600, 900, "MENU_ITEM_ATTRIBUTE_1", "13", false, false},
        {600, 1000, "MENU_ITEM_ATTRIBUTE_2_TITLE", "Dexterity", false, false},
        {2600, 1000, "MENU_ITEM_ATTRIBUTE_2", "10", false, false},
        {600, 1100, "MENU_ITEM_ATTRIBUTE_3_TITLE", "Mana", false, false},
        {2600, 1100, "MENU_ITEM_ATTRIBUTE_3", "8/10", false, false},
        {3900, 900, "MENU_ITEM_TALENT_1_TITLE", "One-handed", false, false},
        {5800, 900, "MENU_ITEM_TALENT_1_SKILL", "Novice", false, false},
        {7300, 900, "MENU_FIGHT_1H", "10%", false, false},
    };
    for (std::size_t i = 0; i < 4; ++i) {
        const auto& stat = CharStats::NativeStatRows[i];
        CharStats::SetNativeBaseCell(snapshot, stat, i == 3 ? "10%" : "10");
        CharStats::SetNativeBaseCell(snapshot, stat, i == 3 ? "10%" : "10");
    }
    const auto pairPanes = CharStats::MakePanes(snapshot, &labels);
    const auto row = FindRow(pairPanes[0], "MENU_ITEM_ATTRIBUTE_1_TITLE");
    const auto dex = FindRow(pairPanes[0], "MENU_ITEM_ATTRIBUTE_2_TITLE");
    const auto manaPair = FindRow(pairPanes[0], "MENU_ITEM_ATTRIBUTE_3_TITLE");
    const auto blade = FindRow(pairPanes[1], "MENU_ITEM_TALENT_1_TITLE");
    const auto hasValue = [](const Row* row, std::string_view id, std::string_view expected) {
        const auto* c = row ? CharStats::RowCell(*row, id) : nullptr;
        return c && c->text == expected;
    };
    if (!row || row->size() != 3 || !hasValue(row, "MENU_ITEM_ATTRIBUTE_1_BASE", "10")
        || !hasValue(row, "MENU_ITEM_ATTRIBUTE_1", "13")
        || !hasValue(dex, "MENU_ITEM_ATTRIBUTE_2_BASE", "10")
        || !hasValue(manaPair, "MENU_ITEM_ATTRIBUTE_3_BASE", "10")
        || !hasValue(manaPair, "MENU_ITEM_ATTRIBUTE_3", "8/10")
        || !hasValue(blade, "MENU_ITEM_TALENT_1_BASE", "10%")
        || !hasValue(blade, "MENU_ITEM_TALENT_1_SKILL", "Novice")
        || !hasValue(blade, "MENU_FIGHT_1H", "10%")
        || CharStats::NativeStatRows[6].total != "MENU_FIGHT_CBOW") return 12;

    // Measured-column fixture: wide glyph budgets for Cyrillic headings,
    // a mana fraction, and a long fresh XP progress string.
    constexpr auto xpMeasure = [](const std::string& value) {
        return static_cast<int>(value.size() * 12);
    };
    for (auto [w, h] : {std::pair{1090, 662}, std::pair{1366, 768}, std::pair{1372, 805},
                        std::pair{1920, 1080}}) {
        const auto panel = CharStats::PanelSize(w, h, 25, 18, true);
        const int margin = CharStats::PanelMargin(h);
        const int gutter = (std::max)(6, margin / 2);
        const int left = panel.first * 43 / 100 - 2 * margin - gutter;
        const int right = panel.first - panel.first * 43 / 100 - 2 * margin - gutter;
        const auto attrs = CharStats::FitStatColumns(left, gutter, 137, 65, 72);
        const auto fight = CharStats::FitStatColumns(right, gutter, 164, 65, 72, 90);
        const auto [caption, value] = CharStats::FitExperienceDisplay("Next exp level", "Next lvl.",
                "670 / 1000 (67%)", left, gutter, xpMeasure);
        if (attrs.label < 137 || attrs.base != 65 || attrs.total != 72
            || fight.label < 164 || fight.rank != 90 || fight.base != 65 || fight.total != 72
            || xpMeasure(caption) + xpMeasure(value) + gutter > left
            || !value.ends_with("(67%)")) {
            std::cerr << "Tiny status window: " << w << 'x' << h << " panes " << left << '/' << right
                      << " attrs width " << attrs.label << " fighting rank width " << fight.rank
                      << " XP " << caption << " | " << value << '\n';
            return 13;
        }
    }
    const auto narrow = CharStats::FitStatColumns(168, 6, 90, 43, 46, 70);
    if (narrow.rank != 0 || narrow.base != 43 || narrow.total != 46) return 14;
    const auto [compactTitle, compactProgress] = CharStats::FitExperienceDisplay("Next exp level", "Next lvl.",
            "670 / 1000 (67%)", 300, 8, xpMeasure);
    if (compactTitle != "Next lvl." || compactProgress != "670/1000 (67%)") return 15;
    std::cout << "Extended status: native Base/Total, XP layout, training prices and stock fallback verified\n";
}
