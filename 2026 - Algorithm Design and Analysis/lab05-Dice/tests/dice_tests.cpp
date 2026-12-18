#include "dice.h"

#include <gtest/gtest.h>

#include <limits>
#include <random>
#include <stdexcept>

namespace {

TEST(DiceTest, EmptySpecificationReturnsZeroWithoutAdvancingGenerator) {
    std::mt19937 generator(42);
    const auto initial = generator;
    EXPECT_EQ(dice({}, generator), 0);
    EXPECT_EQ(generator, initial);
}

TEST(DiceTest, EmptyGroupsAllowPositiveAndNegativeConstantModifiers) {
    std::mt19937 generator(42);
    for (int modifier : {0, 7, -9, std::numeric_limits<int>::min(),
             std::numeric_limits<int>::max()}) {
        EXPECT_EQ(dice({{}, modifier}, generator), modifier);
    }
}

TEST(DiceTest, SingleSidedDiceHaveDeterministicResults) {
    std::mt19937 generator(42);
    EXPECT_EQ(dice({{{1, 1}}, 0}, generator), 1);
    EXPECT_EQ(dice({{{7, 1}, {3, 1}}, -4}, generator), 6);
    EXPECT_EQ(dice({{{1, 1}}, -20}, generator), -19);
}

TEST(DiceTest, ZeroDiceDoNotConsumeGeneratorValues) {
    std::mt19937 generator(42);
    const auto initial = generator;
    EXPECT_EQ(dice({{{0, 6}, {0, 10}}, 5}, generator), 5);
    EXPECT_EQ(generator, initial);
}

TEST(DiceTest, AllSixRequiredSpecificationsStayInRange) {
    std::mt19937 generator(20261219);
    for (int sides : {6, 10}) {
        for (int count : {1, 2, 3}) {
            for (int i = 0; i < 10000; ++i) {
                const int value = dice({{{count, sides}}, 0}, generator);
                ASSERT_GE(value, count);
                ASSERT_LE(value, count * sides);
            }
        }
    }
}

TEST(DiceTest, MixedDiceAndModifierStayInExpectedRange) {
    std::mt19937 generator(42);
    const DiceSpec spec{{{2, 6}, {3, 10}}, 2};
    for (int i = 0; i < 10000; ++i) {
        const int value = dice(spec, generator);
        ASSERT_GE(value, 7);
        ASSERT_LE(value, 44);
    }
}

TEST(DiceTest, GroupsAreAddedTogetherAndModifierIsAppliedOnce) {
    std::mt19937 combined(12);
    std::mt19937 separate(12);
    for (int i = 0; i < 100; ++i) {
        const int first = dice({{{2, 6}}, 0}, separate);
        const int second = dice({{{3, 10}}, 0}, separate);
        EXPECT_EQ(dice({{{2, 6}, {3, 10}}, 2}, combined), first + second + 2);
    }
    EXPECT_EQ(combined, separate);
}

TEST(DiceTest, ModifiersTranslateTheSameRolls) {
    std::mt19937 plain(19);
    std::mt19937 bonus(19);
    std::mt19937 penalty(19);
    for (int i = 0; i < 100; ++i) {
        const int value = dice({{{3, 6}}, 0}, plain);
        EXPECT_EQ(dice({{{3, 6}}, 5}, bonus), value + 5);
        EXPECT_EQ(dice({{{3, 6}}, -5}, penalty), value - 5);
    }
}

TEST(DiceTest, EqualSeedsProduceEqualSequences) {
    std::mt19937 first(17);
    std::mt19937 second(17);
    const DiceSpec spec{{{1, 4}, {2, 8}, {1, 20}}, -2};
    for (int i = 0; i < 1000; ++i) {
        EXPECT_EQ(dice(spec, first), dice(spec, second));
    }
    EXPECT_EQ(first, second);
}

TEST(DiceTest, GeneratorIsAdvancedAndCanBeUsedAcrossDifferentSpecifications) {
    std::mt19937 generator(17);
    const auto initial = generator;
    dice({{{1, 6}}, 0}, generator);
    EXPECT_NE(generator, initial);
    const auto after_first = generator;
    dice({{{3, 10}}, 0}, generator);
    EXPECT_NE(generator, after_first);
}

TEST(DiceTest, IndependentGeneratorsDoNotAffectEachOther) {
    std::mt19937 first(42);
    std::mt19937 second(42);
    std::mt19937 unrelated(99);
    for (int i = 0; i < 100; ++i) {
        dice({{{3, 10}}, 0}, unrelated);
        EXPECT_EQ(dice({{{2, 6}}, 0}, first), dice({{{2, 6}}, 0}, second));
    }
}

TEST(DiceTest, RejectsNegativeCountAndNonpositiveSides) {
    std::mt19937 generator(42);
    const auto initial = generator;
    for (const auto& group : {DiceGroup{-1, 6}, {1, 0}, {1, -6}, {0, 0}}) {
        EXPECT_THROW(dice({{group}, 0}, generator), std::invalid_argument);
    }
    EXPECT_EQ(generator, initial);
}

TEST(DiceTest, ValidatesAllGroupsBeforeRollingAnyDice) {
    std::mt19937 generator(42);
    const auto initial = generator;
    const DiceSpec invalid{{{2, 6}, {3, 10}, {-1, 20}}, 2};
    EXPECT_THROW(dice(invalid, generator), std::invalid_argument);
    EXPECT_EQ(generator, initial);
}

TEST(DiceTest, RejectsPossibleIntegerOverflowBeforeRolling) {
    std::mt19937 generator(42);
    const auto initial = generator;
    const int maximum = std::numeric_limits<int>::max();
    const DiceSpec addition{{{1, 1}}, maximum};
    const DiceSpec product{{{maximum, maximum}}, 0};
    const DiceSpec sum{{{1, maximum}, {1, 1}}, 0};
    EXPECT_THROW(dice(addition, generator), std::overflow_error);
    EXPECT_THROW(dice(product, generator), std::overflow_error);
    EXPECT_THROW(dice(sum, generator), std::overflow_error);
    EXPECT_EQ(generator, initial);
}

TEST(DiceTest, AllowsExactlyRepresentableIntegerBoundaries) {
    std::mt19937 generator(42);
    const int maximum = std::numeric_limits<int>::max();
    const int minimum = std::numeric_limits<int>::min();
    EXPECT_EQ(dice({{{1, 1}}, maximum - 1}, generator), maximum);
    EXPECT_EQ(dice({{{1, 1}}, minimum}, generator), minimum + 1);
    EXPECT_EQ(dice({{{0, maximum}}, maximum}, generator), maximum);
    for (int i = 0; i < 100; ++i) {
        const int value = dice({{{1, maximum}}, 0}, generator);
        EXPECT_GE(value, 1);
        EXPECT_LE(value, maximum);
    }
}

TEST(DiceTest, LargeDiceCanBeOffsetByNegativeModifier) {
    std::mt19937 generator(42);
    const int maximum = std::numeric_limits<int>::max();
    const int minimum = std::numeric_limits<int>::min();
    const int value = dice({{{2, maximum}}, minimum}, generator);
    EXPECT_GE(value, minimum + 2);
    EXPECT_LE(value, maximum - 1);
}

TEST(DiceTest, ConvenienceOverloadRollsWithoutExplicitGenerator) {
    EXPECT_EQ(dice({{}, -7}), -7);
    EXPECT_EQ(dice({{{3, 1}}, 2}), 5);
    for (int i = 0; i < 100; ++i) {
        const int value = dice({{{1, 6}}, 0});
        EXPECT_GE(value, 1);
        EXPECT_LE(value, 6);
    }
}

}  // namespace
