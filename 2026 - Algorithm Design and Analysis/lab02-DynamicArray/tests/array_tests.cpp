#include "array.h"

#include <gtest/gtest.h>

#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

template <typename T>
std::vector<T> Values(const Array<T>& array) {
    std::vector<T> result;
    for (int i = 0; i < array.size(); ++i) {
        result.push_back(array[i]);
    }
    return result;
}

static_assert(std::is_same_v<decltype(std::declval<Array<int>&>()[0]), int&>);
static_assert(std::is_same_v<decltype(std::declval<const Array<int>&>()[0]), const int&>);
static_assert(std::is_same_v<decltype(std::declval<const Array<int>&>().iterator()),
    Array<int>::ConstIterator>);
static_assert(std::is_same_v<decltype(std::declval<const Array<int>&>().reverseIterator()),
    Array<int>::ConstIterator>);
static_assert(std::is_same_v<decltype(std::declval<Array<int>::Iterator>().get()),
    const int&>);

TEST(ArrayTest, ConstructorsCreateEmptyArrays) {
    Array<int> default_array;
    Array<int> reserved(32);
    Array<int> zero(0);
    EXPECT_EQ(default_array.size(), 0);
    EXPECT_EQ(reserved.size(), 0);
    EXPECT_EQ(zero.size(), 0);
    EXPECT_THROW(Array<int> invalid(-1), std::invalid_argument);
}

TEST(ArrayTest, GrowsFromZeroAndOne) {
    for (int capacity : {0, 1}) {
        Array<int> array(capacity);
        for (int i = 0; i < 1000; ++i) {
            EXPECT_EQ(array.insert(i), i);
        }
        ASSERT_EQ(array.size(), 1000);
        for (int i = 0; i < array.size(); ++i) {
            EXPECT_EQ(array[i], i);
        }
    }
}

TEST(ArrayTest, DoublesCapacityAndKeepsBufferWhileSpaceRemains) {
    Array<int> array(2);
    array.insert(1);
    const int* buffer = &array[0];
    array.insert(2);
    EXPECT_EQ(&array[0], buffer);
    array.insert(3);
    EXPECT_NE(&array[0], buffer);
    buffer = &array[0];
    array.insert(4);
    EXPECT_EQ(&array[0], buffer);
    array.insert(5);
    EXPECT_NE(&array[0], buffer);
    EXPECT_EQ(Values(array), (std::vector<int>{1, 2, 3, 4, 5}));
}

TEST(ArrayTest, InsertsAtBeginningMiddleAndEnd) {
    Array<int> array(3);
    EXPECT_EQ(array.insert(0, 20), 0);
    EXPECT_EQ(array.insert(0, 10), 0);
    EXPECT_EQ(array.insert(1, 15), 1);
    EXPECT_EQ(array.insert(array.size(), 30), 3);
    EXPECT_EQ(Values(array), (std::vector<int>{10, 15, 20, 30}));
    array[1] = 16;
    const Array<int>& view = array;
    EXPECT_EQ(view[1], 16);
}

TEST(ArrayTest, RemovesAtBeginningMiddleAndEndWithoutShrinkingBuffer) {
    Array<int> array(4);
    for (int i = 1; i <= 4; ++i) {
        array.insert(i);
    }
    const int* buffer = &array[0];
    array.remove(0);
    EXPECT_EQ(Values(array), (std::vector<int>{2, 3, 4}));
    array.remove(1);
    EXPECT_EQ(Values(array), (std::vector<int>{2, 4}));
    array.remove(1);
    EXPECT_EQ(Values(array), (std::vector<int>{2}));
    EXPECT_EQ(&array[0], buffer);
    array.remove(0);
    EXPECT_EQ(array.size(), 0);
    for (int i = 0; i < 4; ++i) {
        array.insert(i);
    }
    EXPECT_EQ(&array[0], buffer);
}

