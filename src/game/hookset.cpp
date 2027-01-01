#include "game/hookset.h"

#ifdef _WIN32

#include <MinHook.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

#include "game/vodka_owned.h"
#include "plugin/log.h"

namespace {

// Logs and returns false for any non-OK MinHook status.
bool mhOk(MH_STATUS st, const char* what) {
  if (st == MH_OK) return true;
  logLine(std::string(what) + " failed: " + MH_StatusToString(st));
  return false;
}

}  // namespace

bool HookSet::install(std::uintptr_t base, std::size_t imageSize,
                      std::span<const HookSpec> specs) {
  if (initialised_ || specs.empty()) return false;

  // Phase 1: pure checks, nothing is touched.
  for (const HookSpec& s : specs) {
    if (std::ranges::find(kVodkaOwnedRvas, s.rva) != kVodkaOwnedRvas.end()) {
      logLine("hook refused: VODKA-owned rva " + std::to_string(s.rva));
      return false;
    }
    if (s.prologue.empty() || !s.detour) {
      logLine("hook refused: empty prologue or null detour at rva " + std::to_string(s.rva));
      return false;
    }
    if (static_cast<std::uint64_t>(s.rva) + s.prologue.size() > imageSize) {
      logLine("hook refused: rva out of image range " + std::to_string(s.rva));
      return false;
    }
    if (std::memcmp(reinterpret_cast<const void*>(base + s.rva), s.prologue.data(),
                    s.prologue.size()) != 0) {
      logLine("hook refused: prologue mismatch at rva " + std::to_string(s.rva));
      return false;
    }
  }

  // Phase 2: create everything, then enable everything; roll back on failure.
  const MH_STATUS st = MH_Initialize();
  if (st != MH_ERROR_ALREADY_INITIALIZED && !mhOk(st, "MH_Initialize")) return false;
  ownsMinHook_ = st == MH_OK;
  initialised_ = true;
  auto rollback = [this](const char* why) {
    logLine(std::string("hook install failed (") + why + "), rolling back");
    if (!removeAll()) logLine("rollback incomplete: the image may be left patched");
    return false;
  };
  for (const HookSpec& s : specs) {
    void* target = reinterpret_cast<void*>(base + s.rva);
    if (!mhOk(MH_CreateHook(target, s.detour, s.original), "MH_CreateHook"))
      return rollback(("create at rva " + std::to_string(s.rva)).c_str());
    targets_.push_back(target);
  }
  // Queued, so that the game is stopped only once for all of them.
  for (void* t : targets_)
    if (!mhOk(MH_QueueEnableHook(t), "MH_QueueEnableHook")) return rollback("enable");
  if (!mhOk(MH_ApplyQueued(), "MH_ApplyQueued")) return rollback("enable");
  return true;
}

std::size_t HookSet::installApis(std::span<const ApiHookSpec> specs, std::span<bool> ok) {
  std::size_t worked = 0;
  for (std::size_t i = 0; i < specs.size(); ++i) {
    const ApiHookSpec& a = specs[i];
    if (i < ok.size()) ok[i] = false;
    if (!initialised_ || !a.detour || !a.original) continue;
    void* target = nullptr;
    MH_STATUS st = MH_CreateHookApiEx(a.module, a.function, a.detour, a.original, &target);
    if (st == MH_OK) {
      st = MH_EnableHook(target);
      if (st == MH_OK) targets_.push_back(target);
      else MH_RemoveHook(target);
    }
    if (st == MH_OK) {
      ++worked;
      if (i < ok.size()) ok[i] = true;
    } else {
      *a.original = nullptr;
      char buf[160];
      std::snprintf(buf, sizeof buf, "api hook %ls!%s failed: %s", a.module, a.function,
                    MH_StatusToString(st));
      logLine(buf);
    }
  }
  return worked;
}

bool HookSet::removeAll() {
  if (!initialised_) return true;
  bool ok = true;
  for (void* t : targets_) ok = mhOk(MH_RemoveHook(t), "MH_RemoveHook") && ok;
  targets_.clear();
  if (ownsMinHook_) ok = mhOk(MH_Uninitialize(), "MH_Uninitialize") && ok;
  initialised_ = false;
  return ok;
}

#else

#include <algorithm>
#include <cstddef>
#include <string>

#include "linux/host.h"
#include "plugin/log.h"

namespace {

const char* hookStatus(std::uint32_t status) {
  switch (status) {
    case PENGVIN_HOOK_BYTES_DIFFER: return "expected bytes differ";
    case PENGVIN_HOOK_UNSUPPORTED: return "prologue is not relocatable";
    case PENGVIN_HOOK_NO_MEMORY: return "no nearby trampoline memory";
    case PENGVIN_HOOK_BUSY: return "could not patch title code";
    case PENGVIN_HOOK_TAKEN: return "another hook owns the function";
    case PENGVIN_HOOK_NOT_FOUND: return "hook handle not found";
    case PENGVIN_HOOK_INVALID: return "invalid hook request";
    default: return "unknown hook error";
  }
}

}  // namespace

bool HookSet::install(std::uintptr_t base, std::size_t imageSize,
                      std::span<const HookSpec> specs) {
  const HostUse host;
  if (!host || initialised_ || specs.empty() ||
      host->size < offsetof(pengvin_host_api_t, detours) + sizeof(host->detours) ||
      !host->detours.install || !host->detours.remove) {
    logLine("hook refused: PengVIn chained-detour API is unavailable");
    return false;
  }
  initialised_ = true;
  for (const HookSpec& spec : specs) {
    if (!spec.detour || spec.rva >= imageSize || imageSize - spec.rva < 5) {
      logLine("hook refused at rva " + std::to_string(spec.rva) + ": invalid target");
      removeAll();
      return false;
    }
    pengvin_detour_desc_t desc{};
    desc.size = sizeof(desc);
    desc.target = base + spec.rva;
    // The caller verifies the game's signature first. Let PengVIn decode a complete, relocatable
    // instruction sequence instead of treating the 16-byte version signature as a prologue.
    desc.expected = nullptr;
    desc.expected_len = 0;
    desc.detour = reinterpret_cast<std::uintptr_t>(spec.detour);
    desc.out_original = reinterpret_cast<std::uintptr_t*>(spec.original);
    std::uint64_t handle = 0;
    const std::uint32_t status = host->detours.install(host->detours.ctx, &desc, &handle);
    if (status != PENGVIN_HOOK_OK) {
      logLine("hook refused at rva " + std::to_string(spec.rva) + ": " + hookStatus(status));
      removeAll();
      return false;
    }
    handles_.push_back(handle);
  }
  return true;
}

std::size_t HookSet::installApis(std::span<const ApiHookSpec>, std::span<bool> ok) {
  std::fill(ok.begin(), ok.end(), false);
  return 0;
}

bool HookSet::removeAll() {
  if (handles_.empty()) {
    initialised_ = false;
    return true;
  }
  const HostUse host;
  if (!host || !host->detours.remove) return false;
  bool ok = true;
  for (auto it = handles_.rbegin(); it != handles_.rend(); ++it)
    ok = host->detours.remove(host->detours.ctx, *it) == PENGVIN_HOOK_OK && ok;
  handles_.clear();
  initialised_ = false;
  return ok;
}

#endif
