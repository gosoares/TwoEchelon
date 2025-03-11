#include <gtest/gtest.h>

#include "../src/data/CostViol.h"

TEST(CostViolTest, ComparisonWithDifferentViolations) {
    CostViol cv1{10.0, 1};
    CostViol cv2{5.0, 2};

    EXPECT_TRUE(cv1 < cv2);
    EXPECT_TRUE(cv1 <= cv2);
    EXPECT_FALSE(cv1 > cv2);
    EXPECT_FALSE(cv1 >= cv2);
}

TEST(CostViolTest, ComparisonWithEqualViolationsDifferentCosts) {
    CostViol cv1{10.0, 1};
    CostViol cv2{5.0, 1};

    EXPECT_FALSE(cv1 < cv2);
    EXPECT_FALSE(cv1 <= cv2);
    EXPECT_TRUE(cv1 > cv2);
    EXPECT_TRUE(cv1 >= cv2);
}

TEST(CostViolTest, ComparisonWithCostsWithinEpsilon) {
    CostViol cv1{10.0, 1};
    CostViol cv2{10.0 + CostViol::EPSILON / 2, 1};

    EXPECT_FALSE(cv1 < cv2);
    EXPECT_TRUE(cv1 <= cv2);
    EXPECT_FALSE(cv1 > cv2);
    EXPECT_TRUE(cv1 >= cv2);
}

TEST(CostViolTest, Addition) {
    CostViol cv1{10.0, 1};
    CostViol cv2{5.0, 2};

    CostViol sum = cv1 + cv2;
    EXPECT_DOUBLE_EQ(sum.cost, 15.0);
    EXPECT_EQ(sum.violation, 3);

    cv1 += cv2;
    EXPECT_DOUBLE_EQ(cv1.cost, 15.0);
    EXPECT_EQ(cv1.violation, 3);
}

TEST(CostViolTest, Subtraction) {
    CostViol cv1{10.0, 3};
    CostViol cv2{5.0, 2};

    CostViol diff = cv1 - cv2;
    EXPECT_DOUBLE_EQ(diff.cost, 5.0);
    EXPECT_EQ(diff.violation, 1);

    cv1 -= cv2;
    EXPECT_DOUBLE_EQ(cv1.cost, 5.0);
    EXPECT_EQ(cv1.violation, 1);
}

TEST(CostViolTest, EqualityWithIdenticalValues) {
    CostViol cv1{10.0, 1};
    CostViol cv2{10.0, 1};

    EXPECT_TRUE(cv1 == cv2);
    EXPECT_FALSE(cv1 != cv2);
}

TEST(CostViolTest, EqualityWithCostsWithinEpsilon) {
    CostViol cv1{10.0, 1};
    CostViol cv2{10.0 + CostViol::EPSILON / 2, 1};

    EXPECT_TRUE(cv1 == cv2);
    EXPECT_FALSE(cv1 != cv2);
}

TEST(CostViolTest, InequalityWithDifferentViolations) {
    CostViol cv1{10.0, 1};
    CostViol cv2{10.0, 2};

    EXPECT_FALSE(cv1 == cv2);
    EXPECT_TRUE(cv1 != cv2);
}

TEST(CostViolTest, InequalityWithCostsOutsideEpsilon) {
    CostViol cv1{10.0, 1};
    CostViol cv2{10.0 + CostViol::EPSILON * 2, 1};

    EXPECT_FALSE(cv1 == cv2);
    EXPECT_TRUE(cv1 != cv2);
}
