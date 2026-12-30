#include "phone/phone_screen.h"

#include <algorithm>
#include <cstring>

#include "game/addresses.h"
#include "game/safe_mem.h"
#include "phone/phone_addresses.h"

namespace {

constexpr std::uint32_t kFirstShapeName = 0x53505010, kIconName = 0x53505002;
constexpr char kAppName[] = "Speedometer";
constexpr std::uint32_t kLast = 0xFFFFFFFF;

void* ptr(std::uintptr_t a) { return reinterpret_cast<void*>(a); }

std::uintptr_t parentOf(std::uintptr_t w) {
  std::uintptr_t p = 0;
  return readAt(w + widget::kParent, p) ? p : 0;
}

bool hasName(std::uintptr_t w, std::uint32_t name) {
  std::uint32_t hash = 0;
  return w && readAt(w + widget::kNameHash, hash) && hash == name;
}

// Empty if anything about the list is odd.
std::vector<std::uintptr_t> childrenOf(std::uintptr_t w) {
  std::uint32_t count = 0, room = 0;
  std::uintptr_t list = 0;
  std::vector<std::uintptr_t> out;
  if (!readAt(w + widget::kChildCount, count) || !readAt(w + widget::kChildCapacity, room) ||
      !readAt(w + widget::kChildren, list) || count > 256 || room < count)
    return out;
  for (std::uint32_t i = 0; i < count; ++i) {
    std::uintptr_t c = 0;
    if (!readAt(list + 8ull * i, c) || !c || parentOf(c) != w) return {};
    out.push_back(c);
  }
  return out;
}

std::uintptr_t childNamed(std::uintptr_t w, std::uint32_t name) {
  for (const std::uintptr_t c : childrenOf(w))
    if (hasName(c, name)) return c;
  return 0;
}

std::uint8_t visible(std::uintptr_t w) {
  std::uint8_t v = 0;
  readAt(w + widget::kVisible, v);
  return v;
}

bool shows(std::uintptr_t textWidget, const char (&words)[sizeof kAppName]) {
  std::uintptr_t at = 0;
  std::array<char, sizeof kAppName> now{};
  return readAt(textWidget + widget::kText, at) && readAt(at, now) &&
         std::memcmp(now.data(), words, sizeof words) == 0;
}

}  // namespace

std::optional<PhoneScreen::Home> PhoneScreen::homeOf(std::uintptr_t tile) {
  Home h;
  h.grid = parentOf(tile);
  h.dock = hasName(h.grid, phone::kGridName) ? parentOf(h.grid) : 0;
  h.panel = hasName(h.dock, phone::kDockName) ? parentOf(h.dock) : 0;
  if (!hasName(h.panel, phone::kPanelName)) return std::nullopt;
  std::array<float, 2> size{};
  if (!readAt(h.panel + widget::kSize, size) || size[0] != app_drawing::kWidth ||
      size[1] != app_drawing::kHeight)
    return std::nullopt;
  std::uintptr_t top = h.panel;
  for (int i = 0; i < 20 && parentOf(top); ++i) top = parentOf(top);
  return hasName(top, phone::kChannel) ? std::optional(h) : std::nullopt;
}

PhoneScreen::Shape PhoneScreen::addShape(std::uintptr_t parent, std::uint32_t name, float w,
                                         float h, std::uint32_t index) {
  std::uint32_t room = 0, count = 0;
  std::uintptr_t children = 0;
  if (!readAt(parent + widget::kChildCapacity, room) ||
      !readAt(parent + widget::kChildCount, count) ||
      !readAt(parent + widget::kChildren, children) || room < count || count > 4096)
    return {};
  Shape made;
  std::uintptr_t heap = 0;
  fns_.heapEnter(&heap, 0);
  // As in RingHud: make room first and leave the old list allocated for whoever is reading it.
  bool ok = room > count;
  if (!ok) {
    const std::uint32_t bigger = count + app_drawing::kPieces;
    void* list = fns_.heapAlloc(8, bigger * 8ull);
    ok = list && (!count || safeCopy(list, ptr(children), count * 8ull)) &&
         writeAt(parent + widget::kChildren, reinterpret_cast<std::uintptr_t>(list)) &&
         writeAt(parent + widget::kChildCapacity, bigger);
  }
  if (ok) made.at = reinterpret_cast<std::uintptr_t>(fns_.newShape());
  if (made.at) made.id = fns_.adopt(made.at);
  if (made.id) {
    fns_.setVisible(ptr(made.at), 0);
    writeAt(made.at + widget::kNameHash, name);
    writeAt(made.at + widget::kFixedSize, std::array{w, h});
    writeAt(made.at + widget::kSizeModes, std::array<std::uint32_t, 2>{0, 0});
    writeAt(made.at + widget::kHAlign, std::array<std::uint32_t, 2>{0, 0});  // top left
    writeAt(made.at + widget::kMargins, std::array<float, 4>{});
    if (!fns_.insertChild(ptr(parent), ptr(made.at), index)) made = {};
  } else {
    made = {};
  }
  fns_.heapLeave(heap);
  return made;
}

// The background goes under everything on the home screen, the rest over it.
bool PhoneScreen::attach(const Home& home) {
  for (int i = 0; i < app_drawing::kPieces; ++i) {
    shapes_[i] = addShape(home.panel, kFirstShapeName + i, app_drawing::kWidth,
                          app_drawing::kHeight, i ? kLast : 0);
    if (!shapes_[i].at) return false;
  }
  return true;
}

