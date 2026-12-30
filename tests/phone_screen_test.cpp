#include <gtest/gtest.h>

#include <algorithm>
#include <cstring>
#include <deque>
#include <map>
#include <set>

#include "game/addresses.h"
#include "phone/phone_addresses.h"
#include "phone/phone_screen.h"

namespace {

using Buf = std::vector<std::uint8_t>;
std::uintptr_t u(const void* p) { return reinterpret_cast<std::uintptr_t>(p); }
template <class T>
void put(std::uintptr_t w, std::size_t off, T v) {
  std::memcpy(reinterpret_cast<void*>(w + off), &v, sizeof v);
}
template <class T>
T get(std::uintptr_t w, std::size_t off) {
  T v;
  std::memcpy(&v, reinterpret_cast<void*>(w + off), sizeof v);
  return v;
}

struct Fake {
  std::deque<Buf> shapes;
  std::deque<std::vector<std::uintptr_t>> lists;
  std::map<std::uintptr_t, std::uint64_t> living;
  std::map<std::uintptr_t, int> drawn;
  std::deque<std::string> words;
  std::set<std::uintptr_t> forbidden;  // widgets of a phone that is gone
  std::uint64_t lastId = 0;
  int heapDepth = 0;
  bool canInsert = true;
} g;

std::uintptr_t touch(void* w) {
  EXPECT_FALSE(g.forbidden.contains(u(w)));
  return u(w);
}

ScreenFns fakeFns() {
  return {[]() -> void* { return g.shapes.emplace_back(0x178).data(); },
          [](void* panel, void* child, std::uint32_t index) -> std::uint8_t {
            const auto at = touch(panel);
            const auto n = get<std::uint32_t>(at, widget::kChildCount);
            if (!g.canInsert) return 0;
            EXPECT_LT(n, get<std::uint32_t>(at, widget::kChildCapacity));
            const auto list = get<std::uintptr_t>(at, widget::kChildren);
            for (auto i = n; i > std::min(index, n); --i)
              put(list, i * 8, get<std::uintptr_t>(list, i * 8 - 8));
            put(list, std::min(index, n) * 8, u(child));
            put(at, widget::kChildCount, n + 1);
            put(u(child), widget::kParent, at);
            return 1;
          },
          [](void* w, std::uint32_t) { touch(w); },
          [](void* w, std::uint8_t v) { put(touch(w), widget::kVisible, v); },
          [](void* w, const char* t) {
            put(touch(w), widget::kText, g.words.emplace_back(t).c_str());
          },
          [](void* w) { touch(w); },
          [](void* saved, std::uint32_t) -> void* { ++g.heapDepth; put(u(saved), 0, std::uintptr_t{77}); return saved; },
          [](std::uintptr_t) { --g.heapDepth; },
          [](std::uint64_t, std::uint64_t n) -> void* { return g.lists.emplace_back(n / 8).data(); },
          [](std::uintptr_t w) { return g.living[w] = ++g.lastId; },
          [](std::uintptr_t w, Drawing) { ++g.drawn[w]; },
          [](std::uintptr_t w, std::uint64_t id) { return g.living.contains(w) && g.living[w] == id; }};
}

// The home screen as the game builds it, with the names the code goes by.
struct Phone {
  std::deque<Buf> all;
  std::deque<std::vector<std::uintptr_t>> lists;
  std::uintptr_t top, panel, dock, wallpaper, status, grid, pill, name, spare;
  std::vector<std::uintptr_t> tiles, contents;

