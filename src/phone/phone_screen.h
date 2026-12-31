#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "game/abi.h"
#include "phone/app_drawing.h"

// The game's functions the phone screen needs, and drawn_shape.h. Plain pointers so tests can
// stand in for them.
struct ScreenFns {
  void* (GAME_ABI *newShape)();
  std::uint8_t (GAME_ABI *insertChild)(void* panel, void* child, std::uint32_t index);
  void (GAME_ABI *markDirty)(void* widget, std::uint32_t flags);
  void (GAME_ABI *setVisible)(void* widget, std::uint8_t visible);
  void (GAME_ABI *setText)(void* widget, const char* text);
  void (GAME_ABI *invalidateLayout)(void* widget);
  void* (GAME_ABI *heapEnter)(void* saved, std::uint32_t heap);
  void (GAME_ABI *heapLeave)(std::uintptr_t saved);
  void* (GAME_ABI *heapAlloc)(std::uint64_t align, std::uint64_t size);
  std::uint64_t (*adopt)(std::uintptr_t shape);
  void (*setDrawing)(std::uintptr_t shape, Drawing drawing);
  bool (*alive)(std::uintptr_t shape, std::uint64_t id);
};

// The app on the phone's screen, made of shape widgets that belong to the game once added: the
// pages of the app over the home screen, and the icon on our tile. While the app is open the home
// screen's own parts are hidden, except the status bar. Call it from the UI's own update only.
class PhoneScreen {
 public:
  using LogFn = std::function<void(const std::string&)>;
  PhoneScreen(const ScreenFns& fns, LogFn log) : fns_(fns), log_(std::move(log)) {}

  // A tile of the home screen took the focus.
  void focus(std::uintptr_t tile, bool ours);
  // Where our tile is among them; -1 not known.
  void setTileIndex(int index);
  // Once per frame: the icon on our tile and the name under the tiles.
  void tick();

  bool open();
  void draw(const app_drawing::View& view);
  void close();
  bool isOpen() const { return open_; }
  // False once the phone is gone or put away.
  bool onScreen() const;

 private:
  struct Shape {
    std::uintptr_t at = 0;
    std::uint64_t id = 0;
  };
  struct Home {
    std::uintptr_t panel = 0;  // everything on the home screen; ours goes in here
    std::uintptr_t dock = 0;   // its parts, one of them the status bar
    std::uintptr_t grid = 0;   // the tiles
  };
  static std::optional<Home> homeOf(std::uintptr_t tile);
  bool alive(const Shape& s) const { return s.at && fns_.alive(s.at, s.id); }
  bool usable() const { return alive(shapes_[0]); }  // and so is home_.panel
  bool homeWhole() const;  // the game has not replaced a part of the home screen
  Shape addShape(std::uintptr_t parent, std::uint32_t name, float w, float h, std::uint32_t index);
  bool attach(const Home& home);
  void placeIcon();
  void name();
  void hideHome();
  void say(const std::string& s) const { if (log_) log_(s); }

  ScreenFns fns_;
  LogFn log_;
  Home home_;
  std::array<Shape, app_drawing::kPieces> shapes_{};
  std::array<Drawing, app_drawing::kPieces> drawn_{};
  std::optional<app_drawing::View> view_;
  std::vector<std::uintptr_t> hidden_;  // of the home screen, to be shown again
  Shape icon_;
  int tileIndex_ = -1;
  bool oursFocused_ = false;
  bool nameForced_ = false;
  int sinceFocus_ = 0;  // frames since another tile took it
  bool open_ = false, failed_ = false, iconFailed_ = false;
};
