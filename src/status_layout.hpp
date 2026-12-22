#pragma once

#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace CharStats {

inline bool VisibleOnPage(bool nativeVisible, int hideOnPage, int page) {
    return hideOnPage == 0 || hideOnPage == 1 ? page != hideOnPage : nativeVisible;
}

inline int PanelMargin(int screenHeight) { return std::clamp(screenHeight / 46, 12, 29); }
inline int LineHeight(int fontHeight) { return (std::max)(12, fontHeight) + 4; }

inline std::pair<int, int> PanelSize(int screenWidth, int screenHeight, int fontHeight, int rows,
                                      bool extended = false) {
    const int margin = PanelMargin(screenHeight);
    const int line = LineHeight(fontHeight);
    const int width = (std::min)(screenWidth * 92 / 100, screenHeight * 98 / 100);
    const int height = (std::min)(screenHeight * (extended ? 86 : 70) / 100,
                                 3 * margin + 2 + (rows + 1) * line);
    return {width, height};
}

inline std::pair<int, int> PanelVertical(int screenHeight, int preferredHeight, bool besideDialogue) {
    if (!besideDialogue) return {(screenHeight - preferredHeight) / 2, preferredHeight};
    const int margin = PanelMargin(screenHeight) / 2;
    return {margin, (std::min)(preferredHeight, screenHeight / 2 - 2 * margin)};
}

struct Cell {
    int x, y;
    std::string id, text;
    bool heading, choice;

    bool operator==(const Cell&) const = default;
};

// This identifies the extended native status layout by capabilities, not the mod filename.
inline bool HasExtendedStatus(const std::vector<std::string>& ids) {
    constexpr std::array required{"MENU_ITEM_LEVEL_BADGE", "MENU_ITEM_PLAYERGUILD",
        "MENU_ITEM_MANAREGEN_SKILL", "MENU_ITEM_MAGIC_BONUS_DAMAGE_WATER_SKILL"};
    return std::all_of(required.begin(), required.end(), [&](const char* id) {
        return std::find(ids.begin(), ids.end(), id) != ids.end();
    });
}

inline int ProgressPixels(int progress, int maximum, int width) {
    if (maximum <= 0 || width <= 0) return 0;
    return static_cast<int>(static_cast<long long>(std::clamp(progress, 0, maximum)) * width / maximum);
}

// Archolos draws these through two independent views, outside MENU_STATUS.
// The resource manager can expose the source or compiled name, with or without a path.
inline bool IsExtendedExperienceTexture(std::string_view name) {
    if (const auto slash = name.find_last_of("/\\"); slash != std::string_view::npos)
        name.remove_prefix(slash + 1);
    const auto equals = [](std::string_view a, std::string_view b) {
        return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char c, char d) {
            return (c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c) == d;
        });
    };
    for (const std::string_view stem : {"BAR_EXPSTATUS", "BAR_EXPSTATUS_BACK"}) {
        if (name.size() >= stem.size() && equals(name.substr(0, stem.size()), stem)) {
            const auto suffix = name.substr(stem.size());
            if (suffix.empty() || equals(suffix, ".TGA") || equals(suffix, "-C.TEX")
                || equals(suffix, ".TEX") || equals(suffix, "-C")) return true;
        }
    }
    return false;
}

// These are fragments of a single native value, not separate stat columns.
inline void JoinSupplementalProtection(std::vector<Cell>& cells) {
    for (const std::string base : {"MENU_ITEM_ARMOR_3_BASE", "MENU_ITEM_ARMOR_4_BASE"}) {
        auto first = std::find_if(cells.begin(), cells.end(), [&](const Cell& c) { return c.id == base; });
        auto last = std::find_if(cells.begin(), cells.end(), [&](const Cell& c) { return c.id == base + "_EXTRA"; });
        if (first == cells.end() || last == cells.end() || first == last) continue;
        first->text += " / " + last->text;
        cells.erase(std::remove_if(cells.begin(), cells.end(), [&](const Cell& c) {
            return c.id == base + "_SLASH" || c.id == base + "_EXTRA";
        }), cells.end());
    }
}

using Row = std::vector<const Cell*>;

struct Pane {
    std::vector<Row> rows;
    const Cell* heading = nullptr;
    const Cell* page = nullptr;
};

struct ExtendedHeadings {
    Cell guild{0, 0, "G2NRS_GUILD_TITLE", "Guild", false, false};
    Cell utility{0, 0, "G2NRS_UTILITY_HEADING", "CRAFTS & UTILITY", true, false};
    Cell magic{0, 0, "G2NRS_MAGIC_HEADING", "MAGIC", true, false};
};

