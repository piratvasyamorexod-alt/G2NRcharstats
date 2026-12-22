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

inline constexpr std::array<const char*, 4> PeakTrainingDeltas{
    "AIVAR_1H", "AIVAR_2H", "AIVAR_BOW", "AIVAR_CBOW"
};

// SPELL_CAST_PEAK records (100 - old value) before replacing the
// training counter with 100. BUFF_PEAK_REMOVE subtracts that same delta.
inline std::optional<int> OriginalBaseDuringPeak(int live, int delta) {
    const auto old = static_cast<std::int64_t>(live) - delta;
    return old < 0 || old > 10000 ? std::nullopt : std::optional<int>(static_cast<int>(old));
}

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

inline std::uint32_t ReadCodeWord(std::span<const unsigned char> code, std::size_t offset) {
    std::uint32_t value = 0;
    for (unsigned shift = 0; shift < 32; shift += 8)
        value |= static_cast<std::uint32_t>(code[offset++]) << shift;
    return value;
}

// For the profiled Archolos scripts, every stock trainer's last argument
// is an immediate cap or the one typed VolFzacke cap constant. Refuse to
// claim an overall limit when the call-site profile changes.
inline std::optional<int> KnownArcholosWeaponTeacherLimit(
    std::span<const unsigned char> code, std::uint32_t teachAddress,
    std::uint32_t capSymbol, int capValue, unsigned expectedCalls = 200) {
    constexpr std::array allowed{30, 40, 60, 75, 80, 90, 100};
    if (!teachAddress || capValue != 100 || code.size() < 10) return std::nullopt;
    unsigned count = 0;
    int greatest = 0;
    for (std::size_t i = 5; i <= code.size() - 5; ++i) {
        if (code[i] != 61 || ReadCodeWord(code, i + 1) != teachAddress) continue;
        const auto operand = ReadCodeWord(code, i - 4);
        int limit = 0;
        if (code[i - 5] == 64 && operand <= 100) {
            limit = static_cast<int>(operand);
            if (std::find(allowed.begin(), allowed.end(), limit) == allowed.end()) return std::nullopt;
        } else if (code[i - 5] == 65 && operand == capSymbol) {
            limit = capValue;
        } else {
            return std::nullopt;
        }
        greatest = (std::max)(greatest, limit);
        ++count;
    }
    return count == expectedCalls && greatest == 100 ? std::optional<int>(greatest) : std::nullopt;
}

inline bool TrainingAmountReachable(int base, int amount, std::optional<int> limit) {
    return amount > 0 && (!limit || static_cast<std::int64_t>(base) + amount <= *limit);
}

inline std::optional<int> ReachableTrainingThreshold(std::optional<int> threshold, std::optional<int> limit) {
    // At the cap a trainer cannot buy the next point at the new price.
    return threshold && (!limit || *threshold < *limit) ? threshold : std::nullopt;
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
