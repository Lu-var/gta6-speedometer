#include <gtest/gtest.h>

#include <algorithm>
#include <cstring>
#include <vector>

#include "phone/app_list.h"
#include "phone/phone_addresses.h"

namespace {

constexpr std::uint32_t kOurs = 0x1234;
constexpr std::uint64_t kMarks = 0x8100000000000000;  // collector bits in an object's first word

// A stand-in for the script heap: a 2 MB young space that objects are cut from, and the old space
// right after it. One block, as in the game: a young object is never at an old address.
struct World {
  static constexpr std::size_t kYoung = 0x200000 / 8;
  std::vector<std::uint64_t> young = std::vector<std::uint64_t>(kYoung + 0x1000);
  std::size_t used = 8, oldUsed = 0x140;
  std::uintptr_t youngBase = 0;
  std::uint64_t collections = 5;
  int failAt = -1, collectAt = -1, made = 0;
  std::uint64_t types[4][8]{};
  std::uintptr_t oldBase = 0, cardsBase = 0;
  std::uint32_t blocks = 0;
  std::uint64_t extra = 0x200000;
  std::vector<std::uint8_t> cards = std::vector<std::uint8_t>(0x8000);

  std::uintptr_t cut(std::size_t bytes, std::uint64_t type, bool isOld = false) {
    std::uint64_t* space = young.data() + (isOld ? kYoung : 0);
    auto& n = isOld ? oldUsed : used;
    const auto p = reinterpret_cast<std::uintptr_t>(&space[n]);
    n += (bytes + 15) / 16 * 2;
    put(p, 0, type | kMarks);
    return p;
  }
  static void put(std::uintptr_t p, std::size_t off, std::uint64_t v) {
    std::memcpy(reinterpret_cast<void*>(p + off), &v, 8);
  }
  static std::uint64_t get(std::uintptr_t p, std::size_t off) {
    std::uint64_t v;
    std::memcpy(&v, reinterpret_cast<void*>(p + off), 8);
    return v;
  }
  std::uint64_t type(int i) { return reinterpret_cast<std::uint64_t>(types[i]); }
} * w;

class AppListTest : public ::testing::Test {
 protected:
  void SetUp() override {
    w = &world;
    world.youngBase = reinterpret_cast<std::uintptr_t>(world.young.data());
    world.oldBase = world.youngBase + World::kYoung * 8;
    world.cardsBase = reinterpret_cast<std::uintptr_t>(world.cards.data());
    world.types[3][3] = phone::kHomeClass;  // +0x18
  }
  // A home object with `n` tiles; returns the address of its list field.
  std::uintptr_t phoneWith(int n, int length = 16, int room = 16, bool isOld = false) {
    list = world.cut(0x18, world.type(0), isOld);
    data = world.cut(0x28 + 8 * 32, world.type(1), isOld);
    World::put(list, 8, data);
    World::put(list, 0x10, 7ull << 32 | n);
    World::put(data, 8, static_cast<std::uint64_t>(room) << 32 | length);
    for (int i = 0; i < n; ++i) {
      const auto tile = world.cut(0x20, tileType()), box = world.cut(0x10, boxType());
      World::put(tile, 8, 0xAAAA000000000100ull + i);
      World::put(tile, 0x10, 0x5555);
      World::put(tile, 0x18, 0x0101);  // enabled, with a red dot
      World::put(box, 8, tile);
      World::put(data, 0x28 + 8 * i, box);
    }
    const auto object = world.cut(0x200, world.type(3), true);
    home = object + 8;
    World::put(home, 0x28, list);
    return home + 0x28;
  }
  std::uint64_t tileType() { return reinterpret_cast<std::uint64_t>(tileRec); }
  std::uint64_t boxType() { return reinterpret_cast<std::uint64_t>(boxRec); }
  ScriptHeap heap() {
    return {[](std::uint64_t type) -> std::uintptr_t {
              if (w->made == w->failAt) return 0;
              if (w->made++ == w->collectAt) ++w->collections;
              return w->cut(0x20, type);
            },
            [] { return w->collections; },
            reinterpret_cast<std::uintptr_t>(&world.youngBase),
            reinterpret_cast<std::uintptr_t>(&world.blocks),
            reinterpret_cast<std::uintptr_t>(&world.extra),
            reinterpret_cast<std::uintptr_t>(&world.oldBase),
            reinterpret_cast<std::uintptr_t>(&world.cardsBase)};
  }
  std::vector<std::uint64_t> snapshot() {
    return {world.young.begin(), world.young.begin() + world.used};
  }
  // Nothing that existed before may have changed.
  void expectUntouched(const std::vector<std::uint64_t>& before) {
    EXPECT_TRUE(std::equal(before.begin(), before.end(), world.young.begin()));
  }
  World world;
  std::uint64_t tileRec[8]{}, boxRec[8]{};
  std::uintptr_t list = 0, data = 0, home = 0;
};

}  // namespace

TEST_F(AppListTest, ReadsTheTiles) {
  phoneWith(10);
  const auto a = readAppList(list, kOurs);
  ASSERT_TRUE(a);
  EXPECT_EQ(a->count, 10u);
  EXPECT_EQ(a->room, 16u);
  EXPECT_EQ(a->changes, 7u);
  EXPECT_EQ(a->lastApp, 0x109u);
  EXPECT_EQ(a->tileType, tileType());
  EXPECT_FALSE(a->hasOurs);
  EXPECT_TRUE(readAppList(list, 0x103)->hasOurs);
}

