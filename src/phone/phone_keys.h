#pragma once
#include <cstdint>
#include <vector>

#include "phone/phone_app.h"

// The buttons that are down now, as bits (1 << Button): keyboard, mouse, Xbox controllers
// and DualSense, the ones the phone itself listens to. None while another window is in front.
// Never call these two at the same time.
std::uint32_t phoneButtonsDown(std::uint64_t nowMs);
// Nobody needs the buttons for now.
void phoneButtonsRest();

// Turns that into presses.
class PhoneKeys {
 public:
  // What is down at this moment was meant for something else.
  void begin(std::uint32_t down) { held_ = down; }
  std::vector<Button> pressed(std::uint32_t down);
  // Nothing has been down for a moment.
  bool quiet(std::uint32_t down, std::uint64_t nowMs);

 private:
  std::uint32_t held_ = 0;
  std::uint64_t quietSince_ = 0;
};
