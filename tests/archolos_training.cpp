#include "../src/archolos_training.hpp"

#include <cstdlib>
#include <vector>

using namespace CharStats;

void Check(bool ok) { if (!ok) std::abort(); }

int main() {
    // Archolos puts +37 into the temporary delta when a trained 63% goes
    // to 100%. This is independent of the current chance with equipment.
    Check(OriginalBaseDuringPeak(100, 37) == 63);
    Check(OriginalBaseDuringPeak(100, 0) == 100);
    Check(OriginalBaseDuringPeak(100, -15) == 115);
    Check(!OriginalBaseDuringPeak(90, 100));

    const auto normal = ArcholosTrainingPrice(97, true, false);
    Check(normal.nextThreshold == 120);
    Check(TrainingAmountReachable(97, 1, 100));
    Check(!TrainingAmountReachable(97, 5, 100));
    Check(!TrainingAmountReachable(100, 1, 100));
    Check(TrainingAmountReachable(95, 5, 100));
    Check(!ReachableTrainingThreshold(normal.nextThreshold, 100));
    Check(!ReachableTrainingThreshold(100, 100));
    Check(ReachableTrainingThreshold(90, 100) == 90);
    Check(ReachableTrainingThreshold(normal.nextThreshold, std::nullopt) == 120);

    constexpr std::uint32_t teach = 816975, trainerSymbol = 41065;
    std::vector<unsigned char> code;
    auto emit = [&](unsigned char op, std::uint32_t val) {
        code.push_back(op);
        for (unsigned shift = 0; shift < 32; shift += 8)
            code.push_back(static_cast<unsigned char>(val >> shift));
    };
    emit(64, 40); emit(61, teach);
    emit(64, 90); emit(61, teach);
    emit(65, trainerSymbol); emit(61, teach);
    Check(KnownArcholosWeaponTeacherLimit(code, teach, trainerSymbol, 100, 3) == 100);
    Check(!KnownArcholosWeaponTeacherLimit(code, teach, trainerSymbol, 100));
    Check(!KnownArcholosWeaponTeacherLimit(code, teach, trainerSymbol, 90, 3));
    code[1] = 120; // An unsupported teacher is not silently capped at 100.
    Check(!KnownArcholosWeaponTeacherLimit(code, teach, trainerSymbol, 100, 3));
    code[1] = 40;
    code[20] = 67; // dynamic argument
    Check(!KnownArcholosWeaponTeacherLimit(code, teach, trainerSymbol, 100, 3));
    code.pop_back(); // truncated call
    Check(!KnownArcholosWeaponTeacherLimit(code, teach, trainerSymbol, 100, 3));
}
