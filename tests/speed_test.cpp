#include <gtest/gtest.h>

#include <limits>

#include "core/speed.h"

TEST(Speed, ConvertsToWholeMph) {
  EXPECT_EQ(speedFromMps(0.0f, Units::mph), 0);
  EXPECT_EQ(speedFromMps(0.13f, Units::mph), 0);  // engine creep at rest
  EXPECT_EQ(speedFromMps(26.8224f, Units::mph), 60);
  EXPECT_EQ(speedFromMps(44.704f, Units::mph), 100);
  EXPECT_EQ(speedFromMps(5000.0f, Units::mph), 999);
}

TEST(Speed, BadNumbersShowZero) {
  EXPECT_EQ(speedFromMps(std::numeric_limits<float>::quiet_NaN(), Units::mph), 0);
  EXPECT_EQ(speedFromMps(std::numeric_limits<float>::infinity(), Units::mph), 0);
  EXPECT_EQ(speedFromMps(-3.0f, Units::mph), 0);
}

TEST(Speed, ConvertsToWholeKmh) {
  EXPECT_EQ(speedFromMps(0.13f, Units::kmh), 0);
  EXPECT_EQ(speedFromMps(27.7778f, Units::kmh), 100);
  EXPECT_EQ(speedFromMps(26.8224f, Units::kmh), 97);  // 60 mph
  EXPECT_EQ(speedFromMps(5000.0f, Units::kmh), 999);
}

TEST(Speed, Text) {
  EXPECT_EQ(speedText(57, Units::mph), "57 mph");
  EXPECT_EQ(speedText(92, Units::kmh), "92 km/h");
}

TEST(SpeedSampler, InstantFollowsEveryFrame) {
  SpeedSampler s;
  for (int i = 0; i < 100; ++i) EXPECT_EQ(s.sample(1000 + i, i * 1.0f, 0), i * 1.0f);
}

TEST(SpeedSampler, HoldsEachSpeedForTheChosenTime) {
  for (const std::uint32_t every : {1000u, 2000u}) {
    SpeedSampler s;
    int changes = 0;
    std::optional<float> last;
    for (std::uint64_t t = 0; t < 10000; t += 10) {
      const auto v = s.sample(5000 + t, static_cast<float>(t), every);
      changes += v != last;
      last = v;
    }
    EXPECT_EQ(changes, 10000 / static_cast<int>(every));
  }
}

TEST(SpeedSampler, GettingOutAndInIsNeverDelayed) {
  SpeedSampler s;
  EXPECT_EQ(s.sample(1000, 10.0f, 2000), 10.0f);
  EXPECT_EQ(s.sample(1010, std::nullopt, 2000), std::nullopt);
  EXPECT_EQ(s.sample(1020, 3.0f, 2000), 3.0f);
  EXPECT_EQ(s.sample(1500, 9.0f, 2000), 3.0f);
  EXPECT_EQ(s.sample(1510, 9.0f, 0), 9.0f);  // back to instant: at once
}
