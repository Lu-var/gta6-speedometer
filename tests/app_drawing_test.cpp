#include <gtest/gtest.h>

#include <cstdlib>
#include <fstream>

#include "drawing_reader.h"
#include "phone/app_drawing.h"
#include "phone/font.h"

namespace {

using app_drawing::Piece;
using app_drawing::View;

std::vector<View> views() {
  std::vector<View> out;
  for (const Units units : {Units::mph, Units::kmh})
    for (const bool simple : {false, true})
      for (const std::uint32_t ms : {0u, 1000u, 2000u})
        for (const Spot spot : {Spot::back, Spot::mph, Spot::limitAlways, Spot::simple, Spot::twoSeconds,
                                Spot::keep, Spot::use})
          out.push_back({.settings = {.units = units, .simple = simple, .updateMs = ms},
                         .spot = spot,
                         .warning = spot >= Spot::keep,
                         .signOut = simple ? 0.0f : 1.0f});
  return out;
}

}  // namespace

TEST(Font, HasEveryCharacterTheAppShows) {
  for (const char16_t c : std::u16string_view(
           u"Speedometer Units mph km/h Speed limit visibility Dynamic Always Off "
           u"Needs the ring Simplified speedometer Just your speed, "
           u"no ring Speed update rate Instant 1 s 2 s Battery drain Instant checks your speed "
           u"constantly and drains your phone’s battery faster. Keep Use 0123456789"))
    EXPECT_TRUE(hasGlyph(c)) << static_cast<int>(c);
  EXPECT_FALSE(hasGlyph(u'é'));
  EXPECT_NEAR(textWidth(u"mm", 100, Weight::regular), 2 * textWidth(u"m", 100, Weight::regular), 0.01f);
  EXPECT_EQ(textWidth(u"é", 100, Weight::bold), 0);
}

// The game reads the style numbers from one byte, shifted: more than 63 would be misread.
TEST(AppDrawing, EveryPieceIsUsableByTheGame) {
  for (const View& v : views())
    for (int i = 0; i < app_drawing::kPieces; ++i) {
      const Drawing d = app_drawing::draw(static_cast<Piece>(i), v);
      ASSERT_FALSE(d.bytes.empty());
      EXPECT_LT(d.fills.size(), 64u);
      EXPECT_LT(d.strokes.size(), 64u);
      EXPECT_FALSE(readDrawing(d).empty());
    }
}

// Pieces are only repainted when they look different.
TEST(AppDrawing, AChangeTouchesOnlyItsOwnRows) {
  const View a{.signOut = 1};
  View b = a;
  b.settings.updateMs = 1000;
  for (int i = 0; i < app_drawing::kPieces - 1; ++i) {
    const auto piece = static_cast<Piece>(i);
    EXPECT_EQ(app_drawing::draw(piece, a) == app_drawing::draw(piece, b), piece != Piece::rate) << i;
  }
  b = a;
  b.settings.limitShow = LimitShow::always;  // the sign in the preview is out already
  for (int i = 0; i < app_drawing::kPieces - 1; ++i) {
    const auto piece = static_cast<Piece>(i);
    EXPECT_EQ(app_drawing::draw(piece, a) == app_drawing::draw(piece, b), piece != Piece::limit) << i;
  }
}

TEST(AppDrawing, TheIconFillsATile) {
  float right = 0;
  for (const auto& p : readDrawing(app_drawing::drawIcon()))
    for (const auto& c : p.commands) right = std::max(right, c.v[c.op == 'Q' ? 2 : 0]);
  EXPECT_NEAR(right, app_drawing::kIconSize, 1);
}

// Set PHONE_PREVIEW to a file name to look at the screens in a browser.
TEST(AppDrawing, Preview) {
  char* out = nullptr;
  std::size_t n = 0;
  if (_dupenv_s(&out, &n, "PHONE_PREVIEW") != 0 || !out) GTEST_SKIP();
  std::ofstream f(out);
  std::free(out);
  f << "<body style='background:#777;margin:8px'><style>svg{width:366px;margin:4px;"
       "stroke-linecap:round;stroke-linejoin:round}</style>";
  const View shown[]{
      {.signOut = 1},
      {.settings = {.units = Units::kmh, .limitShow = LimitShow::always, .updateMs = 1000},
       .spot = Spot::limitAlways, .signOut = 1},
      {.settings = {.units = Units::kmh, .simple = true, .updateMs = 2000}, .spot = Spot::twoSeconds},
      {.settings = {.updateMs = 1000}, .spot = Spot::keep, .warning = true, .signOut = 1}};
  for (const View& v : shown) {
    f << "<svg viewBox='0 0 864 1536'>";
    for (int i = 0; i < app_drawing::kPieces - !v.warning; ++i)
      f << svg(app_drawing::draw(static_cast<Piece>(i), v));
    f << "</svg>";
  }
  f << "<svg viewBox='0 0 144 144' style='width:144px'>" << svg(app_drawing::drawIcon()) << "</svg>";
}