inline int ExtendedSkillGroup(std::string_view label) {
    if (label == "MENU_ITEM_FIGHT_HEADING" || label == "MENU_ITEM_TALENT_1_TITLE"
        || label == "MENU_ITEM_TALENT_2_TITLE" || label == "MENU_ITEM_TALENT_3_TITLE"
        || label == "MENU_ITEM_TALENT_4_TITLE") return 0;
    if (label.starts_with("MENU_ITEM_MANAREGEN_") || label.starts_with("MENU_ITEM_TALENT_7_")
        || label.starts_with("MENU_ITEM_MAGIC_")) return 2;
    return 1;
}

inline std::array<Pane, 2> MakePanes(const std::vector<Cell>& cells,
                                    const ExtendedHeadings* extended = nullptr) {
    std::array<Pane, 2> panes;
    std::array<std::vector<const Cell*>, 2> columns;
    const Cell* progressLabel = nullptr;
    const Cell* progressValue = nullptr;
    const Cell* guildValue = nullptr;
    const auto right = std::find_if(cells.begin(), cells.end(), [](const Cell& cell) {
        return cell.id == "MENU_ITEM_TALENT_1_TITLE"
            || cell.id == "MENU_ITEM_TALENTS_HEADING"
            || cell.id == "MENU_ITEM_SWITCH_HANDICRAFT_CHOICE";
    });
    const auto left = std::find_if(cells.begin(), cells.end(), [](const Cell& cell) {
        return cell.id == "MENU_ITEM_ATTRIBUTE_1_TITLE";
    });
    const bool split = right != cells.end() && left != cells.end() && right->x > left->x;

    for (const auto& cell : cells) {
        if (extended) {
            if (cell.id == "MENU_ITEM_LEVEL_BADGE") continue;
            if (cell.id == "MENU_ITEM_LEVEL_NEXT_TITLE") {
                progressLabel = &cell;
                continue;
            }
            if (cell.id == "MENU_ITEM_LEVEL_NEXT") {
                progressValue = &cell;
                continue;
            }
            if (cell.id == "MENU_ITEM_PLAYERGUILD") {
                guildValue = &cell;
                continue;
            }
        }
        const auto index = split && cell.x >= right->x ? 1 : 0;
        if (cell.choice) {
            panes[index].page = &cell;
        } else if (cell.id == "MENU_ITEM_STATUS_HEADING" || cell.id == "MENU_ITEM_TALENTS_HEADING") {
            panes[index].heading = &cell;
        } else {
            columns[index].push_back(&cell);
        }
    }
    for (std::size_t i = 0; i < columns.size(); ++i) {
        auto& cellsByPosition = columns[i];
        std::stable_sort(cellsByPosition.begin(), cellsByPosition.end(), [](const Cell* a, const Cell* b) {
            return a->y < b->y || (a->y == b->y && a->x < b->x);
        });
        auto& rows = panes[i].rows;
        for (const auto* cell : cellsByPosition) {
            // Group headings occupy their own line. A mod may slightly offset values.
            if (rows.empty() || cell->heading || rows.back().front()->heading
                || cell->y - rows.back().front()->y > 12) {
                rows.emplace_back();
            }
            rows.back().push_back(cell);
        }
        for (auto& row : rows) {
            std::stable_sort(row.begin(), row.end(), [](const Cell* a, const Cell* b) {
                return a->x < b->x;
            });
        }
    }
    if (extended) {
        auto& character = panes[0].rows;
        if (guildValue) character.insert(character.begin(), {&extended->guild, guildValue});
        // Keep learning points outside the two adjacent experience rows.
        const auto find = [&](std::string_view id) {
            return std::find_if(character.begin(), character.end(), [&](const Row& row) {
                return row.front()->id == id;
            });
        };
        auto exp = find("MENU_ITEM_EXP_TITLE");
        const auto learning = find("MENU_ITEM_LEARN_TITLE");
        if (learning != character.end() && exp < learning) {
            std::rotate(exp, learning, learning + 1);
            exp = find("MENU_ITEM_EXP_TITLE");
        }
        if (progressLabel && progressValue) {
            character.insert(exp == character.end() ? exp : exp + 1, {progressLabel, progressValue});
        }

        auto& skills = panes[1].rows;
        std::array<std::vector<Row>, 3> groups;
        for (auto& row : skills) {
            const auto classification = ExtendedSkillGroup(row.front()->id);
            groups[classification].push_back(std::move(row));
        }
        skills.clear();
        for (std::size_t i = 0; i < groups.size(); ++i) {
            if (groups[i].empty()) continue;
            if (i == 1) skills.push_back({&extended->utility});
            if (i == 2) skills.push_back({&extended->magic});
            for (auto& row : groups[i]) skills.push_back(std::move(row));
        }
    }
    return panes;
}

} // namespace CharStats
