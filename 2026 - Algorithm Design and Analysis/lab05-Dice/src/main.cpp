#include "dice.h"

#include <iostream>
#include <random>

int main() {
    std::mt19937 generator(std::random_device{}());
    for (int sides : {6, 10}) {
        for (int count : {1, 2, 3}) {
            const DiceSpec spec{{{count, sides}}, 0};
            std::cout << count << 'd' << sides << ": ";
            for (int i = 0; i < 10; ++i) {
                std::cout << dice(spec, generator) << ' ';
            }
            std::cout << '\n';
        }
    }
    const DiceSpec mixed{{{2, 6}, {3, 10}}, 2};
    std::cout << "2d6 + 3d10 + 2 [7..44]: " << dice(mixed, generator) << '\n';
    const DiceSpec penalty{{{1, 20}}, -3};
    std::cout << "1d20 - 3 [-2..17]: " << dice(penalty) << '\n';
}
