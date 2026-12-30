#pragma once
#include <windows.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

// The buttons a report from a DualSense says are down, as button bits. `report` is as long as the
// controller's reports are: 64 bytes by USB, 78 by Bluetooth. Nothing if it is not of a known kind.
std::optional<std::uint32_t> dualSenseButtons(std::span<const std::uint8_t> report);

// One controller, read without ever waiting for it.
class DualSensePad {
 public:
  // Takes `file` over; it must be open for overlapped reading.
  DualSensePad(HANDLE file, std::size_t reportSize, std::uint64_t nowMs);
  ~DualSensePad();
  DualSensePad(const DualSensePad&) = delete;
  DualSensePad& operator=(const DualSensePad&) = delete;

  // Takes in what it sent since the last time. False if it is gone.
  bool read(std::uint64_t nowMs);
  std::uint32_t down() const { return down_; }

 private:
  void take(std::uint64_t nowMs);

  HANDLE file_;
  OVERLAPPED io_{};
  bool pending_ = false;
  std::vector<std::uint8_t> report_;
  std::uint64_t openedAt_;
  std::uint32_t down_ = 0;
  std::uint32_t before_ = 0;  // already down when we came, so meant for something else
  bool known_ = false, oddLogged_ = false;
};

// Every DualSense that Windows knows as itself. (One that is made to look like an Xbox controller
// comes in through XInput as well; the same button twice is still one press.)
// They are only read, next to the game: nothing is sent to them.
class DualSenses {
 public:
  std::uint32_t down(std::uint64_t nowMs);
  // Lets go of them until they are asked for again.
  void close();

 private:
  void look(std::uint64_t nowMs);
  void sayOnce(const std::string& s);

  std::vector<std::unique_ptr<DualSensePad>> pads_;
  std::uint64_t lookAt_ = 0;
  std::string said_;
};
