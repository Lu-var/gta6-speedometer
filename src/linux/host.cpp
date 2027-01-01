#include "linux/host.h"

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstring>
#include <iterator>
#include <string>
#include <thread>

#include "game/hookset.h"
#include "game/safe_mem.h"
#include "plugin/log.h"

namespace {

std::atomic<const pengvin_host_api_t*> gHost{nullptr};
std::atomic<int> gUsers{0};

struct Copy {
  void* dst;
  const void* src;
  std::size_t n;
};

struct Key {
  std::uint8_t vk;
  std::uint32_t button;
};

constexpr Key kKeys[]{{0x26, 1u << 0}, {0x28, 1u << 1}, {0x25, 1u << 2}, {0x27, 1u << 3},
                      {0x20, 1u << 4}, {0x0D, 1u << 4}, {0x1B, 1u << 5}, {0x08, 1u << 5},
                      {0xA2, 1u << 5}, {0xA3, 1u << 5}};

}  // namespace

HostUse::HostUse() {
  gUsers.fetch_add(1, std::memory_order_acq_rel);
  host_ = gHost.load(std::memory_order_acquire);
}

HostUse::~HostUse() { gUsers.fetch_sub(1, std::memory_order_acq_rel); }

void hostOpen(const pengvin_host_api_t* host) { gHost.store(host, std::memory_order_release); }

void hostClose() {
  gHost.store(nullptr, std::memory_order_release);
  for (int i = 0; i < 500 && gUsers.load(std::memory_order_acquire) != 0; ++i)
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
}

std::uint64_t hostNowMs() {
  using namespace std::chrono;
  return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

bool runGuarded(void (*fn)(std::uintptr_t), std::uintptr_t arg) {
  const HostUse host;
  if (!host || !host->memory_ext.run_guarded || !fn) return false;
  std::uint32_t signal = 0;
  std::uintptr_t at = 0;
  return host->memory_ext.run_guarded(host->memory_ext.ctx, fn, arg, &signal, &at);
}

bool safeCopy(void* dst, const void* src, std::size_t n) {
  const Copy c{dst, src, n};
  return runGuarded(
      [](std::uintptr_t arg) {
        const Copy& copy = *reinterpret_cast<const Copy*>(arg);
        std::memcpy(copy.dst, copy.src, copy.n);
      },
      reinterpret_cast<std::uintptr_t>(&c));
}

std::uint32_t hostPhoneButtonsDown() {
  const HostUse host;
  if (!host || !host->input.window_focused || !host->input.window_focused()) return 0;
  std::uint32_t down = 0;
  if (host->input.is_key_down) {
    for (const Key& key : kKeys)
      if (host->input.is_key_down(key.vk)) down |= key.button;
  }
  // The mouse is not among the keys.
  constexpr std::size_t kHasMouse =
      offsetof(pengvin_host_api_t, input_more) + sizeof(pengvin_input_more_api_t);
  if (host->size >= kHasMouse && host->input_more.mouse_buttons) {
    const std::uint32_t mouse = host->input_more.mouse_buttons(host->input_more.ctx);
    if (mouse & PENGVIN_MOUSE_LEFT) down |= 1u << 4;
    if (mouse & PENGVIN_MOUSE_RIGHT) down |= 1u << 5;
  }
  if (host->input.pad_state) {
    constexpr std::uint32_t kPadButtons[]{PENGVIN_PAD_DPAD_UP, PENGVIN_PAD_DPAD_DOWN,
                                          PENGVIN_PAD_DPAD_LEFT, PENGVIN_PAD_DPAD_RIGHT,
                                          PENGVIN_PAD_A, PENGVIN_PAD_B};
    constexpr std::uint32_t kPhoneButtons[]{1u << 0, 1u << 1, 1u << 2,
                                            1u << 3, 1u << 4, 1u << 5};
    for (std::uint32_t slot = 0; slot < 4; ++slot) {
      pengvin_pad_t pad{};
      if (!host->input.pad_state(slot, &pad)) continue;
      for (std::size_t i = 0; i < std::size(kPadButtons); ++i)
        if (pad.buttons & kPadButtons[i]) down |= kPhoneButtons[i];
    }
  }
  return down;
}

void logLine(std::string_view line) {
  const HostUse host;
  if (!host || !host->log) return;
  host->log(host->ctx, PENGVIN_LOG_INFO,
            {reinterpret_cast<const std::uint8_t*>(line.data()), line.size()});
}
