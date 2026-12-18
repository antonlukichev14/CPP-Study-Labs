#include "dice.h"

#include <charconv>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <stdexcept>
#include <vector>

namespace {

constexpr std::uint32_t kSeed = 20261219;
constexpr int kDefaultTrials = 1000000;

int ParseTrials(const char* text) {
    int trials = 0;
    const char* end = text + std::strlen(text);
    const auto parsed = std::from_chars(text, end, trials);
    if (parsed.ec != std::errc{} || parsed.ptr != end || trials <= 0) {
        throw std::invalid_argument("Trials must be a positive int");
    }
    return trials;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc > 3) {
            throw std::invalid_argument(
                "Usage: lab05_experiment [output_directory] [trials_per_specification]");
        }
        const std::filesystem::path directory = argc >= 2 ? argv[1] :
            "lab05-Dice/experiments/results";
        const int trials = argc == 3 ? ParseTrials(argv[2]) : kDefaultTrials;
        std::filesystem::create_directories(directory);
        std::ofstream metadata(directory / "experiment.txt");
        metadata.exceptions(std::ios::badbit | std::ios::failbit);
        metadata << "build=" << LAB05_BUILD_TYPE << '\n';
#ifdef _MSC_VER
        metadata << "compiler=MSVC " << _MSC_FULL_VER << '\n';
#else
        metadata << "compiler=" << __VERSION__ << '\n';
#endif
        metadata << "generator=std::mt19937\ndistribution=uniform_int_distribution<int>\n"
            << "seed=" << kSeed << "\ntrials_per_specification=" << trials << '\n';

        std::ofstream csv(directory / "frequencies.csv");
        csv.exceptions(std::ios::badbit | std::ios::failbit);
        csv << "count,sides,value,frequency,trials\n";
        std::mt19937 generator(kSeed);
        for (int sides : {6, 10}) {
            for (int count : {1, 2, 3}) {
                const DiceSpec spec{{{count, sides}}, 0};
                std::vector<std::uint64_t> frequencies(count * sides + 1, 0);
                for (int i = 0; i < trials; ++i) {
                    ++frequencies[dice(spec, generator)];
                }
                for (int value = count; value <= count * sides; ++value) {
                    csv << count << ',' << sides << ',' << value << ','
                        << frequencies[value] << ',' << trials << '\n';
                }
                std::cout << count << 'd' << sides << ": " << trials << " rolls\n";
            }
        }
        csv.close();
        metadata.close();
        std::cout << "Frequencies saved to " << directory << '\n';
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
