#include "round.h"
#include "random_utils.h"

#include <cstdint>
#include <cmath>
#include <algorithm>
#include <cassert>
#include <limits>

GameStatistics CalculateStatistics(const Round& round) {
    GameStatistics statistics;

    if (round.iteration > 0) {
        statistics.average_starvation_ratio =
            round.starvation_ratio_sum / round.iteration;
    }

    if (round.population > 0) {
        statistics.acres_per_person =
            static_cast<double>(round.acres) /
            round.population;
    }

    return statistics;
}

GameRating EvaluateReign(const Round& round) {
    if (round.lost) {
        return GameRating::Defeat;
    }

    const auto statistics = CalculateStatistics(round);

    const double p = statistics.average_starvation_ratio;
    const double l = statistics.acres_per_person;

    if (p > 0.33 && l < 7.0) {
        return GameRating::Poor;
    }

    if (p > 0.10 && l < 9.0) {
        return GameRating::Satisfactory;
    }

    if (p > 0.03 && l < 10.0) {
        return GameRating::Good;
    }

    return GameRating::Excellent;
}

ValidationResult ValidateUserValues(
    const Round& round,
    const UserValues& values) {

    if (values.acres_to_buy < 0 ||
        values.bushels_for_food < 0 ||
        values.acres_to_plant < 0) {
        return ValidationResult::NegativeValue;
    }

    if (values.acres_to_buy > round.acres && values.sell) {
        return ValidationResult::NotEnoughLand;
    }

    const std::int64_t available_acres =
        std::int64_t{ round.acres }
    + values.acres_to_buy * (values.sell ? -1 : 1);

    const std::int64_t available_bushels =
        std::int64_t{ round.bushels }
    + std::int64_t{ values.acres_to_buy } * round.price_per_acre * (values.sell ? 1 : -1);

    if (values.acres_to_plant > available_acres) {
        return ValidationResult::NotEnoughLand;
    }

    if (values.acres_to_plant >
        std::int64_t{ round.population } * kMaxAcresPerPerson) {
        return ValidationResult::NotEnoughWorkers;
    }

    const std::int64_t seeds = static_cast<std::int64_t>(
        std::ceil(values.acres_to_plant * kSeedsPerAcre));

    const std::int64_t required_bushels =
        values.bushels_for_food + seeds;

    if (available_bushels < required_bushels) {
        return ValidationResult::NotEnoughBushels;
    }

    // Reserve room for any possible harvest before the random events are drawn.
    constexpr auto kResourceLimit = std::numeric_limits<int>::max();
    const std::int64_t max_harvest =
        std::int64_t{ values.acres_to_plant } * kMaxBushels;
    if (available_acres > kResourceLimit ||
        available_bushels > kResourceLimit ||
        available_bushels - required_bushels + max_harvest > kResourceLimit) {
        return ValidationResult::ResourceOverflow;
    }

    return ValidationResult::Success;
}

RandomValues::RandomValues(std::mt19937& generator)
{
	bushels_yield_per_acre = random_utils::RandomInt(generator, kMinBushels, kMaxBushels);
	rat_loss_sample = random_utils::RandomFloat(generator, 0, 1);
	had_plague = random_utils::RandomEvent(generator, kPlagueProbability);
	price_per_acre = random_utils::RandomInt(generator, kMinLandPricePerAcre, kMaxLandPricePerAcre);
}

Round::Round(const RandomValues& random_values) { this->price_per_acre = random_values.price_per_acre; }

Round::Round(
    const Round& prev_round,
    const UserValues& user_values,
    const RandomValues& random_values)
    : iteration(prev_round.iteration + 1),
    population(prev_round.population),
    bushels(prev_round.bushels),
    acres(prev_round.acres),
    starvation_ratio_sum(prev_round.starvation_ratio_sum),
    price_per_acre(random_values.price_per_acre)
{
    assert(prev_round.population > 0);
    assert(!prev_round.lost && prev_round.iteration < kMaxRounds);

    assert(ValidateUserValues(prev_round, user_values)
        == ValidationResult::Success);

    // 1. Land trading.
    acres = static_cast<int>(std::int64_t{ acres } + user_values.acres_to_buy
        * (user_values.sell ? -1 : 1));

    std::int64_t remaining_bushels = std::int64_t{ bushels }
        - std::int64_t{ user_values.acres_to_buy }
        * prev_round.price_per_acre * (user_values.sell ? -1 : 1);

    // 2. Food and seeds.
    remaining_bushels -= user_values.bushels_for_food;

    remaining_bushels -= static_cast<std::int64_t>(
        std::ceil(user_values.acres_to_plant * kSeedsPerAcre));

    // 3. Harvest.
    bushels_yield_per_acre =
        random_values.bushels_yield_per_acre;

    harvested_bushels = static_cast<int>(
        std::int64_t{ user_values.acres_to_plant } * random_values.bushels_yield_per_acre);

    bushels = static_cast<int>(remaining_bushels + harvested_bushels);

    // 4. Rats.
    const int max_rat_loss = static_cast<int>(
        bushels * kMaxRatLossRatio);

    bushels_eaten_by_rats = std::min(
        max_rat_loss,
        static_cast<int>(
            random_values.rat_loss_sample * (max_rat_loss + 1)));

    bushels -= bushels_eaten_by_rats;

    // 5. Starvation.
    const int fed_population =
        user_values.bushels_for_food / kFoodPerPerson;

    starvation_deaths = std::max(
        0, population - fed_population);

    starvation_ratio =
        static_cast<double>(starvation_deaths) / population;

    starvation_ratio_sum += starvation_ratio;

    population -= starvation_deaths;

    // 6. Immediate defeat.
    if (starvation_ratio > kMaxStarvationRatio ||
        population == 0) {
        lost = true;
        return;
    }

    // 7. Immigration.
    const double arrivals =
        starvation_deaths / 2.0
        + (5.0 - random_values.bushels_yield_per_acre) * bushels / 600.0
        + 1.0;

    new_arrivals = static_cast<int>(
        std::clamp(arrivals, 0.0,
            static_cast<double>(kMaxNewArrivals)));

    population += new_arrivals;

    // 8. Plague.
    had_plague = random_values.had_plague;

    if (had_plague) {
        population /= 2;
    }

    lost = population == 0;
}
