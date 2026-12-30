#pragma once
#include <array>
#include <cstdint>

#include "game/addresses.h"

// What the in-game phone needs, GTA VI Series X 1.0.2.1; see docs/phone-app-research.md. The
// script object layouts and the way a tile is added come from ViceHook (MIT) and VISE (MIT);
// every function was read in a decompile of this build.
namespace phone_rva {
using rva::Fn;

// Natives of the phone's script. Argument: NativeCall*.
inline constexpr Fn kFieldChanged{0x044CC9A0, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x83, 0x79,
                                               0x10, 0x00, 0x48, 0x89, 0xCE, 0x78, 0x28, 0x48}};
inline constexpr Fn kPeekEvent{0x044CCBA0, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x83, 0x79,
                                            0x10, 0x00, 0x48, 0x89, 0xCE, 0x78, 0x35, 0x48}};
// Called with the address of a list field after each thing the script adds to that list.
inline constexpr Fn kAppended{0x044CC7C0, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x83, 0x79,
                                           0x10, 0x00, 0x48, 0x89, 0xCE, 0x78, 0x28, 0x48}};
inline constexpr std::uint64_t kAppendedHash = 0xBDA2D65CB47B15BE;
inline constexpr std::uint64_t kFieldChangedHash = 0x635B9DBEC306DF1D;
inline constexpr std::uint64_t kPeekEventHash = 0x0D8086C86FDC8EFC;
// The script heap: make an object (out, type), and its one way into a collection.
inline constexpr Fn kNewObject{0x007CD470, {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48,
                                            0x8D, 0x5C, 0x24, 0x28, 0x48, 0x89, 0xCE, 0x48}};
inline constexpr Fn kCollect{0x03E1B1F0, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54,
                                          0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x28}};
// Globals of that heap: it starts with 2 MB of young space. A pointer to a young object stored in
// the 16 MB from kOldSpace needs its card (one byte per 512) set, or the next collection misses it.
inline constexpr std::uint32_t kYoungSpace = 0x0ABCE178;  // ptr
inline constexpr std::uint32_t kHeapBlocks = 0x0ABCE180;  // u32, 64 KB each
inline constexpr std::uint32_t kHeapExtra = 0x0ABCE198;   // u64, bytes
inline constexpr std::uint32_t kOldSpace = 0x0ABCE1E8;    // ptr
inline constexpr std::uint32_t kCards = 0x0ABCE1F8;       // ptr
// The UI: an item reports its focus (behaviour, event, always), and any event to a script
// (queue, channel, UiEvent*).
inline constexpr Fn kReportFocus{0x0233A700, {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53,
                                              0x48, 0x83, 0xEC, 0x58, 0x48, 0x89, 0xCE, 0x48}};
inline constexpr Fn kSendEvent{0x01B96760, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54,
                                            0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x78}};
// A manager's update (manager), once a frame on the UI's own turn, menus open or not. VISE changes
// UI pages from here too (its "alert tick").
inline constexpr Fn kUiUpdate{0x00CAC2C0, {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57,
                                           0x55, 0x53, 0x48, 0x81, 0xEC, 0xE0, 0x00, 0x00}};

inline constexpr std::array kHooked{kFieldChanged, kAppended,    kPeekEvent,
                                    kCollect,      kReportFocus, kSendEvent, kUiUpdate};
// True if `live` is `expected`, or that with a jump over its first five bytes: another mod (VISE
// does this on the natives) got there first, and a hook on top of its jump keeps both working.
constexpr bool entryMatches(const rva::Bytes16& live, const rva::Bytes16& expected) {
  for (std::size_t i = live[0] == 0xE9 ? 5 : 0; i < live.size(); ++i)
    if (live[i] != expected[i]) return false;
  return true;
}

// Everything used, the widget functions the ring uses too included.
inline constexpr std::array kAll{
    kFieldChanged,      kAppended,           kPeekEvent,        kNewObject,
    kCollect,           kUiUpdate,           kReportFocus,      kSendEvent,
    rva::kNewShape,     rva::kInsertChild,   rva::kMarkDirty,   rva::kSetVisible,
    rva::kSetText,      rva::kInvalidateLayout, rva::kHeapEnter, rva::kHeapLeave,
    rva::kHeapAlloc,    rva::kWidgetRender,  rva::kNodeValid,   rva::kReserveBytes,
    rva::kGrowFills,    rva::kGrowStrokes,   rva::kSetNodePath, rva::kShapeRender,
    rva::kShapeDestroy};
}  // namespace phone_rva

namespace phone {
inline constexpr std::uint32_t kChannel = 0xC44A10D7;  // CELLPHONE
inline constexpr std::uint32_t kItemFocused = 0x984750E7;
inline constexpr std::uint32_t kItemSelected = 0xB841988C;
inline constexpr std::uint32_t kLaunchFocusedApp = 0xE15DE0A1;
inline constexpr std::uint32_t kSettingsApp = 0xA4FEB6F7;  // the last tile the script adds
inline constexpr std::uint64_t kDefaultIcon = 0x7F76BAFA77B67264;  // APP_ICON_DEFAULT, grey
inline constexpr std::uint32_t kHomeClass = 0x910D6A0F;    // u32 at +0x18 of the type
// From the home object's first field.
inline constexpr std::uint32_t kHomeLists[]{0x28, 0x30};
inline constexpr std::uint32_t kHomeInputs = 0x40;  // u8
// Names in the widget tree of the home screen, from the tiles up.
inline constexpr std::uint32_t kGridName = 0x7D42FA3B;    // its children are the tiles
inline constexpr std::uint32_t kDockName = 0xEE381AE0;    // the parts of the screen
inline constexpr std::uint32_t kPanelName = 0x868F11DD;   // 864 x 1536, children overlap
inline constexpr std::uint32_t kStatusBarName = 0x9B251AB2;  // part: clock and weather
inline constexpr std::uint32_t kNamePill = 0x0D970E0D;       // part: the focused app's name
inline constexpr std::uint32_t kNameText = 0xAAFEF3FD;
inline constexpr std::uint32_t kTileContentName = 0x36D4C0D8;  // in a tile: the round icon
// The focus behaviour.
inline constexpr std::uint32_t kBehaviourOwner = 0x30;  // ptr; its +0x10 is the widget
inline constexpr std::uint32_t kOwnerWidget = 0x10;
inline constexpr std::uint32_t kBehaviourChannel = 0x40;
inline constexpr std::uint32_t kBehaviourItem = 0x44;  // the app id of a home tile

struct NativeCall {
  std::uint64_t* args;
  std::uint64_t* result;
  std::int32_t argCount;
  std::int32_t resultCount;
};
struct UiEvent {
  std::uint32_t event;
  std::uint32_t index;
  std::uint32_t item;

  bool operator==(const UiEvent&) const = default;
};
}  // namespace phone
