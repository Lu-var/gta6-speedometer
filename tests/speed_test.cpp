#include <gtest/gtest.h>

#include <limits>

#include "core/speed.h"

TEST(Speed, ConvertsToWholeMph) {
  EXPECT_EQ(mphFromMps(0.0f), 0);
  EXPECT_EQ(mphFromMps(0.13f), 0);  // engine creep at rest
  EXPECT_EQ(mphFromMps(26.8224f), 60);
  EXPECT_EQ(mphFromMps(44.704f), 100);
  EXPECT_EQ(mphFromMps(5000.0f), 999);
}

TEST(Speed, BadNumbersShowZero) {
  EXPECT_EQ(mphFromMps(std::numeric_limits<float>::quiet_NaN()), 0);
  EXPECT_EQ(mphFromMps(std::numeric_limits<float>::infinity()), 0);
  EXPECT_EQ(mphFromMps(-3.0f), 0);
}

TEST(Speed, Text) { EXPECT_EQ(speedText(57), "57 mph"); }
