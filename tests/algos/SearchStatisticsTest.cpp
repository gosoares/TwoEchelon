#include "algos/SearchStatistics.h"

#include <gtest/gtest.h>

#include "util/TypeName.h"

namespace {
/** Polymorphic types that stand for search operators. */
struct Operator {
    virtual ~Operator() = default;
};
template <std::size_t A, std::size_t B>
struct SwapOperator : Operator {};
}  // namespace

TEST(SearchStatistics, AddsTheDurationToTheRightPhase) {
    SearchStatistics statistics;
    bool executed = false;
    statistics.timePhase(SearchPhase::FirstEchelonRebuild, [&] { executed = true; });
    EXPECT_TRUE(executed);
    EXPECT_GT(statistics.phaseMs(SearchPhase::FirstEchelonRebuild), 0.0);
    EXPECT_DOUBLE_EQ(statistics.phaseMs(SearchPhase::Perturbation), 0.0);
}

TEST(SearchStatistics, CreditsEveryRuinOperatorOfTheIteration) {
    SearchStatistics statistics;
    statistics.recordRuin(0b101, true, true);
    statistics.recordRuin(0b100, true, false);
    statistics.recordRuin(0b100, false, false);
    statistics.recordRuin(0, true, true);  // first local optimum of a restart: no perturbation to credit

    ASSERT_EQ(statistics.ruins.size(), 3);
    EXPECT_EQ(statistics.ruins[0].uses, 1);
    EXPECT_EQ(statistics.ruins[0].newBests, 1);
    EXPECT_EQ(statistics.ruins[1].uses, 0);
    EXPECT_EQ(statistics.ruins[2].uses, 3);
    EXPECT_EQ(statistics.ruins[2].accepted, 2);
    EXPECT_EQ(statistics.ruins[2].newBests, 1);
}

TEST(TypeName, NamesTheDynamicTypeWithPlainNumbers) {
    const SwapOperator<1, 2> swap;
    const Operator& base = swap;
    const std::string name = typeName(base);
    EXPECT_NE(name.find("SwapOperator<1, 2>"), std::string::npos) << name;
}
