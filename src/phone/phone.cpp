#include "phone/phone.h"

#ifdef _WIN32
#include <windows.h>
#else
#include "linux/host.h"
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>

#include "game/abi.h"
#include "game/drawn_shape.h"
#include "game/hookset.h"
#include "game/safe_mem.h"
#include "phone/app_list.h"
#include "phone/phone_addresses.h"
#include "phone/phone_keys.h"
#include "phone/phone_screen.h"
#include "plugin/log.h"

namespace {

constexpr std::uint32_t kApp = 0x53504D41;  // our app id; no app of the game has it

using NativeFn = void (GAME_ABI *)(phone::NativeCall*);
using NewObjectFn = void (GAME_ABI *)(std::uintptr_t* out, std::uint64_t type);
using CollectFn = void (GAME_ABI *)(void* heap, int, char);
using ReportFocusFn = void (GAME_ABI *)(void* behaviour, std::uint32_t event, char always);
using SendEventFn = std::uint64_t (GAME_ABI *)(void* queue, std::uint32_t channel, phone::UiEvent* event);
using UiUpdateFn = void (GAME_ABI *)(void* manager);

std::uintptr_t gBase = 0;
PhoneHost gHost{};
HookSet gHooks;
std::mutex gHookMutex;
std::atomic<bool> gStopping{false};
NativeFn gFieldChanged = nullptr;
NativeFn gAppended = nullptr;
NativeFn gPeekEvent = nullptr;
CollectFn gCollect = nullptr;
ReportFocusFn gReportFocus = nullptr;
SendEventFn gSendEvent = nullptr;
UiUpdateFn gUiUpdate = nullptr;
std::atomic<std::uint64_t> gCollections{0};
std::atomic<bool> gHeapFault{false};

// Between the two sides: the UI wants the home screen's buttons off, and the script has filled
// the home screen, with our tile at this place.
std::atomic<bool> gHold{false};
std::atomic<bool> gFilled{false};
std::atomic<int> gTileIndex{-1};

std::uint64_t nowMs() {
#ifdef _WIN32
  return GetTickCount64();
#else
  return hostNowMs();
#endif
}

void say(const char* format, auto... args) {
  char b[256];
  std::snprintf(b, sizeof b, format, args...);
  logLine(b);
}

// ---- The script's side: the tile, and the home screen's buttons ----

#ifndef _WIN32
struct NewObjectCall {
  std::uintptr_t fn;
  std::uintptr_t* out;
  std::uint64_t type;
};

void callNewObject(std::uintptr_t arg) {
  const auto& call = *reinterpret_cast<const NewObjectCall*>(arg);
  reinterpret_cast<NewObjectFn>(call.fn)(call.out, call.type);
}
#endif

std::uintptr_t newObject(std::uint64_t type) {
  std::uintptr_t out = 0;
#ifdef _WIN32
  __try {
    reinterpret_cast<NewObjectFn>(gBase + phone_rva::kNewObject.rva)(&out, type);
  } __except (EXCEPTION_EXECUTE_HANDLER) {
    gHeapFault = true;  // whatever it left half done, we stay away from now on
    return 0;
  }
#else
  const NewObjectCall call{gBase + phone_rva::kNewObject.rva, &out, type};
  if (!runGuarded(&callNewObject, reinterpret_cast<std::uintptr_t>(&call))) {
    gHeapFault = true;
    return 0;
  }
#endif
  return out;
}

struct ScriptSide {
  std::mutex mutex;  // several script threads may come by at once
  ScriptHeap heap;
  std::uint32_t homeAppends = 0;
  std::uintptr_t home = 0;  // only when it is an old object, which stays where it is
  std::uint32_t listOffset = 0;
  const char* problem = nullptr;  // the last one logged
  bool held = false, added = false;
} gScript;

// `native` is one of the two that tell the UI about a field.
void tellUi(NativeFn native, std::uintptr_t field) {
  std::uint64_t arg = field;
  std::array<std::uint64_t, 4> result{};
  phone::NativeCall call{&arg, result.data(), 1, 4};
  native(&call);
}

void rememberHome(std::uintptr_t field) {
  ScriptSide& s = gScript;
  const auto home = homeOfListField(field);
  s.home = home && !isYoung(s.heap, *home) ? *home : 0;
  s.listOffset = home ? static_cast<std::uint32_t>(field - *home) : 0;
}

// Only if the home object is still what it was.
bool setInputs(std::uint8_t from, std::uint8_t to) {
  const ScriptSide& s = gScript;
  const std::uintptr_t at = s.home + phone::kHomeInputs;
  std::uint8_t now = 0xFF;
  if (!s.home || homeOfListField(s.home + s.listOffset) != s.home || !readAt(at, now) ||
      now != from || !writeAt(at, to))
    return false;
  tellUi(gFieldChanged, at);
  return true;
}

// Select and back do nothing on the home screen while the app has them.
void followHold() {
  ScriptSide& s = gScript;
  if (const bool wanted = gHold; wanted != s.held) {
    if (wanted)
      s.held = setInputs(1, 0);
    else
      setInputs(0, 1), s.held = false;
  }
}

// The list in `field` may just have been completed; `native` tells the UI in the way the script did.
void tryToAdd(std::uintptr_t field, NativeFn native) {
  ScriptSide& s = gScript;
  std::uintptr_t list = 0;
  if (gHeapFault || !readAt(field, list)) return;
  const auto apps = readAppList(list, kApp);
  if (!apps || apps->hasOurs || apps->lastApp != phone::kSettingsApp) return;
  // A home screen filled anew: whatever was open on the last one is over.
  gHold = false;
  followHold();
  if (const char* problem = addTile(s.heap, field, kApp, phone::kDefaultIcon)) {
    if (problem != s.problem) say("tile not added: %s", problem);
    s.problem = problem;
    return;
  }
  rememberHome(field);
  tellUi(native, field);
  gTileIndex = static_cast<int>(apps->count);
  gFilled = true;
  if (!s.added) say("app added to the phone as number %u", apps->count + 1);
  s.added = true;
}

std::uint64_t firstArg(const phone::NativeCall* call) {
  std::uint64_t arg = 0;
  if (call && call->argCount >= 1) readAt(reinterpret_cast<std::uintptr_t>(call->args), arg);
  return arg;
}

GAME_ABI void onAppended(phone::NativeCall* call) {
  const std::uint64_t field = firstArg(call);
  const std::uint64_t before = gCollections;
  gAppended(call);
  if (!field || !homeOfListField(field)) return;
  std::unique_lock lock(gScript.mutex, std::try_to_lock);
  // This call must not be missed; yet it may come from within our own.
  for (int i = 0; !lock && i < 200; ++i) {
    std::this_thread::yield();
    (void)lock.try_lock();
  }
  if (!lock || gCollections != before) return;
  ++gScript.homeAppends;
  tryToAdd(field, gAppended);
}

GAME_ABI void onFieldChanged(phone::NativeCall* call) {
  const std::uint64_t field = firstArg(call);
  const std::uint64_t before = gCollections;
  gFieldChanged(call);
  if (!field) return;
  const std::unique_lock lock(gScript.mutex, std::try_to_lock);
  if (!lock) return;
  // Only if the script does not report what it appends: that says exactly where the list is.
  if (gScript.homeAppends || gCollections != before) return;
  if (const auto found = findAppListField(gScript.heap, field, kApp)) tryToAdd(*found, gFieldChanged);
}

GAME_ABI void onPeekEvent(phone::NativeCall* call) {
  const auto channel = static_cast<std::uint32_t>(firstArg(call));
  gPeekEvent(call);
  if (channel != phone::kChannel) return;
  const std::unique_lock lock(gScript.mutex, std::try_to_lock);
  if (lock) followHold();
}

GAME_ABI void onCollect(void* heap, int a, char b) {
  gCollections.fetch_add(1);
  gCollect(heap, a, b);
}

// ---- The UI's side: the app ----

// The UI reports from changing threads and in the middle of its work, so what it reports is only
// noted, and widgets are touched in its next update.
struct UiNotes {
  std::mutex mutex;
  std::uint32_t focused = 0;
  std::uintptr_t tile = 0;
  bool moved = false, opened = false;
} gNotes;

struct UiSide {
  PhoneScreen screen;
  PhoneApp app;
  PhoneKeys keys;
  float sign = 0;  // the slide of the preview's sign, 0..1
  std::uint64_t lastMs = 0;
};
std::optional<UiSide> gUi;

GAME_ABI void onReportFocus(void* behaviour, std::uint32_t event, char always) {
  gReportFocus(behaviour, event, always);
  const auto b = reinterpret_cast<std::uintptr_t>(behaviour);
  std::uint32_t channel = 0, item = 0;
  std::uintptr_t owner = 0, tile = 0;
  if (event != phone::kItemFocused || !readAt(b + phone::kBehaviourChannel, channel) ||
      channel != phone::kChannel || !readAt(b + phone::kBehaviourItem, item) ||
      !readAt(b + phone::kBehaviourOwner, owner) || !readAt(owner + phone::kOwnerWidget, tile))
    return;
  const std::lock_guard lock(gNotes.mutex);
  gNotes.focused = item;
  gNotes.tile = tile;
  gNotes.moved = true;
}

GAME_ABI std::uint64_t onSendEvent(void* queue, std::uint32_t channel, phone::UiEvent* event) {
  phone::UiEvent e{};
  if (channel == phone::kChannel) readAt(reinterpret_cast<std::uintptr_t>(event), e);
  const std::uint64_t result = gSendEvent(queue, channel, event);
  if (e.event == phone::kItemSelected && e.item == phone::kLaunchFocusedApp) {
    const std::lock_guard lock(gNotes.mutex);
    if (gNotes.focused == kApp) gNotes.opened = true;
  }
  return result;
}

float signTarget(const PhoneApp& app) {
  return app.limitUsable() && app.settings().limitShow != LimitShow::off ? 1.0f : 0.0f;
}

void openApp(UiSide& ui, std::uint64_t now) {
  ui.app.open(gHost.settings());
  if (!ui.screen.open()) return logLine("the app could not be opened");
  logLine("app opened");
  gHold = true;
  ui.keys.begin(phoneButtonsDown(now));
  ui.sign = signTarget(ui.app);
}

void runApp(UiSide& ui, std::uint64_t now) {
  ui.app.sync(gHost.settings());
  for (const Button b : ui.keys.pressed(phoneButtonsDown(now))) {
    const PhoneApp::Result r = ui.app.press(b);
    if (r.changed) gHost.change(ui.app.settings());
    if (r.leave) {
      logLine("app closed");
      return ui.screen.close();
    }
  }
  constexpr float kSlideMs = 220;
  const float step = static_cast<float>(std::min<std::uint64_t>(now - ui.lastMs, 100)) / kSlideMs;
  const float target = signTarget(ui.app);
  ui.sign = std::clamp(target, ui.sign - step, ui.sign + step);
  const float rest = 1 - ui.sign;
  ui.screen.draw({.settings = ui.app.settings(),
                  .spot = ui.app.spot(),
                  .warning = ui.app.warning(),
                  .signOut = 1 - rest * rest * rest});
}

GAME_ABI void onUiUpdate(void* manager) {
  gUiUpdate(manager);
  static std::atomic<bool> busy{false};
  if (busy.exchange(true)) return;
  UiSide& ui = *gUi;
  bool moved = false, opened = false, ours = false;
  std::uintptr_t tile = 0;
  {
    const std::lock_guard lock(gNotes.mutex);
    moved = std::exchange(gNotes.moved, false);
    opened = std::exchange(gNotes.opened, false);
    ours = gNotes.focused == kApp;
    tile = gNotes.tile;
  }
  const std::uint64_t now = nowMs();
  if (gFilled.exchange(false)) {
    ui.screen.close();
    ui.screen.setTileIndex(gTileIndex);
  }
  if (moved) ui.screen.focus(tile, ours);
  if (opened && !ui.screen.isOpen()) openApp(ui, now);
  if (ui.screen.isOpen()) {
    if (ui.screen.onScreen()) {
      runApp(ui, now);
    } else {
      logLine("app closed: the phone was put away");
      ui.screen.close();
    }
  }
  // The home screen gets its buttons back only when the press that closed the app is over.
  if (!ui.screen.isOpen() && gHold && ui.keys.quiet(phoneButtonsDown(now), now)) gHold = false;
  ui.screen.tick();
  ui.lastMs = now;
  busy = false;
}

// ---- Start ----

template <class F>
F gameFn(const rva::Fn& f) {
  return reinterpret_cast<F>(gBase + f.rva);
}

// VISE patches the same two natives and checks the bytes of others around them, so it goes first.
void waitForVise() {
#ifdef _WIN32
  if (!GetModuleHandleW(L"vise_core.dll")) return;
  const auto patched = [](const rva::Fn& f) {
    std::uint8_t first = 0;
    return readAt(gBase + f.rva, first) && first == 0xE9;
  };
  const std::uint64_t until = nowMs() + 60000;
  while (!(patched(phone_rva::kFieldChanged) && patched(phone_rva::kPeekEvent)) &&
         nowMs() < until && !gStopping.load())
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
  if (!gStopping.load()) std::this_thread::sleep_for(std::chrono::seconds(3));
#endif
}

}  // namespace

