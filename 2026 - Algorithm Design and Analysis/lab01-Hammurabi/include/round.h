#pragma once

#include <random>

inline constexpr int kMaxRounds = 10;

inline constexpr int kMaxLandPricePerAcre = 26;
inline constexpr int kMinLandPricePerAcre = 17;

inline constexpr int kMinBushels = 1;
inline constexpr int kMaxBushels = 6;

inline constexpr float kPlagueProbability = 0.15f;
inline constexpr double kMaxRatLossRatio = 0.07;
inline constexpr double kMaxStarvationRatio = 0.45;

inline constexpr int kFoodPerPerson = 20;
inline constexpr int kMaxAcresPerPerson = 10;
inline constexpr double kSeedsPerAcre = 0.5;

inline constexpr int kMaxNewArrivals = 50;

enum class GameRating {
	Defeat,
	Poor,
	Satisfactory,
	Good,
	Excellent
};

struct GameStatistics {
	double average_starvation_ratio = 0.0;
	double acres_per_person = 0.0;
};

struct Round;

GameStatistics CalculateStatistics(const Round& round);

GameRating EvaluateReign(const Round& round);

struct UserValues
{
	int acres_to_buy = 0;
	bool sell = false;

	int bushels_for_food = 0;
	int acres_to_plant = 0;
};

enum class ValidationResult {
	Success,
	NegativeValue,
	NotEnoughLand,
	NotEnoughBushels,
	NotEnoughWorkers,
	ResourceOverflow
};

ValidationResult ValidateUserValues(
	const Round& round,
	const UserValues& values);

struct RandomValues 
{
	int bushels_yield_per_acre = 0;
	float rat_loss_sample = 0;
	bool had_plague = false;
	int price_per_acre = 21;

	explicit RandomValues(std::mt19937& generator);
};

struct Round 
{
	int iteration = 0;

	int population = 100;
	int bushels = 2800;
	int acres = 1000;

	int starvation_deaths = 0;
	int new_arrivals = 0;
	bool had_plague = false;
	int harvested_bushels = 0;
	int bushels_eaten_by_rats = 0;
	int bushels_yield_per_acre = 0;

	double starvation_ratio = 0.0;
	double starvation_ratio_sum = 0.0;

	int price_per_acre = 21;

	bool lost = false;

	Round() = default;
	Round(const RandomValues& random_values);
	Round(const Round& prev_round, const UserValues& user_values, const RandomValues& random_values);
};
