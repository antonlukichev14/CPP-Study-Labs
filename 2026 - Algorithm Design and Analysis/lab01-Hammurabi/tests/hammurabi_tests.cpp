#include "game.h"
#include "round.h"
#include "save_system.h"

#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace {

void Check(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void CheckNear(double actual, double expected, const std::string& message) {
    Check(std::abs(actual - expected) < 1e-12, message);
}

RandomValues Events(int yield = 3, float rats = 0.0f, bool plague = false) {
    std::mt19937 generator{0};
    RandomValues values{generator};
    values.bushels_yield_per_acre = yield;
    values.rat_loss_sample = rats;
    values.had_plague = plague;
    values.price_per_acre = 17;
    return values;
}

// Every test process owns a newly created directory; real saves are never touched.
class SaveDirectory {
public:
    SaveDirectory() : previous_(std::filesystem::current_path()) {
        const auto id = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = std::filesystem::temp_directory_path() /
            ("hammurabi-tests-" + std::to_string(id) + "-" +
                std::to_string(std::random_device{}()));
        Check(std::filesystem::create_directory(path_), "Create test directory");
        std::filesystem::current_path(path_);
    }
    ~SaveDirectory() {
        std::error_code error;
        std::filesystem::current_path(previous_, error);
        // Only known test files and empty test directories are removed.
        std::filesystem::remove(path_ / "save.txt", error);
        std::filesystem::remove(path_ / "save.tmp", error);
        std::filesystem::remove(path_, error);
    }
private:
    std::filesystem::path previous_;
    std::filesystem::path path_;
};

std::string ReadSave() {
    std::ifstream file("save.txt");
    return {std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
}

void WriteSave(const std::string& text) {
    std::ofstream file("save.txt");
    file << text;
    file.close();
    Check(!file.fail(), "Write test save");
}

void TestValidation() {
    Round round;
    Check(ValidateUserValues(round, {0, false, 2000, 1000}) ==
        ValidationResult::Success, "Normal decision");
    for (const auto& values : {UserValues{-1, false, 0, 0},
        UserValues{0, false, -1, 0}, UserValues{0, false, 0, -1}}) {
        Check(ValidateUserValues(round, values) ==
            ValidationResult::NegativeValue, "Negative decision");
    }
    Check(ValidateUserValues(round, {1001, true, 0, 0}) ==
        ValidationResult::NotEnoughLand, "Cannot sell unowned land");
    Check(ValidateUserValues(round, {0, false, 0, 1001}) ==
        ValidationResult::NotEnoughLand, "Cannot plant unowned land");
    Check(ValidateUserValues(round, {1, false, 0, 1001}) ==
        ValidationResult::NotEnoughWorkers, "Worker limit");
    Check(ValidateUserValues(round, {134, false, 0, 0}) ==
        ValidationResult::NotEnoughBushels, "Purchase limit");
    Check(ValidateUserValues(round, {0, false, 2800, 1}) ==
        ValidationResult::NotEnoughBushels, "Food and seeds share the store");
    Check(ValidateUserValues(round, {0, false, 2799, 1}) ==
        ValidationResult::Success, "Odd acreage rounds seed cost up");
    Check(ValidateUserValues(round, {1000, true, 23800, 0}) ==
        ValidationResult::Success, "Sale finances food at current price");

    round.acres = 100000000;
    round.price_per_acre = 26;
    Check(ValidateUserValues(round, {100000000, true, 0, 0}) ==
        ValidationResult::ResourceOverflow, "Large sale must not overflow int");
    round.acres = std::numeric_limits<int>::max();
    Check(ValidateUserValues(round, {1, false, 0, 0}) ==
        ValidationResult::ResourceOverflow, "Land addition overflow");
    round.bushels = std::numeric_limits<int>::max();
    Check(ValidateUserValues(round, {0, false, 0, 1}) ==
        ValidationResult::ResourceOverflow, "Reserve space for harvest");
    Check(ValidateUserValues(round, {0, false, 0, 0}) ==
        ValidationResult::Success, "Resource limit itself is valid");
    round.population = std::numeric_limits<int>::max();
    Check(ValidateUserValues(round, {0, false, 0, 1000000000}) ==
        ValidationResult::ResourceOverflow, "Wide worker and harvest products");

    round = Round{};
    round.bushels = std::numeric_limits<int>::max();
    const Round next{round, {0, false, 2000, 0}, Events()};
    Check(next.bushels == std::numeric_limits<int>::max() - 2000,
        "Large valid stock survives simulation exactly");
}

void TestRounds() {
    Round start;
    Check(start.population == 100 && start.bushels == 2800 &&
        start.acres == 1000 && start.iteration == 0, "Initial resources");
    const Round normal{start, {0, false, 2000, 1000}, Events()};
    Check(normal.iteration == 1 && normal.harvested_bushels == 3000 &&
        normal.bushels == 3300 && normal.new_arrivals == 12 &&
        normal.population == 112 && !normal.lost, "Normal year economics");
    const Round buy{start, {10, false, 2000, 100}, Events()};
    Check(buy.acres == 1010 && buy.bushels == 840 && buy.price_per_acre == 17,
        "Purchase uses previous price, next report uses new price");
    const Round sell{start, {10, true, 2000, 100}, Events()};
    Check(sell.acres == 990 && sell.bushels == 1260, "Sale economics");
    const Round odd{start, {0, false, 2000, 1}, Events()};
    Check(odd.bushels == 802, "One acre costs one whole bushel of seeds");
    const Round rats{start, {0, false, 2000, 1000}, Events(3, 1.0f)};
    Check(rats.bushels_eaten_by_rats == 231 && rats.bushels == 3069,
        "Rat losses stop at seven percent of stock including harvest");
    const Round threshold{start, {0, false, 1100, 0}, Events()};
    Check(threshold.starvation_deaths == 45 && !threshold.lost,
        "Exactly 45 percent starvation is survivable");
    CheckNear(threshold.starvation_ratio, 0.45, "Starvation fraction");
    const Round defeat{start, {0, false, 1080, 0}, Events(3, 0.0f, true)};
    Check(defeat.starvation_deaths == 46 && defeat.lost &&
        defeat.new_arrivals == 0 && !defeat.had_plague,
        "More than 45 percent ends year before immigration and plague");
    const Round extinct{start, {}, Events()};
    Check(extinct.population == 0 && extinct.lost, "Starvation extinction");
    const Round no_arrivals{start, {0, false, 2000, 0}, Events(6)};
    Check(no_arrivals.new_arrivals == 0, "Immigration lower clamp");
    start.bushels = 10000;
    const Round many_arrivals{start, {0, false, 2000, 0}, Events(1)};
    Check(many_arrivals.new_arrivals == 50, "Immigration upper clamp");
    start.population = 101;
    start.bushels = 3220;
    const Round plague{start, {0, false, 2020, 0}, Events(6, 0.0f, true)};
    Check(plague.had_plague && plague.population == 50,
        "Plague rounds the remaining odd population down");
    start.population = 1;
    start.bushels = 1220;
    const Round plague_extinction{start, {0, false, 20, 0}, Events(6, 0.0f, true)};
    Check(plague_extinction.population == 0 && plague_extinction.lost,
        "Plague can eliminate the last inhabitant");

    Round reign;
    reign.bushels = 10000;
    for (int year = 1; year <= kMaxRounds; ++year) {
        const int food = reign.population * kFoodPerPerson;
        const int plant = reign.population * kMaxAcresPerPerson < reign.acres ?
            reign.population * kMaxAcresPerPerson : reign.acres;
        reign = Round{reign, {0, false, food, plant}, Events(6)};
        Check(reign.iteration == year && !reign.lost, "Complete ten-year reign");
    }
}

void TestRatings() {
    Round round;
    CheckNear(CalculateStatistics(round).average_starvation_ratio, 0.0,
        "No division by zero before first year");
    round.iteration = 10;
    const auto rating = [&round](double p, int acres) {
        round.starvation_ratio_sum = p * 10;
        round.acres = acres;
        return EvaluateReign(round);
    };
    Check(rating(0.34, 600) == GameRating::Poor, "Poor rating");
    Check(rating(0.33, 600) == GameRating::Satisfactory, "Strict 33 percent boundary");
    Check(rating(0.34, 700) == GameRating::Satisfactory, "Strict seven acres boundary");
    Check(rating(0.11, 800) == GameRating::Satisfactory, "Satisfactory rating");
    Check(rating(0.10, 800) == GameRating::Good, "Strict ten percent boundary");
    Check(rating(0.11, 900) == GameRating::Good, "Strict nine acres boundary");
    Check(rating(0.04, 900) == GameRating::Good, "Good rating");
    Check(rating(0.03, 900) == GameRating::Excellent, "Strict three percent boundary");
    Check(rating(0.04, 1000) == GameRating::Excellent, "Strict ten acres boundary");
    round.lost = true;
    round.population = 0;
    Check(EvaluateReign(round) == GameRating::Defeat, "Defeat overrides statistics");
    CheckNear(CalculateStatistics(round).acres_per_person, 0.0,
        "No division by zero for extinction");
}

void TestRandom() {
    std::mt19937 first{42};
    std::mt19937 second{42};
    const auto initial = first;
    for (int i = 0; i < 1000; ++i) {
        const RandomValues a{first};
        const RandomValues b{second};
        Check(a.bushels_yield_per_acre == b.bushels_yield_per_acre &&
            a.rat_loss_sample == b.rat_loss_sample && a.had_plague == b.had_plague &&
            a.price_per_acre == b.price_per_acre, "Equal seeds reproduce events");
        Check(a.bushels_yield_per_acre >= 1 && a.bushels_yield_per_acre <= 6 &&
            a.rat_loss_sample >= 0.0f && a.rat_loss_sample <= 1.0f &&
            a.price_per_acre >= 17 && a.price_per_acre <= 26, "Random value ranges");
        std::mt19937 independent{123};
        const RandomValues unused{independent};
        Check(first == second, "Independent generator cannot change another sequence");
    }
    Check(first != initial, "Generator advances instead of reseeding each year");
}

void TestSaves() {
    SaveDirectory directory;
    Check(save_system::HasSave() == false && !save_system::LoadGame(), "Missing save");
    Round start;
    Check(save_system::SaveGame(start), "Save first year");
    const auto first = save_system::LoadGame();
    Check(first && first->bushels == 2800, "Load first year");
    const Round next{start, {0, false, 1100, 1000}, Events(3, 1.0f, true)};
    Check(save_system::SaveGame(next), "Replace existing save");
    const auto loaded = save_system::LoadGame();
    Check(loaded.has_value(), "Load replacement");
    Check(loaded->iteration == next.iteration && loaded->population == next.population &&
        loaded->bushels == next.bushels && loaded->acres == next.acres &&
        loaded->starvation_deaths == next.starvation_deaths &&
        loaded->new_arrivals == next.new_arrivals && loaded->had_plague == next.had_plague &&
        loaded->harvested_bushels == next.harvested_bushels &&
        loaded->bushels_eaten_by_rats == next.bushels_eaten_by_rats &&
        loaded->bushels_yield_per_acre == next.bushels_yield_per_acre &&
        loaded->starvation_ratio == next.starvation_ratio &&
        loaded->starvation_ratio_sum == next.starvation_ratio_sum &&
        loaded->price_per_acre == next.price_per_acre && loaded->lost == next.lost,
        "All fields round-trip without loss of floating point precision");
    Check(!std::filesystem::exists("save.tmp"), "No staging file after replacement");
    const auto original = ReadSave();
    std::filesystem::create_directory("save.tmp");
    Check(!save_system::SaveGame(start) && ReadSave() == original,
        "Staging failure preserves previous save");
    std::filesystem::remove("save.tmp");
#ifdef _WIN32
    const HANDLE lock = CreateFileW(L"save.txt", GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    Check(lock != INVALID_HANDLE_VALUE, "Lock replacement target");
    const bool saved = save_system::SaveGame(start);
    CloseHandle(lock);
    Check(!saved && ReadSave() == original && !std::filesystem::exists("save.tmp"),
        "Replacement failure preserves previous save and removes staging file");
#endif
    Round invalid = start;
    invalid.lost = true;
    Check(!save_system::SaveGame(invalid) && ReadSave() == original,
        "Invalid state cannot replace a usable save");

    const std::vector<std::string> valid = {"HAMMURABI 1", "1", "112", "3300",
        "1000", "0", "12", "0", "3000", "0", "3", "0", "0", "21", "0"};
    const auto serialize = [](const std::vector<std::string>& fields) {
        std::string text;
        for (const auto& field : fields) {
            text += field + '\n';
        }
        return text;
    };
    WriteSave(serialize(valid) + "  \n");
    Check(save_system::LoadGame().has_value(), "Trailing whitespace is allowed");
    const std::vector<std::pair<int, std::string>> corruptions = {
        {0, "OTHER 1"}, {0, "HAMMURABI 2"}, {1, "-1"}, {1, "10"},
        {2, "0"}, {2, "-1"}, {2, "2147483648"}, {3, "-1"}, {4, "-1"},
        {5, "-1"}, {6, "-1"}, {6, "51"}, {7, "2"}, {8, "-1"}, {9, "-1"},
        {10, "0"}, {10, "7"}, {11, "-0.1"}, {11, "0.46"}, {11, "nan"},
        {12, "-0.1"}, {12, "0.451"}, {12, "inf"}, {12, "0.2"},
        {13, "16"}, {13, "27"}, {14, "1"}, {14, "2"}
    };
    for (const auto& [index, value] : corruptions) {
        auto fields = valid;
        fields[index] = value;
        WriteSave(serialize(fields));
        Check(!save_system::LoadGame(), "Reject invalid field " +
            std::to_string(index) + " = " + value);
    }
    for (const auto& text : {std::string{}, std::string{"HAMMURABI 1\n1\n"},
        serialize(valid) + "unexpected"}) {
        WriteSave(text);
        Check(!save_system::LoadGame(), "Reject empty, truncated or trailing data");
    }
    auto fields = valid;
    fields[1] = "0";
    WriteSave(serialize(fields));
    Check(!save_system::LoadGame(), "First year must not contain prior events");
    Check(save_system::RemoveSave() && save_system::RemoveSave(), "Removal is idempotent");
}

class ConsoleSession {
public:
    explicit ConsoleSession(const std::string& input) : input_(input),
        old_input_(std::cin.rdbuf(input_.rdbuf())),
        old_output_(std::cout.rdbuf(output_.rdbuf())),
        old_error_(std::cerr.rdbuf(error_.rdbuf())) {
        std::cin.clear();
    }
    ~ConsoleSession() {
        std::cin.rdbuf(old_input_);
        std::cout.rdbuf(old_output_);
        std::cerr.rdbuf(old_error_);
        std::cin.clear();
    }
    std::string Output() const { return output_.str(); }
private:
    std::istringstream input_;
    std::ostringstream output_;
    std::ostringstream error_;
    std::streambuf* old_input_;
    std::streambuf* old_output_;
    std::streambuf* old_error_;
};

void TestGame() {
    SaveDirectory directory;
    {
        ConsoleSession console{"n\n"};
        Check(game::Run() == 0, "Exit at start saves progress");
        const auto saved = save_system::LoadGame();
        Check(saved && saved->iteration == 0, "Saved at start of first year");
    }
    {
        ConsoleSession console{"y\nn\n"};
        Check(game::Run() == 0 && console.Output().find("Load saved game?") != std::string::npos,
            "Restart offers to load and can exit again");
    }
    {
        ConsoleSession console{"y\ny\nn\nn\ntext\n-1\n0\nn\nn\n0\n0\n"};
        Check(game::Run() == 0, "Invalid decisions allow re-entry");
        Check(console.Output().find("Enter an integer.") != std::string::npos &&
            console.Output().find("Values cannot be negative.") != std::string::npos &&
            console.Output().find("Years ruled: 1") != std::string::npos &&
            save_system::HasSave() == false, "Defeat removes old save");
    }
    {
        ConsoleSession console{"y\nn\n"};
        Check(game::Run() == 0, "EOF during decisions exits successfully");
        const auto saved = save_system::LoadGame();
        Check(saved && saved->iteration == 0, "EOF saves unchanged round");
    }
    Round last;
    last.iteration = 9;
    last.bushels = 10000;
    last.bushels_yield_per_acre = 3;
    Check(save_system::SaveGame(last), "Prepare last year");
    {
        ConsoleSession console{"n\nn\n"};
        Check(game::Run() == 0, "Declining load starts a new game");
        const auto saved = save_system::LoadGame();
        Check(saved && saved->iteration == 0, "New game resets iteration");
    }
    Check(save_system::SaveGame(last), "Restore last year");
    {
        ConsoleSession console{"y\ny\nn\nn\n2000\n0\n"};
        Check(game::Run() == 0 && console.Output().find("Years ruled: 10") != std::string::npos &&
            save_system::HasSave() == false, "Tenth year ends game and removes old save");
    }
    WriteSave("broken save");
    {
        ConsoleSession console{"y\n"};
        Check(game::Run() == 1 && ReadSave() == "broken save",
            "Loading corrupt save reports failure without overwriting it");
    }
}

}  // namespace

int main(int argc, char** argv) {
    try {
        Check(argc == 2, "Pass a test suite name");
        const std::string suite = argv[1];
        if (suite == "validation") TestValidation();
        else if (suite == "rounds") TestRounds();
        else if (suite == "ratings") TestRatings();
        else if (suite == "random") TestRandom();
        else if (suite == "saves") TestSaves();
        else if (suite == "game") TestGame();
        else throw std::runtime_error("Unknown test suite");
        std::cout << suite << " passed\n";
        return 0;
    }
    catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