  explicit Phone(int count = 15) {
    std::vector<std::uintptr_t> t;
    for (int i = 0; i < count; ++i) {
      contents.push_back(make(phone::kTileContentName, {make(1), make(2)}));
      tiles.push_back(make(100 + i, {make(3), contents.back(), make(4)}));
    }
    wallpaper = make(10), status = make(phone::kStatusBarName), spare = make(11);
    put(spare, widget::kVisible, std::uint8_t{0});
    grid = make(phone::kGridName, tiles);
    name = make(phone::kNameText);
    pill = make(phone::kNamePill, {make(12), name});
    dock = make(phone::kDockName, {wallpaper, status, grid, pill, spare});
    panel = make(phone::kPanelName, {make(13), dock});
    put(panel, widget::kSize, std::array{864.0f, 1536.0f});
    top = make(phone::kChannel, {make(14, {panel})});
  }
  std::uintptr_t make(std::uint32_t hash, std::vector<std::uintptr_t> children = {}) {
    const auto w = u(all.emplace_back(0x200).data());
    put(w, widget::kNameHash, hash);
    put(w, widget::kVisible, std::uint8_t{1});
    put(w, widget::kShown, std::uint8_t{1});
    for (const auto c : children) put(c, widget::kParent, w);
    auto& l = lists.emplace_back(std::move(children));
    put(w, widget::kChildren, u(l.data()));
    put(w, widget::kChildCount, static_cast<std::uint32_t>(l.size()));
    put(w, widget::kChildCapacity, static_cast<std::uint32_t>(l.size()));
    return w;
  }
  void destroy() {  // with everything the app added
    for (auto& b : all) g.forbidden.insert(u(b.data()));
    for (auto& [w, id] : g.living) g.forbidden.insert(w);
    g.living.clear();
  }
};

std::vector<std::uintptr_t> childrenOf(std::uintptr_t w) {
  std::vector<std::uintptr_t> out;
  for (std::uint32_t i = 0; i < get<std::uint32_t>(w, widget::kChildCount); ++i)
    out.push_back(get<std::uintptr_t>(get<std::uintptr_t>(w, widget::kChildren), 8 * i));
  return out;
}
bool seen(std::uintptr_t w) { return get<std::uint8_t>(w, widget::kVisible) == 1; }
std::string words(std::uintptr_t w) {
  const auto p = get<const char*>(w, widget::kText);
  return p ? p : "";
}

class Screen : public ::testing::Test {
 protected:
  void SetUp() override { g = {}; }
  void TearDown() override { EXPECT_EQ(g.heapDepth, 0); }
  std::vector<std::string> log;
  Phone p;
  PhoneScreen s{fakeFns(), [this](const std::string& line) { log.push_back(line); }};
};

}  // namespace

TEST_F(Screen, GoesUnderAndOverTheHomeScreen) {
  s.focus(p.tiles[0], false);
  const auto parts = childrenOf(p.panel);
  ASSERT_EQ(parts.size(), 2u + app_drawing::kPieces);
  EXPECT_EQ(parts[2], p.dock);  // the background is below everything
  for (const auto& w : g.shapes) EXPECT_FALSE(seen(u(w.data())));
  s.focus(p.tiles[3], false);
  EXPECT_EQ(childrenOf(p.panel), parts);
}

TEST_F(Screen, OpenHidesAllButTheStatusBarAndCloseBringsItBack) {
  s.focus(p.tiles[14], true);
  ASSERT_TRUE(s.open());
  s.draw({});
  for (const auto w : {p.wallpaper, p.grid, p.pill, p.spare}) EXPECT_FALSE(seen(w));
  EXPECT_TRUE(seen(p.status));
  EXPECT_TRUE(seen(p.dock));
  const auto parts = childrenOf(p.panel);
  EXPECT_TRUE(seen(parts[0]));
  EXPECT_TRUE(seen(parts[3]));
  EXPECT_FALSE(seen(parts.back()));  // no warning
  put(p.grid, widget::kVisible, std::uint8_t{1});  // the game shows it again
  s.draw({});
  EXPECT_FALSE(seen(p.grid));
  s.close();
  for (const auto w : {p.wallpaper, p.grid, p.pill, p.status}) EXPECT_TRUE(seen(w));
  EXPECT_FALSE(seen(p.spare));  // was hidden before
  for (const auto w : parts) EXPECT_EQ(seen(w), w == p.dock || get<std::uint32_t>(w, widget::kNameHash) == 13);
}

TEST_F(Screen, RepaintsOnlyWhatChanged) {
  s.focus(p.tiles[14], true);
  s.open();
  s.draw({});
  const auto before = g.drawn;
  s.draw({});
  EXPECT_EQ(g.drawn, before);
  s.draw({.spot = Spot::kmh});
  int changed = 0;
  for (const auto& [w, n] : g.drawn) changed += !before.contains(w) || n != before.at(w);
  EXPECT_EQ(changed, 1);
  s.draw({.spot = Spot::keep, .warning = true});
  EXPECT_TRUE(seen(childrenOf(p.panel).back()));
  s.draw({.spot = Spot::instant});
  EXPECT_FALSE(seen(childrenOf(p.panel).back()));
}

TEST_F(Screen, OurTileGetsItsIconBeforeItHasTheFocus) {
  s.focus(p.tiles[0], false);
  s.tick();
  for (const auto c : p.contents) EXPECT_EQ(childrenOf(c).size(), 2u);  // not known which yet
  s.setTileIndex(14);
  for (int i = 0; i < 3; ++i) s.tick();
  for (int i = 0; i < 15; ++i) EXPECT_EQ(childrenOf(p.contents[i]).size(), i == 14 ? 3u : 2u) << i;
  EXPECT_TRUE(seen(childrenOf(p.contents[14])[2]));
}

