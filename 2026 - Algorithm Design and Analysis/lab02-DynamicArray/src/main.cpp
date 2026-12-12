#include "array.h"

#include <iostream>
#include <string>
#include <utility>

int main() {
    Array<int> numbers;
    for (int i = 1; i <= 10; ++i) {
        numbers.insert(i);
    }
    for (auto it = numbers.iterator(); it.hasNext(); it.next()) {
        it.set(it.get() * 2);
    }
    std::cout << "Forward: ";
    for (auto it = numbers.iterator(); it.hasNext(); it.next()) {
        std::cout << it.get() << ' ';
    }
    std::cout << "\nReverse: ";
    const Array<int>& view = numbers;
    for (auto it = view.reverseIterator(); it.hasNext(); it.next()) {
        std::cout << it.get() << ' ';
    }

    Array<std::string> words(1);
    words.insert("dynamic");
    words.insert("array");  // Grows the buffer containing a std::string.
    words.insert(0, words[1]);
    words.remove(2);
    Array<std::string> copy = words;
    Array<std::string> moved = std::move(copy);
    std::cout << "\nStrings: ";
    for (auto it = moved.iterator(); it.hasNext(); it.next()) {
        std::cout << it.get() << ' ';
    }
    std::cout << '\n';
}