TEST(ArrayTest, StringsSurviveRepeatedGrowthAndShifts) {
    Array<std::string> array(1);
    std::vector<std::string> expected;
    for (int i = 0; i < 100; ++i) {
        // Long strings own heap memory, so a bytewise copy cannot pass.
        expected.push_back(std::string(100, 'a' + i % 26) + std::to_string(i));
        array.insert(expected.back());
        EXPECT_EQ(Values(array), expected);
    }
    array.insert(0, "first");
    expected.insert(expected.begin(), "first");
    array.insert(50, "middle");
    expected.insert(expected.begin() + 50, "middle");
    array.remove(1);
    expected.erase(expected.begin() + 1);
    array.remove(array.size() - 1);
    expected.pop_back();
    EXPECT_EQ(Values(array), expected);
}

TEST(ArrayTest, InsertingOwnElementWorksWithAndWithoutGrowth) {
    for (int capacity : {3, 8}) {
        Array<std::string> array(capacity);
        array.insert(std::string(100, 'a'));
        array.insert(std::string(100, 'b'));
        array.insert(std::string(100, 'c'));
        array.insert(0, array[2]);
        EXPECT_EQ(Values(array), (std::vector<std::string>{std::string(100, 'c'),
            std::string(100, 'a'), std::string(100, 'b'), std::string(100, 'c')}));
    }
    Array<std::string> array(1);
    array.insert(std::string(100, 'x'));
    array.insert(array[0]);
    EXPECT_EQ(array[0], std::string(100, 'x'));
    EXPECT_EQ(array[1], array[0]);
}

TEST(ArrayTest, CopiesOwnIndependentBuffers) {
    Array<std::string> source(1);
    source.insert(std::string(100, 'x'));
    source.insert("second");
    Array<std::string> copy(source);
    Array<std::string> assigned;
    assigned.insert("old content");
    assigned = source;
    EXPECT_NE(&copy[0], &source[0]);
    EXPECT_NE(&assigned[0], &source[0]);
    copy[0] = "changed";
    assigned.remove(1);
    EXPECT_EQ(source[0], std::string(100, 'x'));
    EXPECT_EQ(source.size(), 2);
    EXPECT_EQ(copy[1], "second");
    EXPECT_EQ(assigned.size(), 1);
    source = source;
    EXPECT_EQ(source.size(), 2);
    EXPECT_EQ(source[1], "second");
}

TEST(ArrayTest, MovingTransfersBufferAndSourceCanBeReused) {
    Array<std::string> source(1);
    source.insert("first");
    const auto* buffer = &source[0];
    Array<std::string> moved(std::move(source));
    EXPECT_EQ(&moved[0], buffer);
    EXPECT_EQ(source.size(), 0);
    source.insert("reused");
    EXPECT_EQ(source[0], "reused");

    Array<std::string> assigned;
    assigned.insert("discarded");
    assigned = std::move(moved);
    EXPECT_EQ(&assigned[0], buffer);
    EXPECT_EQ(moved.size(), 0);
    moved.insert("again");
    EXPECT_EQ(moved[0], "again");
    assigned = std::move(assigned);
    EXPECT_EQ(assigned.size(), 1);
    EXPECT_EQ(assigned[0], "first");
}

TEST(ArrayTest, EmptyArraysCanBeCopiedAssignedAndMoved) {
    Array<int> empty(0);
    Array<int> copy(empty);
    Array<int> moved(std::move(empty));
    Array<int> assigned;
    assigned.insert(1);
    assigned = copy;
    EXPECT_EQ(assigned.size(), 0);
    assigned = std::move(moved);
    EXPECT_EQ(assigned.size(), 0);
    assigned.insert(42);
    EXPECT_EQ(assigned[0], 42);
}

TEST(IteratorTest, EmptyArraysHaveNoCurrentElementInEitherDirection) {
    Array<int> array(0);
    const Array<int>& view = array;
    EXPECT_FALSE(array.iterator().hasNext());
    EXPECT_FALSE(array.reverseIterator().hasNext());
    EXPECT_FALSE(view.iterator().hasNext());
    EXPECT_FALSE(view.reverseIterator().hasNext());
}