bool phoneStart(const ImageInfo& image, const PhoneHost& host) {
  if (gStopping.load()) return false;
  gBase = image.base;
  gHost = host;
  waitForVise();
  if (gStopping.load()) return false;
  for (const rva::Fn& f : phone_rva::kAll) {
    rva::Bytes16 live{};
    if (!readAt(gBase + f.rva, live) ||
        !(codeMatches(live, f.bytes) || phone_rva::entryMatches(live, f.bytes))) {
      say("unexpected code at rva 0x%08X: no phone app", f.rva);
      return false;
    }
  }
  if (!drawnShapeInit(gBase + rva::kShapeVtable, gBase + rva::kShapeRender.rva,
                      gBase + rva::kShapeDestroy.rva)) {
    logLine("shape widgets not as expected: no phone app");
    return false;
  }
  gUi.emplace(UiSide{
      PhoneScreen(ScreenFns{gameFn<void* (GAME_ABI *)()>(rva::kNewShape),
                            gameFn<std::uint8_t (GAME_ABI *)(void*, void*, std::uint32_t)>(rva::kInsertChild),
                            gameFn<void (GAME_ABI *)(void*, std::uint32_t)>(rva::kMarkDirty),
                            gameFn<void (GAME_ABI *)(void*, std::uint8_t)>(rva::kSetVisible),
                            gameFn<void (GAME_ABI *)(void*, const char*)>(rva::kSetText),
                            gameFn<void (GAME_ABI *)(void*)>(rva::kInvalidateLayout),
                            gameFn<void* (GAME_ABI *)(void*, std::uint32_t)>(rva::kHeapEnter),
                            gameFn<void (GAME_ABI *)(std::uintptr_t)>(rva::kHeapLeave),
                            gameFn<void* (GAME_ABI *)(std::uint64_t, std::uint64_t)>(rva::kHeapAlloc),
                            &drawnShapeAdopt, &drawnShapeSet, &drawnShapeAlive},
                  [](const std::string& s) { logLine(s); }),
      PhoneApp{}, PhoneKeys{}});
  gScript.heap = {&newObject,
                  [] { return gCollections.load(); },
                  gBase + phone_rva::kYoungSpace,
                  gBase + phone_rva::kHeapBlocks,
                  gBase + phone_rva::kHeapExtra,
                  gBase + phone_rva::kOldSpace,
                  gBase + phone_rva::kCards};

  // What is there now, checked above; it may start with another mod's jump.
  static std::array<rva::Bytes16, phone_rva::kHooked.size()> now;
  std::size_t n = 0;
  const auto hook = [&n](const rva::Fn& f, auto* detour, auto** original) {
    readAt(gBase + f.rva, now[n]);
    return HookSpec{f.rva, now[n++], reinterpret_cast<void*>(detour),
                    reinterpret_cast<void**>(original)};
  };
  const std::array specs{hook(phone_rva::kFieldChanged, &onFieldChanged, &gFieldChanged),
                         hook(phone_rva::kAppended, &onAppended, &gAppended),
                         hook(phone_rva::kPeekEvent, &onPeekEvent, &gPeekEvent),
                         hook(phone_rva::kCollect, &onCollect, &gCollect),
                         hook(phone_rva::kReportFocus, &onReportFocus, &gReportFocus),
                         hook(phone_rva::kSendEvent, &onSendEvent, &gSendEvent),
                         hook(phone_rva::kUiUpdate, &onUiUpdate, &gUiUpdate)};
  {
    const std::lock_guard lock(gHookMutex);
    if (gStopping.load()) return false;
    if (!gHooks.install(gBase, image.size, specs)) {
      logLine("hooks not installed: no phone app");
      return false;
    }
  }
  logLine("phone app ready");
  return true;
}

void phoneStop() {
  gStopping.store(true);
  const std::lock_guard lock(gHookMutex);
  if (!gHooks.removeAll()) logLine("phone hooks could not be removed cleanly");
}
