#include "phone/dualsense.h"

#include <gtest/gtest.h>

#include <array>

#include "phone/phone_app.h"

namespace {

constexpr std::uint32_t U = bit(Button::up), D = bit(Button::down), L = bit(Button::left),
                        R = bit(Button::right), OK = bit(Button::select), BACK = bit(Button::back);
constexpr std::uint8_t kNone = 0x08, kCross = 0x28, kCircle = 0x48;

std::vector<std::uint8_t> report(std::uint8_t id, std::size_t size, std::size_t at,
                                 std::uint8_t buttons) {
  std::vector<std::uint8_t> r(size, 0xFF);  // whatever else is in it must not matter
  r[0] = id;
  r[at] = buttons;
  return r;
}
auto usb(std::uint8_t buttons) { return report(0x01, 64, 8, buttons); }

// A pipe stands in for the controller.
struct Pipe {
  HANDLE in = INVALID_HANDLE_VALUE, out = INVALID_HANDLE_VALUE;
  Pipe() {
    const std::wstring name = L"\\\\.\\pipe\\sp-dualsense-" +
                              std::to_wstring(GetCurrentProcessId()) + L"-" +
                              std::to_wstring(GetTickCount64());
    out = CreateNamedPipeW(name.c_str(), PIPE_ACCESS_OUTBOUND | FILE_FLAG_FIRST_PIPE_INSTANCE,
                           PIPE_TYPE_BYTE, 1, 65536, 0, 0, nullptr);
    in = CreateFileW(name.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED,
                     nullptr);
  }
  ~Pipe() { unplug(); }
  void unplug() {
    if (out != INVALID_HANDLE_VALUE) CloseHandle(std::exchange(out, INVALID_HANDLE_VALUE));
  }
  void send(std::uint8_t buttons) {
    const auto r = usb(buttons);
    DWORD n = 0;
    ASSERT_TRUE(WriteFile(out, r.data(), static_cast<DWORD>(r.size()), &n, nullptr));
    ASSERT_EQ(n, r.size());
  }
};

}  // namespace

TEST(DualSense, ReadsAllThreeKindsOfReport) {
  EXPECT_EQ(dualSenseButtons(usb(kCross)), OK);
  EXPECT_EQ(dualSenseButtons(report(0x01, 78, 5, kCross)), OK);
  EXPECT_EQ(dualSenseButtons(report(0x31, 78, 9, kCross)), OK);
}

TEST(DualSense, KnowsTheDirectionsCrossAndCircle) {
  constexpr std::array kDirections{U, U | R, R, R | D, D, D | L, L, L | U, 0u};
  for (std::uint8_t i = 0; i < kDirections.size(); ++i)
    EXPECT_EQ(dualSenseButtons(usb(i)), kDirections[i]) << int{i};
  EXPECT_EQ(dualSenseButtons(usb(kCircle)), BACK);
  EXPECT_EQ(dualSenseButtons(usb(0x98)), 0u);  // square and triangle do nothing
}

TEST(DualSense, RefusesOtherReports) {
  EXPECT_FALSE(dualSenseButtons({}));
  EXPECT_FALSE(dualSenseButtons(report(0x02, 64, 8, kCross)));
  EXPECT_FALSE(dualSenseButtons(report(0x31, 64, 9, kCross)));
  EXPECT_FALSE(dualSenseButtons(report(0x01, 10, 5, kCross)));
}

TEST(DualSense, ThePressThatOpenedTheAppDoesNotCount) {
  Pipe p;
  DualSensePad pad(p.in, 64, 1000);
  EXPECT_TRUE(pad.read(1000));  // nothing sent yet, and no waiting for it
  EXPECT_EQ(pad.down(), 0u);
  p.send(kCross);
  EXPECT_TRUE(pad.read(1010));
  EXPECT_EQ(pad.down(), 0u);
  p.send(kCross & 0xF0);  // up as well, with Cross still down
  EXPECT_TRUE(pad.read(1020));
  EXPECT_EQ(pad.down(), U);
  p.send(kNone);
  p.send(kCross);
  EXPECT_TRUE(pad.read(1030));
  EXPECT_EQ(pad.down(), OK);
}

TEST(DualSense, AFirstReportMuchLaterIsANewPress) {
  Pipe p;
  DualSensePad pad(p.in, 64, 1000);
  EXPECT_TRUE(pad.read(1000));
  p.send(kCross);
  EXPECT_TRUE(pad.read(3000));
  EXPECT_EQ(pad.down(), OK);
}

TEST(DualSense, CatchesUpAndNoticesWhenItIsGone) {
  Pipe p;
  DualSensePad pad(p.in, 64, 1000);
  p.send(kNone);
  for (int i = 0; i < 32; ++i) p.send(kCross);
  p.send(kCircle);
  EXPECT_TRUE(pad.read(1010));
  EXPECT_EQ(pad.down(), BACK);  // the newest, not one from the queue
  p.unplug();
  EXPECT_FALSE(pad.read(1020));
}

TEST(DualSense, LooksForControllersAndLetsGo) {
  DualSenses all;  // with or without one connected
  for (std::uint64_t now = 1000; now < 8000; now += 1000) all.down(now);
  all.close();
  EXPECT_EQ(all.down(9000), 0u);
}
