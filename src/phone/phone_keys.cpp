#include "phone/phone_keys.h"

#include <windows.h>
#include <xinput.h>

#include <array>
#include <utility>

#include "phone/dualsense.h"

namespace {

constexpr std::pair<int, Button> kKeys[]{
    {VK_UP, Button::up},         {VK_DOWN, Button::down},      {VK_LEFT, Button::left},
    {VK_RIGHT, Button::right},   {VK_SPACE, Button::select},   {VK_RETURN, Button::select},
    {VK_LBUTTON, Button::select}, {VK_ESCAPE, Button::back},   {VK_BACK, Button::back},
    {VK_LCONTROL, Button::back}, {VK_RBUTTON, Button::back}};
constexpr std::pair<int, Button> kPad[]{
    {XINPUT_GAMEPAD_DPAD_UP, Button::up},     {XINPUT_GAMEPAD_DPAD_DOWN, Button::down},
    {XINPUT_GAMEPAD_DPAD_LEFT, Button::left}, {XINPUT_GAMEPAD_DPAD_RIGHT, Button::right},
    {XINPUT_GAMEPAD_A, Button::select},       {XINPUT_GAMEPAD_B, Button::back}};

std::uint32_t xboxControllers(std::uint64_t nowMs) {
  using GetState = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
  static const auto getState = [] {
    const HMODULE x = LoadLibraryExW(L"xinput1_4.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    return x ? reinterpret_cast<GetState>(GetProcAddress(x, "XInputGetState")) : nullptr;
  }();
  // Asking for one that is not there is slow, so only now and then.
  constexpr std::uint64_t kLookAgainMs = 3000;
  static std::array<bool, 4> there{};
  static std::uint64_t lookAt = 0;
  if (!getState) return 0;
  const bool look = nowMs >= lookAt;
  if (look) lookAt = nowMs + kLookAgainMs;
  std::uint32_t down = 0;
  for (DWORD i = 0; i < there.size(); ++i) {
    if (!there[i] && !look) continue;
    XINPUT_STATE st{};
    there[i] = getState(i, &st) == ERROR_SUCCESS;
    if (!there[i]) continue;
    for (const auto& [button, b] : kPad)
      if (st.Gamepad.wButtons & button) down |= bit(b);
  }
  return down;
}

// Never destroyed: at the game's exit there is nobody left to end a read.
DualSenses& dualSenses() {
  static DualSenses& all = *new DualSenses;
  return all;
}

}  // namespace

std::uint32_t phoneButtonsDown(std::uint64_t nowMs) {
  DWORD process = 0;
  GetWindowThreadProcessId(GetForegroundWindow(), &process);
  if (process != GetCurrentProcessId()) return 0;
  std::uint32_t down = xboxControllers(nowMs) | dualSenses().down(nowMs);
  for (const auto& [key, b] : kKeys)
    if (GetAsyncKeyState(key) < 0) down |= bit(b);
  return down;
}

void phoneButtonsRest() { dualSenses().close(); }

std::vector<Button> PhoneKeys::pressed(std::uint32_t down) {
  const std::uint32_t fresh = down & ~held_;
  held_ = down;
  std::vector<Button> out;
  for (const Button b : {Button::up, Button::down, Button::left, Button::right, Button::select,
                         Button::back})
    if (fresh & bit(b)) out.push_back(b);
  return out;
}

bool PhoneKeys::quiet(std::uint32_t down, std::uint64_t nowMs) {
  constexpr std::uint64_t kMomentMs = 100;
  if (down) {
    quietSince_ = 0;
    return false;
  }
  if (!quietSince_) quietSince_ = nowMs;
  return nowMs - quietSince_ >= kMomentMs;
}