TEST_F(AppListTest, RefusesWhatIsNotAListOfTiles) {
  EXPECT_FALSE(readAppList(0, kOurs));
  EXPECT_FALSE(readAppList(0x123456789A8, kOurs));  // nothing there
  phoneWith(3);
  World::put(list, 0x10, 0);
  EXPECT_FALSE(readAppList(list, kOurs));  // empty
  World::put(list, 0x10, 17);
  EXPECT_FALSE(readAppList(list, kOurs));  // more than fit
  World::put(list, 0x10, 3);
  EXPECT_TRUE(readAppList(list, kOurs));
  World::put(World::get(data, 0x30), 0, tileType());  // one box of another type
  EXPECT_FALSE(readAppList(list, kOurs));
}

TEST_F(AppListTest, FindsTheListNearAChangedField) {
  const auto field = phoneWith(4);
  EXPECT_EQ(findAppListField(heap(), field, kOurs), field);
  EXPECT_EQ(findAppListField(heap(), field + 0x40, kOurs), field);
  EXPECT_EQ(findAppListField(heap(), field + 0x1C, kOurs), field);  // a small field
  World::put(home, 0x20, list);  // a second pointer to it, further from the change
  EXPECT_EQ(findAppListField(heap(), field, kOurs), field);
  EXPECT_FALSE(findAppListField(heap(), 0, kOurs));
}

TEST_F(AppListTest, AddsOneTileAtTheEnd) {
  const auto field = phoneWith(10);
  auto before = snapshot();
  ASSERT_EQ(addTile(heap(), field, kOurs, 0x7777), nullptr);
  const auto a = readAppList(list, kOurs);
  ASSERT_TRUE(a);
  EXPECT_EQ(a->count, 11u);
  EXPECT_EQ(a->changes, 8u);
  EXPECT_EQ(a->lastApp, kOurs);
  EXPECT_EQ(World::get(a->lastTile, 8), kOurs);  // no label
  EXPECT_EQ(World::get(a->lastTile, 0x10), 0x7777u);
  EXPECT_EQ(World::get(a->lastTile, 0x18), 0x0100u);  // enabled, no red dot
  // Of what was there, only the count and the next free place changed.
  const auto at = [&](std::uintptr_t p) { return (p - world.youngBase) / 8; };
  before[at(list + 0x10)] = world.young[at(list + 0x10)];
  before[at(data + 0x28 + 80)] = world.young[at(data + 0x28 + 80)];
  expectUntouched(before);
  EXPECT_STREQ(addTile(heap(), field, kOurs, 0x7777), "already there");
}

TEST_F(AppListTest, ChangesNothingWhenAnythingIsOff) {
  const auto field = phoneWith(10);
  for (int i = 0; i < 2; ++i) {
    const auto before = snapshot();
    world.made = 0, world.failAt = i, world.collectAt = -1;
    EXPECT_STREQ(addTile(heap(), field, kOurs, 1), "the game made no object");
    expectUntouched(before);
    world.made = 0, world.failAt = -1, world.collectAt = i;
    EXPECT_STREQ(addTile(heap(), field, kOurs, 1), "a collection ran meanwhile");
    expectUntouched(before);
  }
}

// What the game does on the user's PC: the list is an old object, its length is just the count.
TEST_F(AppListTest, AnOldListGetsItsCardAndLength) {
  const auto field = phoneWith(14, 14, 16, true);
  ASSERT_EQ(addTile(heap(), field, kOurs, 0x7777), nullptr);
  const auto a = readAppList(list, kOurs);
  ASSERT_TRUE(a);
  EXPECT_EQ(a->count, 15u);
  EXPECT_EQ(a->length, 15u);
  EXPECT_EQ(a->room, 16u);
  EXPECT_EQ(a->lastApp, kOurs);
  const std::size_t card = (data + 0x28 + 8 * 14 - world.oldBase) >> 9;
  for (std::size_t i = 0; i < world.cards.size(); ++i) EXPECT_EQ(world.cards[i], i == card) << i;
}

TEST_F(AppListTest, AYoungListNeedsNoCard) {
  ASSERT_EQ(addTile(heap(), phoneWith(10), kOurs, 1), nullptr);
  EXPECT_EQ(readAppList(list, kOurs)->length, 16u);
  EXPECT_EQ(std::count(world.cards.begin(), world.cards.end(), 0), 0x8000);
}

TEST_F(AppListTest, ARoomThatMakesNoSenseIsNotUsed) {
  EXPECT_STREQ(addTile(heap(), phoneWith(14, 14, 5), kOurs, 1), "the list is full");
  EXPECT_STREQ(addTile(heap(), phoneWith(14, 14, 0x7FFF), kOurs, 1), "the list is full");
}

TEST_F(AppListTest, AFullListIsLeftAlone) {
  const auto field = phoneWith(16);
  EXPECT_STREQ(addTile(heap(), field, kOurs, 1), "the list is full");
  EXPECT_EQ(world.made, 0);
}

TEST_F(AppListTest, KnowsTheHomeObjectByItsClass) {
  const auto field = phoneWith(4);
  EXPECT_EQ(homeOfListField(field), home);
  EXPECT_FALSE(isYoung(heap(), home));
  world.types[3][3] = 0;
  EXPECT_FALSE(homeOfListField(field));
}