TEST(IteratorTest, SingleElementIsVisitedInAllFourTraversals) {
    Array<int> array;
    array.insert(7);
    const Array<int>& view = array;
    for (auto it : {array.iterator(), array.reverseIterator()}) {
        ASSERT_TRUE(it.hasNext());
        EXPECT_EQ(it.get(), 7);
        it.next();
        EXPECT_FALSE(it.hasNext());
    }
    for (auto it : {view.iterator(), view.reverseIterator()}) {
        ASSERT_TRUE(it.hasNext());
        EXPECT_EQ(it.get(), 7);
        it.next();
        EXPECT_FALSE(it.hasNext());
    }
}

TEST(IteratorTest, ForwardAndReverseVisitEveryElementAndAllowWriting) {
    Array<int> array;
    for (int i = 1; i <= 10; ++i) {
        array.insert(i);
    }
    int visited = 0;
    for (auto it = array.iterator(); it.hasNext(); it.next()) {
        EXPECT_EQ(it.get(), ++visited);
        it.set(it.get() * 2);
    }
    EXPECT_EQ(visited, 10);
    visited = 0;
    for (auto it = array.reverseIterator(); it.hasNext(); it.next()) {
        EXPECT_EQ(it.get(), 20 - 2 * visited);
        it.set(it.get() + 1);
        ++visited;
    }
    EXPECT_EQ(visited, 10);
    EXPECT_EQ(array[0], 3);
    EXPECT_EQ(array[9], 21);
}

TEST(IteratorTest, ConstForwardAndReverseVisitEveryElement) {
    Array<std::string> array;
    array.insert("one");
    array.insert("two");
    array.insert("three");
    const Array<std::string>& view = array;
    std::vector<std::string> forward;
    std::vector<std::string> reverse;
    for (auto it = view.iterator(); it.hasNext(); it.next()) {
        forward.push_back(it.get());
    }
    for (auto it = view.reverseIterator(); it.hasNext(); it.next()) {
        reverse.push_back(it.get());
    }
    EXPECT_EQ(forward, (std::vector<std::string>{"one", "two", "three"}));
    EXPECT_EQ(reverse, (std::vector<std::string>{"three", "two", "one"}));
}

// Non-default-constructible and non-assignable: shifts must manage lifetimes.
struct Tracked {
    inline static int live = 0;
    inline static int copies = 0;
    inline static int moves = 0;

    explicit Tracked(int value) : value(value) { ++live; }
    Tracked(const Tracked& other) : value(other.value) { ++live; ++copies; }
    Tracked(Tracked&& other) noexcept : value(std::exchange(other.value, -1)) {
        ++live;
        ++moves;
    }
    Tracked& operator=(const Tracked&) = delete;
    Tracked& operator=(Tracked&&) = delete;
    ~Tracked() { --live; }

    int value;
};

TEST(LifetimeTest, OnlyActualElementsAreConstructedAndEveryObjectIsDestroyed) {
    ASSERT_EQ(Tracked::live, 0);
    Tracked::copies = 0;
    Tracked::moves = 0;
    {
        Array<Tracked> array(2);
        EXPECT_EQ(Tracked::live, 0);
        const Tracked one(1);
        const Tracked two(2);
        array.insert(one);
        array.insert(two);
        EXPECT_EQ(Tracked::live, 4);
        Tracked::moves = 0;
        array.insert(1, one);  // Growth and a shift both use move construction.
        EXPECT_EQ(Tracked::live, 5);
        EXPECT_GE(Tracked::moves, 4);
        EXPECT_EQ(array[0].value, 1);
        EXPECT_EQ(array[1].value, 1);
        EXPECT_EQ(array[2].value, 2);
        array.remove(0);
        EXPECT_EQ(Tracked::live, 4);
        EXPECT_EQ(array[0].value, 1);
        EXPECT_EQ(array[1].value, 2);
        Array<Tracked> copy(array);
        EXPECT_EQ(Tracked::live, 6);
        Array<Tracked> moved(std::move(copy));
        EXPECT_EQ(Tracked::live, 6);
        moved = array;
        EXPECT_EQ(Tracked::live, 6);
    }
    EXPECT_EQ(Tracked::live, 0);
}

struct CopyOnly {
    explicit CopyOnly(int value) : value(value) {}
    CopyOnly(const CopyOnly&) = default;
    CopyOnly(CopyOnly&&) = delete;
    CopyOnly& operator=(const CopyOnly&) = delete;
    int value;
};

