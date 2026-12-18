#include "dice.h"

#include <limits>
#include <stdexcept>

namespace {

void Validate(const DiceSpec& spec) {
    long long maximum = spec.modifier;
    for (const auto& group : spec.groups) {
        if (group.count < 0 || group.sides <= 0) {
            throw std::invalid_argument("Dice count must be nonnegative and sides positive");
        }
        // The previous maximum fits int; one int*int product fits long long.
        maximum += static_cast<long long>(group.count) * group.sides;
        if (maximum > std::numeric_limits<int>::max()) {
            throw std::overflow_error("A possible dice result exceeds int");
        }
    }
}

}  // namespace

int dice(const DiceSpec& spec, std::mt19937& generator) {
    Validate(spec);
    int result = spec.modifier;
    for (const auto& group : spec.groups) {
        std::uniform_int_distribution<int> distribution(1, group.sides);
        for (int i = 0; i < group.count; ++i) {
            result += distribution(generator);
        }
    }
    return result;
}

int dice(const DiceSpec& spec) {
    static std::mt19937 generator(std::random_device{}());
    return dice(spec, generator);
}
