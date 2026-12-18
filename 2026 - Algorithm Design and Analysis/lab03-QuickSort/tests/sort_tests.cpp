#include "sort.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdlib>
#include <functional>
#include <limits>
#include <memory>
#include <numeric>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace {

void ExpectSortedLikeStandard(std::vector<int> values) {
    auto expected = values;
    std::sort(expected.begin(), expected.end());
    if (values.empty()) {
        ::sort<int>(nullptr, nullptr, std::less<int>{});
    } else {
        ::sort(values.data(), values.data() + values.size(), std::less<int>{});
    }
    EXPECT_EQ(values, expected);
}

TEST(QuickSortTest, EmptyRangesNeverCallComparator) {
    int calls = 0;
    const auto comp = [&calls](const int& a, const int& b) {
        ++calls;
        return a < b;
    };
    ::sort<int>(nullptr, nullptr, comp);
    int value = 42;
    ::sort(&value, &value, comp);
    ::sort(&value, &value + 1, comp);
    EXPECT_EQ(calls, 0);
    EXPECT_EQ(value, 42);
}

TEST(QuickSortTest, SortsAllOrdersOfTwoAndThreeElements) {
    for (auto values : {std::vector<int>{1, 2}, {2, 1}, {1, 1},
             {1, 2, 3}, {1, 3, 2}, {2, 1, 3}, {2, 3, 1}, {3, 1, 2}, {3, 2, 1}}) {
        ExpectSortedLikeStandard(values);
    }
}

TEST(QuickSortTest, PureQuickSortHandlesEverySmallTernaryInput) {
    // Force partitioning even below the hybrid cutoff, including duplicates.
    int combinations = 1;
    for (int size = 1; size <= 7; ++size) {
        combinations *= 3;
        for (int code = 0; code < combinations; ++code) {
            std::vector<int> values(size);
            int remaining = code;
            for (int& value : values) {
                value = remaining % 3 - 1;
                remaining /= 3;
            }
            auto expected = values;
            std::sort(expected.begin(), expected.end());
            auto comp = std::less<int>{};
            quicksort_detail::QuickSort(values.data(), values.data() + size, comp, 1);
            ASSERT_EQ(values, expected) << "size=" << size << ", code=" << code;
        }
    }
}

TEST(QuickSortTest, MatchesStandardForRandomSizesAndCutoffBoundaries) {
    std::mt19937 generator(20261218);
    std::uniform_int_distribution<int> distribution(-10000, 10000);
    const int cutoff = static_cast<int>(quicksort_detail::kInsertionSortThreshold);
    for (int size : {0, 1, 2, cutoff - 1, cutoff, cutoff + 1, 127, 256, 4096}) {
        for (int repetition = 0; repetition < 10; ++repetition) {
            std::vector<int> values(size);
            for (int& value : values) {
                value = distribution(generator);
            }
            ExpectSortedLikeStandard(std::move(values));
        }
    }
}

TEST(QuickSortTest, SortedAndReverseSortedLargeArrays) {
    std::vector<int> values(100000);
    std::iota(values.begin(), values.end(), -50000);
    ExpectSortedLikeStandard(values);
    std::reverse(values.begin(), values.end());
    ExpectSortedLikeStandard(std::move(values));
}

TEST(QuickSortTest, AllEqualElementsAndFewDistinctValues) {
    ExpectSortedLikeStandard(std::vector<int>(200000, 7));
    std::vector<int> values(200000);
    for (std::size_t i = 0; i < values.size(); ++i) {
        values[i] = static_cast<int>(i % 5);
    }
    ExpectSortedLikeStandard(std::move(values));
}

TEST(QuickSortTest, OrganPipeAndAlternatingPatterns) {
    std::vector<int> values(5000);
    for (int i = 0; i < 5000; ++i) {
        values[i] = std::min(i, 4999 - i);
    }
    ExpectSortedLikeStandard(values);
    for (int i = 0; i < 5000; ++i) {
        values[i] = i % 2 == 0 ? i : -i;
    }
    ExpectSortedLikeStandard(std::move(values));
}

TEST(QuickSortTest, MillionRandomIntegers) {
    std::mt19937 generator(42);
    std::uniform_int_distribution<int> distribution(-1000000, 1000000);
    std::vector<int> values(1000000);
    for (int& value : values) {
        value = distribution(generator);
    }
    ExpectSortedLikeStandard(std::move(values));
}

TEST(QuickSortTest, IntegerLimitsDoNotRequireArithmeticComparisons) {
    ExpectSortedLikeStandard({std::numeric_limits<int>::max(), 0, -1,
        std::numeric_limits<int>::min(), 1, std::numeric_limits<int>::max()});
}

