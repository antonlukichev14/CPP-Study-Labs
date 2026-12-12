#pragma once

#include <random>

namespace random_utils {
	inline int RandomInt(std::mt19937& generator, int min, int max) {
		std::uniform_int_distribution<int> distribution(min, max);
		return distribution(generator);
	}

	inline bool RandomEvent(std::mt19937& generator, double probability) {
		std::bernoulli_distribution distribution(probability);
		return distribution(generator);
	}

	inline float RandomFloat(std::mt19937& generator, float min, float max) {
		std::uniform_real_distribution<float> distribution(min, max);
		return distribution(generator);
	}
}