TEST_F(Screen, TheIconMovesToTheTileThatOpensOurApp) {
  s.setTileIndex(13);
  s.focus(p.tiles[0], false);
  s.tick();
  const auto wrong = childrenOf(p.contents[13])[2];
  EXPECT_TRUE(seen(wrong));
  s.focus(p.tiles[14], true);
  s.tick();
  EXPECT_FALSE(seen(wrong));
  EXPECT_TRUE(seen(childrenOf(p.contents[14])[2]));
}

TEST_F(Screen, ATileNotMadeYetIsWaitedFor) {
  s.setTileIndex(20);
  s.focus(p.tiles[0], false);
  s.tick();
  EXPECT_TRUE(log.empty());
}

TEST_F(Screen, NamesOurAppUnderTheTiles) {
  put(p.pill, widget::kVisible, std::uint8_t{0});  // the game has no name for it
  s.focus(p.tiles[14], true);
  s.tick();
  EXPECT_EQ(words(p.name), "Speedometer");
  EXPECT_TRUE(seen(p.pill));
  const auto made = g.words.size();
  s.tick();
  EXPECT_EQ(g.words.size(), made);  // once is enough
  s.focus(p.tiles[2], false);
  g.words.push_back("Bank");
  put(p.name, widget::kText, g.words.back().c_str());  // the game's own next name
  for (int i = 0; i < 20; ++i) s.tick();
  EXPECT_EQ(words(p.name), "Bank");
  EXPECT_TRUE(seen(p.pill));
}

TEST_F(Screen, OurNameDoesNotStayBehind) {
  put(p.pill, widget::kVisible, std::uint8_t{0});
  s.focus(p.tiles[14], true);
  s.tick();
  s.focus(p.tiles[2], false);
  for (int i = 0; i < 20; ++i) s.tick();
  EXPECT_FALSE(seen(p.pill));
}

TEST_F(Screen, NothingOfADestroyedPhoneIsTouched) {
  s.setTileIndex(14);
  s.focus(p.tiles[14], true);
  s.tick();
  s.open();
  s.draw({});
  p.destroy();
  EXPECT_FALSE(s.onScreen());
  s.draw({.spot = Spot::kmh});
  s.close();
  s.tick();
  EXPECT_FALSE(s.isOpen());
  Phone next;
  s.focus(next.tiles[0], false);
  s.tick();
  EXPECT_EQ(childrenOf(next.panel).size(), 2u + app_drawing::kPieces);
  EXPECT_EQ(childrenOf(next.contents[14]).size(), 3u);
}

TEST_F(Screen, APhonePutAwayIsNotOnScreen) {
  s.focus(p.tiles[14], true);
  s.open();
  EXPECT_TRUE(s.onScreen());
  put(p.panel, widget::kShown, std::uint8_t{0});
  EXPECT_FALSE(s.onScreen());
  s.close();
  EXPECT_TRUE(seen(p.grid));
  EXPECT_FALSE(s.open());
}

TEST_F(Screen, OtherScreensAreLeftAlone) {
  put(p.top, widget::kNameHash, 5u);
  s.focus(p.tiles[14], true);
  put(p.top, widget::kNameHash, phone::kChannel);
  put(p.panel, widget::kSize, std::array{512.0f, 1024.0f});
  s.focus(p.tiles[14], true);
  s.focus(0, true);
  s.focus(0x123456789A8, true);
  s.tick();
  EXPECT_FALSE(s.open());
  EXPECT_TRUE(g.shapes.empty());
}

TEST_F(Screen, ARefusalIsNotRepeated) {
  g.canInsert = false;
  for (int i = 0; i < 3; ++i) s.focus(p.tiles[14], true);
  s.tick();
  EXPECT_FALSE(s.open());
  EXPECT_EQ(log.size(), 1u);
  EXPECT_EQ(g.shapes.size(), 1u);
}

TEST_F(Screen, AReplacedPartOfTheHomeScreenIsNotTouched) {
  s.focus(p.tiles[14], true);
  s.open();
  s.draw({});
  // The game drops the dock; its memory still looks the same.
  const auto list = get<std::uintptr_t>(p.panel, widget::kChildren);
  for (std::uint32_t i = 0; i < get<std::uint32_t>(p.panel, widget::kChildCount); ++i)
    if (get<std::uintptr_t>(list, 8 * i) == p.dock) {
      const auto next = p.make(77);
      put(next, widget::kParent, p.panel);
      put(list, 8 * i, next);
    }
  for (const auto w : {p.dock, p.wallpaper, p.status, p.grid, p.pill, p.name}) g.forbidden.insert(w);
  EXPECT_FALSE(s.onScreen());
  s.draw({.spot = Spot::kmh});
  s.close();
  s.tick();
  for (const auto& w : g.shapes) EXPECT_FALSE(seen(u(w.data())));
}
