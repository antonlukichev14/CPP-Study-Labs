#include "console_ui.h"

#include <iostream>
#include <string>
#include <string_view>
#include <sstream>

namespace {
    std::optional<bool> ReadYesNo(std::string_view prompt) {
        while (true) {
            std::cout << prompt << " [y/n]: ";
            std::string answer;

            if (!std::getline(std::cin, answer)) {
                return std::nullopt;
            }

            if (answer == "y" || answer == "Y") {
                return true;
            }

            if (answer == "n" || answer == "N") {
                return false;
            }

            std::cout << "Enter y or n.\n";
        }
    }

    std::optional<int> ReadInt(std::string_view prompt) {
        while (true) {
            std::cout << prompt;
            std::string line;

            if (!std::getline(std::cin, line)) {
                return std::nullopt;
            }

            std::istringstream stream(line);

            int value;
            char extra;

            if (stream >> value && !(stream >> extra)) {
                return value;
            }

            std::cout << "Enter an integer.\n";
        }
    }
}

void console_ui::PrintRound(const Round& round) {
    std::cout << "\nMy lord, let me report to you.\n";

    std::cout << "Year: "
        << round.iteration + 1 << '\n';

    if (round.starvation_deaths > 0) {
        std::cout << "Starvation deaths: "
            << round.starvation_deaths << '\n';
    }

    if (round.new_arrivals > 0) {
        std::cout << "New arrivals: "
            << round.new_arrivals << '\n';
    }

    if (round.had_plague) {
        std::cout << "A plague struck the city!\n";
    }

    std::cout
        << "Population: " << round.population << '\n'
        << "Harvest: " << round.harvested_bushels << '\n'
        << "Yield per acre: "
        << round.bushels_yield_per_acre << '\n'
        << "Rat losses: "
        << round.bushels_eaten_by_rats << '\n'
        << "Stored bushels: " << round.bushels << '\n'
        << "Land: " << round.acres << '\n'
        << "Price per acre: "
        << round.price_per_acre << '\n';
}

void console_ui::PrintValidationError(
    ValidationResult result) {

    switch (result) {
    case ValidationResult::Success:
        break;

    case ValidationResult::NegativeValue:
        std::cout << "Values cannot be negative.\n";
        break;

    case ValidationResult::NotEnoughLand:
        std::cout << "Not enough land.\n";
        break;

    case ValidationResult::NotEnoughBushels:
        std::cout << "Not enough bushels.\n";
        break;

    case ValidationResult::NotEnoughWorkers:
        std::cout << "Not enough workers.\n";
        break;

    case ValidationResult::ResourceOverflow:
        std::cout << "These decisions would exceed the resource limit. Enter smaller values.\n";
        break;
    }
}

std::optional<UserValues> console_ui::ReadUserValues() {
    UserValues values;

    const auto buy_land = ReadYesNo("Do you wish to buy land?");
    if (!buy_land) {
        return std::nullopt;
    }

    if (*buy_land) {
        const auto acres = ReadInt("How many acres do you wish to buy? ");
        if (!acres) {
            return std::nullopt;
        }
        values.acres_to_buy = *acres;
    }
    else {
        const auto sell_land = ReadYesNo("Do you wish to sell land?");
        if (!sell_land) {
            return std::nullopt;
        }

        if (*sell_land) {
            const auto acres = ReadInt("How many acres do you wish to sell? ");
            if (!acres) {
                return std::nullopt;
            }
            values.acres_to_buy = *acres;
            values.sell = true;
        }
    }

    const auto bushels = ReadInt("How many bushels do you wish to feed your people? ");
    if (!bushels) {
        return std::nullopt;
    }
    values.bushels_for_food = *bushels;

    const auto acres_to_plant = ReadInt("How many acres do you wish to plant? ");
    if (!acres_to_plant) {
        return std::nullopt;
    }
    values.acres_to_plant = *acres_to_plant;

    return values;
}

bool console_ui::AskContinueGame() {
    return ReadYesNo("Continue playing?").value_or(false);
}

std::optional<bool> console_ui::AskLoadGame() {
    return ReadYesNo("Load saved game?");
}

void console_ui::PrintGameOver(const Round& round) {
    const auto statistics = CalculateStatistics(round);

    std::cout
        << "\nYour reign has ended.\n"
        << "Years ruled: " << round.iteration << '\n'
        << "Population: " << round.population << '\n'
        << "Stored bushels: " << round.bushels << '\n'
        << "Land: " << round.acres << '\n'
        << "Average starvation: "
        << statistics.average_starvation_ratio * 100.0
        << "%\n";

    if (round.population > 0) {
        std::cout << "Acres per person: "
            << statistics.acres_per_person << '\n';
    }

    switch (EvaluateReign(round)) {
    case GameRating::Defeat:
        std::cout << "Your reign has ended in disaster.\n";
        break;

    case GameRating::Poor:
        std::cout << "The people have banished you.\n";
        break;

    case GameRating::Satisfactory:
        std::cout << "The people reject your rule.\n";
        break;

    case GameRating::Good:
        std::cout << "You were a capable ruler.\n";
        break;

    case GameRating::Excellent:
        std::cout << "You were an outstanding ruler!\n";
        break;
    }
}
