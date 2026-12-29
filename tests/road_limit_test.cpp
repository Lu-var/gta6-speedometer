#include <gtest/gtest.h>

#include <cmath>

#include "game/addresses.h"
#include "game/road_limit.h"

namespace {
std::vector<std::uint8_t> gNode;
std::uint32_t gAskedFor = 0;
std::uintptr_t gRoute = 1;
}  // namespace

TEST(RoadLimit, HalfFloats) {
  EXPECT_EQ(halfToFloat(0x3C00), 1.0f);
  EXPECT_EQ(halfToFloat(0x49D3), 11.6484375f);
  EXPECT_EQ(halfToFloat(0xC000), -2.0f);
  EXPECT_EQ(halfToFloat(0), 0.0f);
  EXPECT_TRUE(std::isnan(halfToFloat(0x7C00)));
}

TEST(RoadLimit, ReadsTheRoadUnderThePlayersVehicle) {
  std::vector<std::uint8_t> veh(0x200);
  const std::uint32_t id = 0x41234;
  std::memcpy(&veh[0x9C], &id, 4);
  std::uintptr_t vehicle = reinterpret_cast<std::uintptr_t>(veh.data());
  const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(&vehicle) - rva::kPlayerVehicle;
  gNode.assign(0x34, 0);
  const std::uint16_t half = 0x49D3;
  std::memcpy(&gNode[road_node::kSpeedLimit], &half, 2);
  const RoadFns fns{[](std::uint32_t i) { gAskedFor = i; return gRoute; },
                    [](std::uintptr_t) { return reinterpret_cast<std::uintptr_t>(gNode.data()); }};
  EXPECT_EQ(readRoadLimitMps(base, fns), 11.6484375f);
  EXPECT_EQ(gAskedFor, id);
  gNode[road_node::kFlags] = 0x10;  // a road without a street name
  EXPECT_EQ(readRoadLimitMps(base, fns), 0);
  gNode[road_node::kFlags] = 0x01;
  EXPECT_GT(readRoadLimitMps(base, fns), 0);
  gRoute = 0;
  EXPECT_EQ(readRoadLimitMps(base, fns), 0);
  gRoute = 1;
  const RoadFns crashes{fns.vehicleRoute,
                        [](std::uintptr_t r) { return *reinterpret_cast<std::uintptr_t*>(r); }};
  EXPECT_EQ(readRoadLimitMps(base, crashes), 0);
  vehicle = 0;  // on foot
  EXPECT_EQ(readRoadLimitMps(base, fns), 0);
}
