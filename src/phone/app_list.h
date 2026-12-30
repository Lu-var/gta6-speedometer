#pragma once
#include <cstdint>
#include <optional>

// The home screen's list of tiles, objects of the phone script's garbage-collected heap:
//   list {type, data, u32 count, u32 changes}
//   data {.., u32 length at +8, u32 room at +0xC, boxes from +0x28}; the collector looks at
//        `length` boxes, and the game may keep that at just the count
//   box  {type, tile}                           tile {type, u32 app, u32 label, u64 icon, flags}
// The list may be a new object for each opening of the phone, or an old one that is cleared and
// filled again. A collection moves young objects, so nothing read here may be kept past one.
struct AppList {
  std::uintptr_t list = 0;
  std::uintptr_t data = 0;
  std::uint32_t count = 0;
  std::uint32_t length = 0;
  std::uint32_t room = 0;
  std::uint32_t changes = 0;
  std::uint32_t lastApp = 0;
  std::uintptr_t lastTile = 0;
  std::uint64_t boxType = 0;
  std::uint64_t tileType = 0;
  bool hasOurs = false;
};

// Nothing unless `list` reads as a list of tiles: every box of one type with a tile of one type.
std::optional<AppList> readAppList(std::uintptr_t list, std::uint32_t ourApp);

struct ScriptHeap {
  std::uintptr_t (*newObject)(std::uint64_t type);  // 0 if it failed
  std::uint64_t (*collections)();                   // how many have started
  // Addresses of the globals named in phone_addresses.h.
  std::uintptr_t youngAt = 0, blocksAt = 0, extraAt = 0, oldAt = 0, cardsAt = 0;
};
bool isYoung(const ScriptHeap& heap, std::uintptr_t object);

bool inHeap(const ScriptHeap& heap, std::uintptr_t object);
// Stores a pointer to `object` as the game's scripts do, card included.
bool storeObject(const ScriptHeap& heap, std::uintptr_t at, std::uintptr_t object);

// The address of the field that holds the list, near a field the script says it changed.
std::optional<std::uintptr_t> findAppListField(const ScriptHeap& heap, std::uintptr_t changed,
                                               std::uint32_t ourApp);

// Puts one more tile at the end of the list in `field`. Script thread only. Null when done,
// or else the reason, and then the game's list is as it was.
const char* addTile(const ScriptHeap& heap, std::uintptr_t field, std::uint32_t app,
                    std::uint64_t icon);

// The home object's first field, if `field` is its list field.
std::optional<std::uintptr_t> homeOfListField(std::uintptr_t field);
