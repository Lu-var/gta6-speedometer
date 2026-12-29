#include <gtest/gtest.h>
#include <windows.h>

#include <cstring>
#include <vector>

#include "game/addresses.h"
#include "game/player_vehicle.h"

namespace {

using Buf = std::vector<std::uint8_t>;
std::uintptr_t at(const Buf& b) { return reinterpret_cast<std::uintptr_t>(b.data()); }
template <class T>
void put(Buf& b, std::size_t off, T v) { std::memcpy(b.data() + off, &v, sizeof v); }

// The three globals live far apart: reserve the span, commit only their pages.
struct World {
  std::uint8_t* image = static_cast<std::uint8_t*>(
      VirtualAlloc(nullptr, 0x0B06D000, MEM_RESERVE, PAGE_READWRITE));
  Buf veh = Buf(0x200), inst = Buf(0x100), awake = Buf(0x200), resting = Buf(0x200);
  Buf pauseA = Buf(0x40), pauseB = Buf(0x40);

  World() {
    global(rva::kPlayerVehicle, at(veh));
    global(rva::kPauseA, at(pauseA));
    global(rva::kPauseB, at(pauseB));
    put(veh, 0x9C, std::uint32_t{0x40005});
    put(veh, 0x38, at(inst));
    put(inst, 0x20, at(resting));
    put(inst, 0x28, at(awake));
    const float v[3] = {3, 4, 12};
    std::memcpy(awake.data() + 0x80, v, sizeof v);
  }
  ~World() { VirtualFree(image, 0, MEM_RELEASE); }
  void global(std::uint32_t r, std::uintptr_t v) {
    VirtualAlloc(image + r, 8, MEM_COMMIT, PAGE_READWRITE);
    std::memcpy(image + r, &v, sizeof v);
  }
  std::optional<float> speed() const {
    return readPlayerVehicleSpeed(reinterpret_cast<std::uintptr_t>(image));
  }
};

}  // namespace

TEST(PlayerVehicle, ReadsVelocityLength) {
  World w;
  ASSERT_TRUE(w.speed());
  EXPECT_FLOAT_EQ(*w.speed(), 13.0f);
}

TEST(PlayerVehicle, UsesInstanceVelocityWithoutCollider) {
  World w;
  put(w.inst, 0x28, std::uintptr_t{0});
  const float v[3] = {0, 2, 0};
  std::memcpy(w.resting.data() + 0xD0, v, sizeof v);
  EXPECT_FLOAT_EQ(w.speed().value_or(-1), 2.0f);
}

TEST(PlayerVehicle, ParkedWithoutPhysicsIsZeroNotHidden) {
  World w;
  put(w.veh, 0x38, std::uintptr_t{0});
  EXPECT_FLOAT_EQ(w.speed().value_or(-1), 0.0f);
}

TEST(PlayerVehicle, NothingOnFootInAircraftOrPaused) {
  {
    World w;
    w.global(rva::kPlayerVehicle, 0);
    EXPECT_FALSE(w.speed());
  }
  for (const std::uint8_t type : {std::uint8_t{1}, std::uint8_t{5}, std::uint8_t{6}}) {
    World w;
    put(w.veh, 0xFA, type);
    EXPECT_FALSE(w.speed()) << int(type);
  }
  {
    World w;
    put(w.pauseA, 1, std::uint8_t{1});
    EXPECT_FALSE(w.speed());
  }
  {
    World w;
    put(w.pauseB, 0x10, std::uint32_t{4});
    EXPECT_FALSE(w.speed());
  }
}

TEST(PlayerVehicle, SurvivesStalePointers) {
  World w;
  w.global(rva::kPlayerVehicle, 0x12340000);  // unmapped
  EXPECT_FALSE(w.speed());
  World n;
  put(n.veh, 0x9C, std::uint32_t{0x60005});  // memory reused by a ped
  EXPECT_FALSE(n.speed());
}
