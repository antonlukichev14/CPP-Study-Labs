#include "sort.h"

#include <functional>
#include <iostream>
#include <iterator>
#include <string>

int main() {
    int numbers[] = {7, -3, 5, 0, 7, 2, 1, -8};
    ::sort(std::begin(numbers), std::end(numbers),
        [](const int& a, const int& b) { return a < b; });
    std::cout << "Ascending: ";
    for (int value : numbers) {
        std::cout << value << ' ';
    }
    ::sort(std::begin(numbers), std::end(numbers), std::greater<int>{});
    std::cout << "\nDescending: ";
    for (int value : numbers) {
        std::cout << value << ' ';
    }

    std::string words[] = {"quicksort", "array", "move", "algorithm"};
    ::sort(std::begin(words), std::end(words),
        [](const std::string& a, const std::string& b) { return a < b; });
    std::cout << "\nStrings: ";
    for (const auto& word : words) {
        std::cout << word << ' ';
    }
    std::cout << '\n';
}
