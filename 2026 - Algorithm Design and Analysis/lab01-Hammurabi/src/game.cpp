#include "game.h"

#include <iostream>
#include <random>

#include "console_ui.h"
#include "round.h"
#include "save_system.h"

namespace {
    int SaveAndExit(const Round& round) {
        if (!save_system::SaveGame(round)) {
            std::cerr << "Failed to save the game.\n";
            return 1;
        }
        std::cout << "Game saved successfully.\n";
        return 0;
    }
}  // namespace

int game::Run() {
    std::mt19937 generator{ std::random_device{}() };
    Round round{ RandomValues{ generator } };

    // 1. Load a previous game.
    const auto has_save = save_system::HasSave();
    if (!has_save) {
        std::cerr << "Failed to check for a saved game.\n";
        return 1;
    }

    if (*has_save) {
        const auto load = console_ui::AskLoadGame();

        if (!load) {
            return 0;
        }

        if (*load) {
            const auto saved_round = save_system::LoadGame();

            if (!saved_round) {
                std::cerr << "Failed to load the game.\n";
                return 1;
            }

            round = *saved_round;
        }
    }

    // 2. Main game loop.
    while (!round.lost && round.iteration < kMaxRounds) {
        console_ui::PrintRound(round);

        // 3. Allow the player to leave.
        if (!console_ui::AskContinueGame()) {
            return SaveAndExit(round);
        }

        // 4. Read and validate player decisions.
        while (true) {
            const auto values = console_ui::ReadUserValues();

            if (!values) {
                return SaveAndExit(round);
            }

            const auto result =
                ValidateUserValues(round, *values);

            if (result != ValidationResult::Success) {
                console_ui::PrintValidationError(result);
                continue;
            }

            // 5. Simulate the next year.
            round = Round{
                round,
                *values,
                RandomValues{ generator }
            };

            break;
        }
    }

    // 6. Print the result.
    console_ui::PrintGameOver(round);

    if (!save_system::RemoveSave()) {
        std::cerr << "Failed to remove the old save.\n";
        return 1;
    }

    return 0;
}