TEST(LifetimeTest, FallsBackToCopyForTypesWithoutMoveSupport) {
    Array<CopyOnly> array(1);
    const CopyOnly one(1);
    const CopyOnly two(2);
    array.insert(one);
    array.insert(0, two);
    ASSERT_EQ(array.size(), 2);
    EXPECT_EQ(array[0].value, 2);
    EXPECT_EQ(array[1].value, 1);
    array.remove(0);
    EXPECT_EQ(array[0].value, 1);
}

struct ThrowingCopy {
    inline static int live = 0;
    inline static int copies_left = -1;

    explicit ThrowingCopy(int value) : value(value) { ++live; }
    ThrowingCopy(const ThrowingCopy& other) : value(other.value) {
        if (copies_left == 0) {
            throw std::runtime_error("copy failed");
        }
        if (copies_left > 0) {
            --copies_left;
        }
        ++live;
    }
    ~ThrowingCopy() { --live; }
    int value;
};

class ExceptionTest : public testing::Test {
protected:
    void SetUp() override {
        ASSERT_EQ(ThrowingCopy::live, 0);
        ThrowingCopy::copies_left = -1;
    }
    void TearDown() override { EXPECT_EQ(ThrowingCopy::live, 0); }
};

TEST_F(ExceptionTest, FailedCopyAndAssignmentCleanUpAndPreserveSource) {
    Array<ThrowingCopy> source(3);
    const ThrowingCopy value(42);
    for (int i = 0; i < 3; ++i) {
        source.insert(value);
    }
    ThrowingCopy::copies_left = 1;
    EXPECT_THROW({ Array<ThrowingCopy> copy(source); }, std::runtime_error);
    EXPECT_EQ(ThrowingCopy::live, 4);
    Array<ThrowingCopy> destination;
    ThrowingCopy::copies_left = -1;
    destination.insert(value);
    ThrowingCopy::copies_left = 1;
    EXPECT_THROW(destination = source, std::runtime_error);
    EXPECT_EQ(destination.size(), 1);
    EXPECT_EQ(source.size(), 3);
    EXPECT_EQ(ThrowingCopy::live, 5);
}

TEST_F(ExceptionTest, FailedGrowthDestroysPartiallyCopiedBuffer) {
    Array<ThrowingCopy> array(2);
    const ThrowingCopy value(42);
    array.insert(value);
    array.insert(value);
    ThrowingCopy::copies_left = 2;  // saved value, first relocation, then fail.
    EXPECT_THROW(array.insert(value), std::runtime_error);
    EXPECT_EQ(array.size(), 2);
    EXPECT_EQ(array[0].value, 42);
    EXPECT_EQ(array[1].value, 42);
    EXPECT_EQ(ThrowingCopy::live, 3);
}

TEST_F(ExceptionTest, FailedInsertShiftLeavesLivePrefixAndCanBeReused) {
    Array<ThrowingCopy> array(4);
    const ThrowingCopy value(42);
    for (int i = 0; i < 3; ++i) {
        array.insert(value);
    }
    ThrowingCopy::copies_left = 2;  // saved value, first shift, then fail.
    EXPECT_THROW(array.insert(0, value), std::runtime_error);
    EXPECT_EQ(array.size(), 2);
    EXPECT_EQ(ThrowingCopy::live, 3);
    ThrowingCopy::copies_left = -1;
    array.insert(value);
    EXPECT_EQ(array.size(), 3);
}

TEST_F(ExceptionTest, FailedRemoveShiftLeavesLivePrefixAndCanBeReused) {
    Array<ThrowingCopy> array(4);
    const ThrowingCopy value(42);
    for (int i = 0; i < 4; ++i) {
        array.insert(value);
    }
    ThrowingCopy::copies_left = 1;
    EXPECT_THROW(array.remove(1), std::runtime_error);
    EXPECT_EQ(array.size(), 2);
    EXPECT_EQ(ThrowingCopy::live, 3);
    ThrowingCopy::copies_left = -1;
    array.insert(value);
    EXPECT_EQ(array.size(), 3);
}

}  // namespace
