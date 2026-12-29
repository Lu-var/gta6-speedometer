#include <gtest/gtest.h>

#include "core/layout.h"

TEST(Layout, MirrorsLeftToRight) {
  const Placement p = toBottomRight({96, 1, 4, 96, kAlignLeft}, {}, true);
  EXPECT_EQ(p, (Placement{4, 1, 96, 96, kAlignRight}));
}

TEST(Layout, UserMarginsCountOnce) {
  const Margins m{40, 20};
  EXPECT_EQ(toBottomRight({96, 1, 0, 96, 0}, m, true), (Placement{0, 1, 40, 20, kAlignRight}));
  EXPECT_EQ(toBottomRight({96, 1, 0, 96, 0}, m, false), (Placement{0, 1, 0, 0, kAlignRight}));
}

TEST(Layout, OnlyTheGivenMarginChanges) {
  EXPECT_EQ(toBottomRight({96, 0, 0, 96, 0}, {-1, 10}, true),
            (Placement{0, 0, 96, 10, kAlignRight}));
}
