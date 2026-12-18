#ifndef LAB03_SORT_H_
#define LAB03_SORT_H_

#include <cstddef>
#include <utility>

namespace quicksort_detail {

inline constexpr std::ptrdiff_t kInsertionSortThreshold = 96;

template <typename T>
void MoveSwap(T& a, T& b) {
    if (&a == &b) {
        return;
    }
    T temporary(std::move(a));
    a = std::move(b);
    b = std::move(temporary);
}

template <typename T, typename Compare>
T* MedianOfThree(T* first, T* middle, T* last, Compare& comp) {
    if (comp(*first, *middle)) {
        if (comp(*middle, *last)) {
            return middle;
        }
        return comp(*first, *last) ? last : first;
    }
    if (comp(*first, *last)) {
        return first;
    }
    return comp(*middle, *last) ? last : middle;
}

template <typename T, typename Compare>
void InsertionSort(T* first, T* last, Compare& comp) {
    if (first == last) {
        return;
    }
    for (T* current = first + 1; current < last; ++current) {
        T value(std::move(*current));
        T* position = current;
        while (position > first && comp(value, *(position - 1))) {
            *position = std::move(*(position - 1));
            --position;
        }
        *position = std::move(value);
    }
}

template <typename T, typename Compare>
T* Partition(T* first, T* last, Compare& comp) {
    T* pivot = last - 1;
    T* median = MedianOfThree(first, first + (last - first) / 2, pivot, comp);
    MoveSwap(*median, *pivot);

    std::ptrdiff_t left = 0;
    std::ptrdiff_t right = last - first - 2;
    while (left <= right) {
        while (left <= right && comp(first[left], *pivot)) {
            ++left;
        }
        while (left <= right && comp(*pivot, first[right])) {
            --right;
        }
        if (left <= right) {
            MoveSwap(first[left], first[right]);
            ++left;
            --right;
        }
    }
    // Equal values advance both indices, so they cannot stall the partition.
    MoveSwap(first[left], *pivot);
    return first + left;
}

template <typename T, typename Compare>
void QuickSort(T* first, T* last, Compare& comp, std::ptrdiff_t threshold) {
    // Check equality before subtraction: nullptr/nullptr is a valid empty input.
    while (first != last && last - first > threshold) {
        T* pivot = Partition(first, last, comp);
        const auto left_size = pivot - first;
        const auto right_size = last - (pivot + 1);
        if (left_size < right_size) {
            QuickSort(first, pivot, comp, threshold);
            first = pivot + 1;
        } else {
            QuickSort(pivot + 1, last, comp, threshold);
            last = pivot;
        }
    }
    InsertionSort(first, last, comp);
}

}  // namespace quicksort_detail

// Sorts [first, last). comp(a, b) must define a strict weak ordering.
template <typename T, typename Compare>
void sort(T* first, T* last, Compare comp) {
    quicksort_detail::QuickSort(first, last, comp,
        quicksort_detail::kInsertionSortThreshold);
}

#endif  // LAB03_SORT_H_
