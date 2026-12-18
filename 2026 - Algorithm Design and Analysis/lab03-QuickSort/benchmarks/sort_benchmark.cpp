#include "sort.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr int kRounds = 7;
constexpr std::uint32_t kSeed = 20261218;

std::vector<int> MakeInputs(int size, int batch) {
    std::mt19937 generator(kSeed + size);
    std::uniform_int_distribution<int> distribution(-1000000, 1000000);
    std::vector<int> inputs(static_cast<std::size_t>(size) * batch);
    for (int& value : inputs) {
        value = distribution(generator);
    }
    return inputs;
}

template <typename Sorter>
double Measure(const std::vector<int>& inputs, std::vector<int>& work,
    int size, int batch, Sorter sorter) {
    // Allocation, copying and correctness checks are outside the timed region.
    std::copy(inputs.begin(), inputs.end(), work.begin());
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < batch; ++i) {
        int* first = work.data() + static_cast<std::size_t>(i) * size;
        sorter(first, first + size);
    }
    const auto finish = std::chrono::steady_clock::now();
    for (int i = 0; i < batch; ++i) {
        const int* first = work.data() + static_cast<std::size_t>(i) * size;
        if (!std::is_sorted(first, first + size)) {
            throw std::runtime_error("Benchmark produced an unsorted array");
        }
    }
    return std::chrono::duration<double, std::nano>(finish - start).count() / batch;
}

void CompareShortArrays(std::ofstream& csv) {
    std::vector<int> sizes;
    for (int size = 4; size <= 128; size += 4) {
        sizes.push_back(size);
    }
    for (int size : {160, 192, 256, 384, 512}) {
        sizes.push_back(size);
    }
    constexpr int batch = 4096;
    for (int size : sizes) {
        const auto inputs = MakeInputs(size, batch);
        std::vector<int> work(inputs.size());
        auto comp = std::less<int>{};
        const auto quick = [&comp](int* first, int* last) {
            quicksort_detail::QuickSort(first, last, comp, 1);
        };
        const auto insertion = [&comp](int* first, int* last) {
            quicksort_detail::InsertionSort(first, last, comp);
        };
        Measure(inputs, work, size, batch, quick);
        Measure(inputs, work, size, batch, insertion);
        for (int round = 0; round < kRounds; ++round) {
            double quick_ns;
            double insertion_ns;
            // Alternate order to reduce systematic warm-cache bias.
            if (round % 2 == 0) {
                quick_ns = Measure(inputs, work, size, batch, quick);
                insertion_ns = Measure(inputs, work, size, batch, insertion);
            } else {
                insertion_ns = Measure(inputs, work, size, batch, insertion);
                quick_ns = Measure(inputs, work, size, batch, quick);
            }
            csv << "quick," << size << ",1," << round << ',' << batch << ','
                << quick_ns << '\n';
            csv << "insertion," << size << ",0," << round << ',' << batch << ','
                << insertion_ns << '\n';
        }
    }
}

void CompareHybridThresholds(std::ofstream& csv) {
    const std::vector<int> thresholds = {4, 8, 12, 16, 24, 32, 48, 64, 96, 128};
    for (int size : {4096, 65536}) {
        const int batch = size == 4096 ? 32 : 8;
        const auto inputs = MakeInputs(size, batch);
        std::vector<int> work(inputs.size());
        auto comp = std::less<int>{};
        // Rotate the candidate order on each round; no automatic tuning occurs.
        for (int round = -1; round < kRounds; ++round) {
            for (std::size_t i = 0; i < thresholds.size(); ++i) {
                const int threshold = thresholds[(i + round + 1) % thresholds.size()];
                const double time = Measure(inputs, work, size, batch,
                    [&](int* first, int* last) {
                        quicksort_detail::QuickSort(first, last, comp, threshold);
                    });
                if (round >= 0) {
                    csv << "hybrid," << size << ',' << threshold << ',' << round
                        << ',' << batch << ',' << time << '\n';
                }
            }
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc > 2) {
            throw std::invalid_argument("Usage: lab03_benchmark [output_directory]");
        }
        if (std::string(LAB03_BUILD_TYPE) != "Release") {
            throw std::runtime_error("Use a Release build for timing measurements");
        }
        const std::filesystem::path directory = argc == 2 ? argv[1] :
            "lab03-QuickSort/benchmarks/results";
        std::filesystem::create_directories(directory);
        std::ofstream metadata(directory / "environment.txt");
        metadata.exceptions(std::ios::badbit | std::ios::failbit);
        metadata << "build=" << LAB03_BUILD_TYPE << '\n';
#ifdef _MSC_VER
        metadata << "compiler=MSVC " << _MSC_FULL_VER << '\n';
#else
        metadata << "compiler=" << __VERSION__ << '\n';
#endif
        if (const char* processor = std::getenv("PROCESSOR_IDENTIFIER")) {
            metadata << "processor=" << processor << '\n';
        }
        metadata << "logical_processors=" << std::thread::hardware_concurrency()
            << "\nseed=" << kSeed << "\nrounds=" << kRounds
            << "\nclock=steady_clock\nunit=nanoseconds per array\n";

        std::ofstream csv(directory / "raw.csv");
        csv.exceptions(std::ios::badbit | std::ios::failbit);
        csv << std::fixed << std::setprecision(3)
            << "algorithm,size,threshold,round,batch,ns_per_array\n";
        CompareShortArrays(csv);
        std::cout << "Short-array comparison complete.\n";
        CompareHybridThresholds(csv);
        csv.close();
        metadata.close();
        std::cout << "Measurements saved to " << directory << '\n';
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
