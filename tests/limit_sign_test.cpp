#include <gtest/gtest.h>

#include <limits>

#include "core/limit_sign.h"

namespace {
struct Drive {
  LimitSign s;
  std::uint64_t t = 1000;
  void go(int ms, int mph, std::optional<int> limit) {
    for (int i = 0; i < ms; i += 10) s.update(t += 10, mph, limit);
  }
};
}  // namespace

TEST(LimitSign, PostedSpeedsComeFromTheRoadsMetresPerSecond) {
  EXPECT_EQ(postedMphFromMps(15.65f), 35);
  EXPECT_EQ(postedMphFromMps(29.06f), 65);
  EXPECT_EQ(postedMphFromMps(11.0f), 25);
  EXPECT_FALSE(postedMphFromMps(0));
  EXPECT_FALSE(postedMphFromMps(-5));
  EXPECT_FALSE(postedMphFromMps(1e9f));
  EXPECT_FALSE(postedMphFromMps(std::numeric_limits<float>::quiet_NaN()));
}

TEST(LimitSign, OutFromFiveBelowTheLimitAndAbove) {
  for (int mph = 1; mph < 90; ++mph) {
    Drive r;
    r.go(500, mph, 45);
    EXPECT_EQ(r.s.out(), mph >= 40 ? 1 : 0) << mph;
  }
}

TEST(LimitSign, SlidesOutAndBack) {
  Drive r;
  r.go(100, 30, 45);
  r.go(110, 45, 45);
  EXPECT_GT(r.s.out(), 0.5f);
  EXPECT_LT(r.s.out(), 1);
  r.go(200, 45, 45);
  EXPECT_EQ(r.s.out(), 1);
  r.go(500, 30, 45);
  EXPECT_EQ(r.s.out(), 1);  // a moment's grace
  r.go(1000, 30, 45);
  EXPECT_EQ(r.s.out(), 0);
}

TEST(LimitSign, DoesNotFlapAroundTheThreshold) {
  Drive r;
  r.go(500, 41, 45);
  for (int i = 0; i < 20; ++i) {
    r.go(200, 39, 45), r.go(200, 40, 45);
    EXPECT_EQ(r.s.out(), 1);
  }
}

TEST(LimitSign, HiddenWithoutALimitAndAtRest) {
  Drive r;
  r.go(1000, 60, std::nullopt);
  EXPECT_EQ(r.s.out(), 0);
  r.go(1000, 0, 5);
  EXPECT_EQ(r.s.out(), 0);
  r.go(500, 60, 45);
  EXPECT_EQ(r.s.out(), 1);
  r.go(4500, 60, std::nullopt);  // off the road
  EXPECT_EQ(r.s.out(), 0);
}

TEST(LimitSign, KeepsTheLimitThroughJunctions) {
  Drive r;
  r.go(500, 50, 45);
  for (int i = 0; i < 10; ++i) {
    for (int ms = 0; ms < 2300; ms += 100) {  // the longest gap in a real drive was 2.2 s
      r.go(100, 50, std::nullopt);
      EXPECT_EQ(r.s.out(), 1);
      EXPECT_TRUE(r.s.over());
    }
    r.go(500, 50, 45);
  }
  r.go(3100, 50, std::nullopt);
  EXPECT_FALSE(r.s.over());
  EXPECT_LT(r.s.out(), 1 + 1e-6f);
  r.go(1000, 50, std::nullopt);
  EXPECT_EQ(r.s.out(), 0);
}

TEST(LimitSign, OverOnlyAboveTheLimit) {
  Drive r;
  r.go(1000, 90, std::nullopt);
  EXPECT_FALSE(r.s.over());  // no limit, nothing to exceed
  r.go(500, 45, 45);
  EXPECT_FALSE(r.s.over());
  r.go(10, 46, 45);
  EXPECT_TRUE(r.s.over());
  r.go(200, 45, 45);
  EXPECT_TRUE(r.s.over());  // no flicker around the limit
  r.go(200, 45, 45);
  EXPECT_FALSE(r.s.over());
  r.go(1000, 45, 30);  // onto a slower road
  EXPECT_TRUE(r.s.over());
  r.go(1000, 45, 55);
  EXPECT_FALSE(r.s.over());
}

TEST(LimitSign, IgnoresAPassingRoadButTakesTheNextOne) {
  Drive r;
  r.go(500, 50, 45);
  r.go(100, 50, 30);
  EXPECT_EQ(r.s.limitMph(), 45);
  r.go(300, 50, 45);
  EXPECT_EQ(r.s.limitMph(), 45);
  r.go(500, 50, 55);
  EXPECT_EQ(r.s.limitMph(), 55);
}
