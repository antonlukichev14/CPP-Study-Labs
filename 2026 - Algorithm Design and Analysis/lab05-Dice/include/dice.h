#ifndef LAB05_DICE_H_
#define LAB05_DICE_H_

#include <random>
#include <vector>

struct DiceGroup {
    int count;
    int sides;
};

struct DiceSpec {
    std::vector<DiceGroup> groups;
    int modifier = 0;
};

// Every die is uniform on [1, sides]. The modifier is added once to the sum.
// Invalid groups or a possible int overflow are rejected before rolling.
int dice(const DiceSpec& spec, std::mt19937& generator);

// Uses a generator seeded once on the first call.
int dice(const DiceSpec& spec);

#endif  // LAB05_DICE_H_
