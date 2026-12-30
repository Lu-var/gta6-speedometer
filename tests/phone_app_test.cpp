#include <gtest/gtest.h>

#include "phone/phone_app.h"
#include "phone/phone_keys.h"

namespace {

struct Player {
  PhoneApp app;
  Player& go(std::initializer_list<Button> list) {
    for (const Button b : list) last = app.press(b);
    return *this;
  }
  PhoneApp::Result last;
};
constexpr auto U = Button::up, D = Button::down, L = Button::left, R = Button::right,
               OK = Button::select, BACK = Button::back;

}  // namespace

TEST(PhoneApp, StartsOnTheUnitsAndSwitchesThem) {
  Player p;
  p.app.open({});
  EXPECT_EQ(p.app.spot(), Spot::mph);
  p.go({OK});
  EXPECT_FALSE(p.last.changed);  // already mph
  p.go({R});
  EXPECT_EQ(p.app.settings().units, Units::mph);  // the focus alone changes nothing
  p.go({OK});
  EXPECT_TRUE(p.last.changed);
  EXPECT_EQ(p.app.settings().units, Units::kmh);
}

TEST(PhoneApp, TheFocusStaysOnThePage) {
  Player p;
  p.go({U, U, U, L});
  EXPECT_EQ(p.app.spot(), Spot::back);
  p.go({D, R, D});
  EXPECT_EQ(p.app.spot(), Spot::limitAlways);
  p.go({R, R});
  EXPECT_EQ(p.app.spot(), Spot::limitOff);
  p.go({D, D, R, R, R, D});
  EXPECT_EQ(p.app.spot(), Spot::twoSeconds);
  p.go({U});
  EXPECT_EQ(p.app.spot(), Spot::simple);
}

TEST(PhoneApp, ChoosesWhenTheLimitShows) {
  Player p;
  p.go({D, OK});
  EXPECT_FALSE(p.last.changed);  // dynamic is the default
  p.go({R, OK});
  EXPECT_TRUE(p.last.changed);
  EXPECT_EQ(p.app.settings().limitShow, LimitShow::always);
  p.go({R, OK});
  EXPECT_EQ(p.app.settings().limitShow, LimitShow::off);
  p.go({L, L, OK});
  EXPECT_EQ(p.app.settings(), Settings{});
}

TEST(PhoneApp, SimplifiedTurnsTheLimitRowOff) {
  Player p;
  p.go({D, D, OK});
  EXPECT_TRUE(p.app.settings().simple);
  EXPECT_FALSE(p.app.limitUsable());
  p.go({U});
  EXPECT_EQ(p.app.spot(), Spot::mph);  // past the limit row
}

TEST(PhoneApp, OnlyComingBackToInstantWarns) {
  Player p;
  p.go({D, D, D, OK});
  EXPECT_FALSE(p.app.warning());  // it is instant already
  p.go({R, R, OK});
  EXPECT_EQ(p.app.settings().updateMs, 2000u);
  p.go({L, OK});
  EXPECT_EQ(p.app.settings().updateMs, 1000u);
  EXPECT_FALSE(p.app.warning());
  p.go({L, OK});
  EXPECT_TRUE(p.app.warning());
  EXPECT_FALSE(p.last.changed);
  EXPECT_EQ(p.app.spot(), Spot::keep);
  EXPECT_EQ(p.app.settings().updateMs, 1000u);
}

TEST(PhoneApp, TheWarningKeepsOrChanges) {
  const auto warned = [] {
    Player p;
    p.app.open({.updateMs = 2000});
    p.go({D, D, D, OK});
    EXPECT_TRUE(p.app.warning());
    p.go({U, D, L});  // nothing behind it can be reached
    EXPECT_EQ(p.app.spot(), Spot::keep);
    return p;
  };
  Player p = warned().go({OK});
  EXPECT_FALSE(p.app.warning());
  EXPECT_EQ(p.app.settings().updateMs, 2000u);
  EXPECT_EQ(p.app.spot(), Spot::twoSeconds);

  p = warned().go({BACK});
  EXPECT_FALSE(p.last.leave);
  EXPECT_FALSE(p.app.warning());
  EXPECT_EQ(p.app.settings().updateMs, 2000u);

  p = warned().go({R, OK});
  EXPECT_TRUE(p.last.changed);
  EXPECT_EQ(p.app.settings().updateMs, 0u);
  EXPECT_EQ(p.app.spot(), Spot::instant);
}

TEST(PhoneApp, BackLeaves) {
  Player p;
  EXPECT_TRUE(p.go({BACK}).last.leave);
  EXPECT_TRUE(p.go({U, OK}).last.leave);  // the arrow at the top
}

TEST(PhoneApp, FollowsTheIniFile) {
  Player p;
  p.app.open({.margins = {5, 6}, .updateMs = 1000});
  p.go({D, D, D, OK});
  ASSERT_TRUE(p.app.warning());
  p.app.sync({.margins = {5, 6}, .updateMs = 0});
  EXPECT_FALSE(p.app.warning());
  EXPECT_EQ(p.app.spot(), Spot::instant);
  p.go({U, U});
  p.go({R});
  ASSERT_EQ(p.app.spot(), Spot::limitAlways);
  p.app.sync({.margins = {5, 6}, .simple = true});
  EXPECT_EQ(p.app.spot(), Spot::simple);
  p.go({U, R, OK});
  EXPECT_EQ(p.app.settings(), (Settings{.margins = {5, 6}, .units = Units::kmh, .simple = true}));
}

TEST(PhoneKeys, OnlyFreshPressesCount) {
  constexpr std::uint32_t select = 1u << 4, down = 1u << 1;
  PhoneKeys k;
  k.begin(select);  // the press that opened the app
  EXPECT_TRUE(k.pressed(select).empty());
  EXPECT_EQ(k.pressed(select | down), std::vector{Button::down});
  EXPECT_TRUE(k.pressed(0).empty());
  EXPECT_EQ(k.pressed(select), std::vector{Button::select});
}

TEST(PhoneKeys, QuietNeedsAMomentWithoutAnything) {
  PhoneKeys k;
  EXPECT_FALSE(k.quiet(0, 1000));
  EXPECT_FALSE(k.quiet(1, 1090));
  EXPECT_FALSE(k.quiet(0, 1110));
  EXPECT_FALSE(k.quiet(0, 1200));
  EXPECT_TRUE(k.quiet(0, 1210));
}
