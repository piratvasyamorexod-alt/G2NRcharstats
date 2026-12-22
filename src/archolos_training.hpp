#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace CharStats {

struct ArcholosTrainingStat {
    std::string_view title;
    const char* scriptCounter;
    int counter;
};

inline constexpr std::array ArcholosTrainingStats{
    ArcholosTrainingStat{"MENU_ITEM_ATTRIBUTE_1_TITLE", "REAL_STRENGTH", 81},
    ArcholosTrainingStat{"MENU_ITEM_ATTRIBUTE_2_TITLE", "REAL_DEXTERITY", 82},
    ArcholosTrainingStat{"MENU_ITEM_ATTRIBUTE_3_TITLE", "REAL_MANA_MAX", 83},
    ArcholosTrainingStat{"MENU_ITEM_TALENT_1_TITLE", "REAL_TALENT_1H", 84},
    ArcholosTrainingStat{"MENU_ITEM_TALENT_2_TITLE", "REAL_TALENT_2H", 85},
    ArcholosTrainingStat{"MENU_ITEM_TALENT_3_TITLE", "REAL_TALENT_BOW", 86},
    ArcholosTrainingStat{"MENU_ITEM_TALENT_4_TITLE", "REAL_TALENT_CROSSBOW", 87},
};

struct TrainingPrice {
    int onePoint;
    int fivePoints;
    std::optional<int> nextThreshold;
};

inline TrainingPrice ArcholosTrainingPrice(int base, bool weapon, bool hardcoreTeaching) {
    constexpr std::array attributes{40, 80, 120, 160};
    constexpr std::array weapons{30, 60, 90, 120};
    constexpr std::array hardcoreWeapons{20, 50, 80, 120};
    const auto& thresholds = !weapon ? attributes : hardcoreTeaching ? hardcoreWeapons : weapons;
    const auto next = std::upper_bound(thresholds.begin(), thresholds.end(), base);
    const int one = 1 + static_cast<int>(next - thresholds.begin());
    int five = one;
    for (int i = 1; i < 5; ++i) {
        const auto tier = std::upper_bound(thresholds.begin(), thresholds.end(),
                                          static_cast<std::int64_t>(base) + i);
        five += 1 + static_cast<int>(tier - thresholds.begin());
    }
    return {one, five,
        next == thresholds.end() ? std::nullopt : std::optional<int>(*next)};
}

// We recognize the two actual pricing routines in Archolos 2.0 and 2.0.1.
// Relative jump targets are hashed so unrelated scripts can move the routine.
// If an update changes the code, keep base/current values and omit the quote.
inline std::optional<std::uint32_t> TrainingRoutineFingerprint(
    std::span<const unsigned char> code, std::uint32_t start) {
    std::uint32_t hash = 2166136261u;
    const auto add = [&](unsigned char byte) { hash = (hash ^ byte) * 16777619u; };
    for (std::size_t i = 0; i < code.size();) {
        const auto opcode = code[i++];
        add(opcode);
        switch (opcode) {
        case 0: case 1: case 2: case 9: case 16: case 18: case 19: case 60: case 74:
            break;
        case 64: case 65: case 67: case 75: case 76: case 80: case 245: {
            const std::size_t operandSize = opcode == 245 ? 5 : 4;
            if (code.size() - i < operandSize) return std::nullopt;
            std::uint32_t operand = 0;
            for (unsigned shift = 0; shift < 32; shift += 8)
                operand |= static_cast<std::uint32_t>(code[i++]) << shift;
            if (opcode == 75 || opcode == 76) {
                if (operand < start || operand - start >= code.size()) return std::nullopt;
                operand -= start;
            }
            for (unsigned shift = 0; shift < 32; shift += 8)
                add(static_cast<unsigned char>(operand >> shift));
            if (opcode == 245) add(code[i++]);
            break;
        }
        default:
            return std::nullopt;
        }
    }
    return hash;
}

} // namespace CharStats