void PhoneScreen::focus(std::uintptr_t tile, bool ours) {
  oursFocused_ = ours;
  sinceFocus_ = 0;
  if (failed_) return;
  const auto home = homeOf(tile);
  if (!home) return;
  if (!usable() || home->panel != home_.panel) {
    // The game has made the phone's screen anew.
    open_ = false;
    hidden_.clear();
    shapes_ = {};
    icon_ = {};
    nameForced_ = false;
    if (!attach(*home)) {
      failed_ = true;
      home_ = {};
      shapes_ = {};
      return say("the app could not be added to the phone");
    }
  }
  home_ = *home;
  if (!ours) return;
  // The surest word on where our tile is.
  const auto tiles = childrenOf(home_.grid);
  const auto it = std::ranges::find(tiles, tile);
  if (it != tiles.end()) tileIndex_ = static_cast<int>(it - tiles.begin());
}

bool PhoneScreen::homeWhole() const {
  const auto has = [](std::uintptr_t parent, std::uintptr_t child) {
    const auto all = childrenOf(parent);
    return std::ranges::find(all, child) != all.end();
  };
  return has(home_.panel, home_.dock) && has(home_.dock, home_.grid);
}

void PhoneScreen::setTileIndex(int index) { tileIndex_ = index; }

void PhoneScreen::tick() {
  if (!usable() || !onScreen() || open_) return;
  placeIcon();
  name();
}

void PhoneScreen::placeIcon() {
  if (iconFailed_ || tileIndex_ < 0) return;
  const auto tiles = childrenOf(home_.grid);
  if (tileIndex_ >= static_cast<int>(tiles.size())) return;  // not made yet
  const std::uintptr_t content = childNamed(tiles[tileIndex_], phone::kTileContentName);
  if (!content) return;
  if (alive(icon_)) {
    if (parentOf(icon_.at) == content) return;
    fns_.setVisible(ptr(icon_.at), 0);  // that one shows another app now
  }
  icon_ = childNamed(content, kIconName) ? Shape{}
                                         : addShape(content, kIconName, app_drawing::kIconSize,
                                                    app_drawing::kIconSize, kLast);
  if (!icon_.at) {
    iconFailed_ = true;
    return say("no icon of our own: the tile keeps the grey one");
  }
  fns_.setDrawing(icon_.at, app_drawing::drawIcon());
  fns_.setVisible(ptr(icon_.at), 1);
  fns_.markDirty(ptr(icon_.at), widget::kDirtyShape);
  fns_.invalidateLayout(ptr(icon_.at));
}

// The game has no words for our app, so they are put under the tiles here.
void PhoneScreen::name() {
  constexpr int kSettled = 10;  // frames in which the game has shown the next app's name
  const std::uintptr_t pill = childNamed(home_.dock, phone::kNamePill);
  const std::uintptr_t text = pill ? childNamed(pill, phone::kNameText) : 0;
  if (!text) return;
  if (!oursFocused_) {
    if (nameForced_ && ++sinceFocus_ >= kSettled) {
      nameForced_ = false;
      if (shows(text, kAppName)) fns_.setVisible(ptr(pill), 0);
    }
    return;
  }
  if (!shows(text, kAppName)) {
    fns_.setText(ptr(text), kAppName);
    fns_.invalidateLayout(ptr(text));
  }
  if (visible(pill) != 1) {
    nameForced_ = true;
    fns_.setVisible(ptr(pill), 1);
    fns_.invalidateLayout(ptr(pill));
  }
}

bool PhoneScreen::onScreen() const {
  std::uint8_t shown = 0;
  return usable() && homeWhole() && readAt(home_.panel + widget::kShown, shown) && shown == 1;
}

bool PhoneScreen::open() {
  if (open_) return true;
  if (!onScreen()) return false;
  open_ = true;
  view_.reset();
  hidden_.clear();
  hideHome();
  return true;
}

// Also what the game shows again meanwhile.
void PhoneScreen::hideHome() {
  for (const std::uintptr_t part : childrenOf(home_.dock)) {
    if (hasName(part, phone::kStatusBarName) || visible(part) != 1) continue;
    fns_.setVisible(ptr(part), 0);
    if (std::ranges::find(hidden_, part) == hidden_.end()) hidden_.push_back(part);
  }
}

void PhoneScreen::draw(const app_drawing::View& view) {
  if (!open_ || !usable() || !homeWhole()) return;
  hideHome();
  if (view_ == view) return;
  const bool first = !view_;
  view_ = view;
  for (int i = 0; i < app_drawing::kPieces; ++i) {
    const auto piece = static_cast<app_drawing::Piece>(i);
    const bool wanted = piece != app_drawing::Piece::dialog || view.warning;
    const std::uintptr_t at = shapes_[i].at;
    if (!wanted) {
      fns_.setVisible(ptr(at), 0);
      continue;
    }
    Drawing now = app_drawing::draw(piece, view);
    const bool appears = visible(at) != 1;
    if (!first && !appears && now == drawn_[i]) continue;
    drawn_[i] = now;
    fns_.setDrawing(at, std::move(now));
    fns_.setVisible(ptr(at), 1);
    fns_.markDirty(ptr(at), widget::kDirtyShape);
    if (appears) fns_.invalidateLayout(ptr(at));
  }
}

void PhoneScreen::close() {
  if (!open_) return;
  open_ = false;
  if (!usable()) return hidden_.clear();
  for (const Shape& s : shapes_) fns_.setVisible(ptr(s.at), 0);
  const auto parts = homeWhole() ? childrenOf(home_.dock) : std::vector<std::uintptr_t>{};
  for (const std::uintptr_t part : hidden_) {
    if (std::ranges::find(parts, part) == parts.end()) continue;
    fns_.setVisible(ptr(part), 1);
    fns_.invalidateLayout(ptr(part));
  }
  hidden_.clear();
}
