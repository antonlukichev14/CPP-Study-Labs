#include "save_system.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <string>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace {
    constexpr char kSavePath[] = "save.txt";
    constexpr char kTemporarySavePath[] = "save.tmp";
    constexpr int kSaveVersion = 1;

    bool IsValidSave(const Round& round) {
        // Allow for rounding when summing yearly ratios (for example 10 * 0.45).
        constexpr double kTolerance = 1e-12;
        if (round.iteration < 0 || round.iteration >= kMaxRounds ||
            round.population <= 0 || round.bushels < 0 || round.acres < 0 ||
            round.starvation_deaths < 0 ||
            round.new_arrivals < 0 || round.new_arrivals > kMaxNewArrivals ||
            round.harvested_bushels < 0 || round.bushels_eaten_by_rats < 0 ||
            round.price_per_acre < kMinLandPricePerAcre ||
            round.price_per_acre > kMaxLandPricePerAcre ||
            !std::isfinite(round.starvation_ratio) ||
            !std::isfinite(round.starvation_ratio_sum) ||
            round.starvation_ratio < 0.0 ||
            round.starvation_ratio > kMaxStarvationRatio ||
            round.starvation_ratio_sum < 0.0 ||
            round.starvation_ratio_sum > round.iteration * kMaxStarvationRatio + kTolerance ||
            round.starvation_ratio_sum + kTolerance < round.starvation_ratio ||
            round.lost) {
            return false;
        }

        if (round.iteration == 0) {
            return round.starvation_deaths == 0 && round.new_arrivals == 0 &&
                !round.had_plague && round.harvested_bushels == 0 &&
                round.bushels_eaten_by_rats == 0 && round.bushels_yield_per_acre == 0 &&
                round.starvation_ratio == 0.0 && round.starvation_ratio_sum == 0.0;
        }

        return round.bushels_yield_per_acre >= kMinBushels &&
            round.bushels_yield_per_acre <= kMaxBushels &&
            (round.starvation_deaths == 0) == (round.starvation_ratio == 0.0) &&
            round.starvation_ratio_sum <= round.starvation_ratio +
                (round.iteration - 1) * kMaxStarvationRatio + kTolerance;
    }

    void RemoveTemporarySave() {
        std::error_code error;
        std::filesystem::remove(kTemporarySavePath, error);
    }

    bool ReplaceSave() {
#ifdef _WIN32
        // filesystem::rename cannot replace an existing file on Windows.
        return MoveFileExW(L"save.tmp", L"save.txt",
            MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
        std::error_code error;
        std::filesystem::rename(kTemporarySavePath, kSavePath, error);
        return !error;
#endif
    }

}  // namespace

std::optional<bool> save_system::HasSave() {
    std::error_code error;
    const bool exists = std::filesystem::exists(kSavePath, error);
    if (error) {
        return std::nullopt;
    }
    return exists;
}

bool save_system::SaveGame(const Round& round) {
    if (!IsValidSave(round)) {
        return false;
    }

    std::ofstream file(kTemporarySavePath);

    if (!file) {
        return false;
    }

    file << "HAMMURABI " << kSaveVersion << '\n';

    file << std::setprecision(
        std::numeric_limits<double>::max_digits10);

    file
        << round.iteration << '\n'
        << round.population << '\n'
        << round.bushels << '\n'
        << round.acres << '\n'
        << round.starvation_deaths << '\n'
        << round.new_arrivals << '\n'
        << round.had_plague << '\n'
        << round.harvested_bushels << '\n'
        << round.bushels_eaten_by_rats << '\n'
        << round.bushels_yield_per_acre << '\n'
        << round.starvation_ratio << '\n'
        << round.starvation_ratio_sum << '\n'
        << round.price_per_acre << '\n'
        << round.lost << '\n';

    file.close();

    if (file.fail()) {
        RemoveTemporarySave();
        return false;
    }

    if (!ReplaceSave()) {
        RemoveTemporarySave();
        return false;
    }

    return true;
}

std::optional<Round> save_system::LoadGame() {
    std::ifstream file(kSavePath);

    if (!file) {
        return std::nullopt;
    }

    std::string magic;
    int version = 0;

    if (!(file >> magic >> version) ||
        magic != "HAMMURABI" ||
        version != kSaveVersion) {
        return std::nullopt;
    }

    Round round;

    if (!(file
        >> round.iteration
        >> round.population
        >> round.bushels
        >> round.acres
        >> round.starvation_deaths
        >> round.new_arrivals
        >> round.had_plague
        >> round.harvested_bushels
        >> round.bushels_eaten_by_rats
        >> round.bushels_yield_per_acre
        >> round.starvation_ratio
        >> round.starvation_ratio_sum
        >> round.price_per_acre
        >> round.lost)) {

        return std::nullopt;
    }

    file >> std::ws;
    if (!file.eof() || file.bad() || !IsValidSave(round)) {
        return std::nullopt;
    }

    return round;
}

bool save_system::RemoveSave() {
    std::error_code error;

    std::filesystem::remove(kSavePath, error);

    return !error;
}