TEST(QuickSortTest, SortsOnlyRequestedHalfOpenSubrange) {
    int values[] = {99, 5, 1, 4, 2, 3, -99};
    ::sort(values + 1, values + 6, std::less<int>{});
    EXPECT_EQ((std::vector<int>(values, values + 7)),
        (std::vector<int>{99, 1, 2, 3, 4, 5, -99}));
}

bool Descending(const int& a, const int& b) { return a > b; }

TEST(QuickSortTest, AcceptsFunctionPointerComparator) {
    std::vector<int> values(1000);
    std::iota(values.begin(), values.end(), 0);
    ::sort(values.data(), values.data() + values.size(), &Descending);
    EXPECT_TRUE(std::is_sorted(values.begin(), values.end(), std::greater<int>{}));
    EXPECT_EQ(values.front(), 999);
    EXPECT_EQ(values.back(), 0);
}

TEST(QuickSortTest, AcceptsStatefulLambdaAndEquivalentKeys) {
    std::vector<int> values(1000);
    std::iota(values.begin(), values.end(), -500);
    int comparisons = 0;
    const int modulus = 7;
    const auto comp = [&](const int& a, const int& b) {
        ++comparisons;
        return std::abs(a % modulus) < std::abs(b % modulus);
    };
    ::sort(values.data(), values.data() + values.size(), comp);
    EXPECT_GT(comparisons, 0);
    EXPECT_TRUE(std::is_sorted(values.begin(), values.end(), comp));
    std::sort(values.begin(), values.end());
    std::vector<int> expected(1000);
    std::iota(expected.begin(), expected.end(), -500);
    EXPECT_EQ(values, expected);
}

TEST(QuickSortTest, SortsLongStringsAndEmptyStrings) {
    std::mt19937 generator(10);
    std::vector<std::string> values{"", "same", "same", "a", "z"};
    for (int i = 0; i < 1000; ++i) {
        values.push_back(std::string(100, static_cast<char>('a' + generator() % 26)) +
            std::to_string(generator()));
    }
    auto expected = values;
    std::sort(expected.begin(), expected.end());
    ::sort(values.data(), values.data() + values.size(),
        [](const std::string& a, const std::string& b) { return a < b; });
    EXPECT_EQ(values, expected);
}

TEST(QuickSortTest, SortsRecordsByMultipleFields) {
    struct Record {
        std::string name;
        int score;
        bool operator==(const Record&) const = default;
    };
    std::vector<Record> values;
    for (int i = 0; i < 200; ++i) {
        values.push_back({"name-" + std::to_string(i), i % 5});
    }
    const auto comp = [](const Record& a, const Record& b) {
        return a.score != b.score ? a.score > b.score : a.name < b.name;
    };
    auto expected = values;
    std::sort(expected.begin(), expected.end(), comp);
    ::sort(values.data(), values.data() + values.size(), comp);
    EXPECT_EQ(values, expected);
}

TEST(QuickSortTest, SupportsMoveOnlyElements) {
    std::vector<std::unique_ptr<int>> values;
    for (int i = 1000; i > 0; --i) {
        values.push_back(std::make_unique<int>(i));
    }
    ::sort(values.data(), values.data() + values.size(),
        [](const auto& a, const auto& b) { return *a < *b; });
    for (int i = 0; i < 1000; ++i) {
        ASSERT_NE(values[i], nullptr);
        EXPECT_EQ(*values[i], i + 1);
    }
}

struct Tracked {
    inline static int live = 0;
    inline static int copies = 0;
    inline static int moves = 0;
    int value;

    explicit Tracked(int value) : value(value) { ++live; }
    Tracked(const Tracked& other) : value(other.value) { ++live; ++copies; }
    Tracked(Tracked&& other) noexcept : value(other.value) { ++live; ++moves; }
    Tracked& operator=(const Tracked& other) {
        value = other.value;
        ++copies;
        return *this;
    }
    Tracked& operator=(Tracked&& other) noexcept {
        value = other.value;
        ++moves;
        return *this;
    }
    ~Tracked() { --live; }
};

TEST(QuickSortTest, UsesMovesAndBalancesObjectLifetimes) {
    ASSERT_EQ(Tracked::live, 0);
    for (int size : {4, 256}) {
        std::vector<Tracked> values;
        values.reserve(size);
        for (int i = size; i > 0; --i) {
            values.emplace_back(i);
        }
        Tracked::copies = 0;
        Tracked::moves = 0;
        ::sort(values.data(), values.data() + values.size(),
            [](const Tracked& a, const Tracked& b) { return a.value < b.value; });
        EXPECT_EQ(Tracked::copies, 0);
        EXPECT_GT(Tracked::moves, 0);
        EXPECT_EQ(Tracked::live, size);
        for (int i = 0; i < size; ++i) {
            EXPECT_EQ(values[i].value, i + 1);
        }
    }
    EXPECT_EQ(Tracked::live, 0);
}

}  // namespace
