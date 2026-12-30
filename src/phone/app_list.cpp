#include "phone/app_list.h"

#include <array>

#include "game/safe_mem.h"
#include "phone/phone_addresses.h"

namespace {

constexpr std::uint64_t kTypeMask = 0x00FFFFFFFFFFFFFF;  // the top byte belongs to the collector
constexpr std::uint32_t kFirstBox = 0x28;
constexpr std::uint32_t kMaxRoom = 64;
constexpr std::uintptr_t kYoungSize = 0x200000;
constexpr std::uintptr_t kOldSize = 0x1000000;

bool looksLikePointer(std::uint64_t v) { return v > 0x10000 && !(v & 7) && !(v >> 47); }

}  // namespace

std::optional<AppList> readAppList(std::uintptr_t list, std::uint32_t ourApp) {
  std::array<std::uint64_t, 3> l{};
  std::array<std::uint64_t, 2> d{};
  if (!looksLikePointer(list) || !readAt(list, l) || !looksLikePointer(l[1]) || !readAt(l[1], d))
    return std::nullopt;
  AppList a{.list = list,
            .data = l[1],
            .count = static_cast<std::uint32_t>(l[2]),
            .length = static_cast<std::uint32_t>(d[1]),
            .room = static_cast<std::uint32_t>(d[1] >> 32),
            .changes = static_cast<std::uint32_t>(l[2] >> 32)};
  if (a.count < 1 || a.length > kMaxRoom || a.count > a.length) return std::nullopt;
  // Only a room that makes sense is used; otherwise there is none past the length.
  if (a.room < a.length || a.room > kMaxRoom) a.room = a.length;
  for (std::uint32_t i = 0; i < a.count; ++i) {
    std::uint64_t at = 0;
    std::array<std::uint64_t, 2> box{};
    std::array<std::uint64_t, 4> tile{};
    if (!readAt(a.data + kFirstBox + 8ull * i, at) || !looksLikePointer(at) || !readAt(at, box) ||
        !looksLikePointer(box[1]) || !readAt(box[1], tile))
      return std::nullopt;
    const std::uint64_t boxType = box[0] & kTypeMask, tileType = tile[0] & kTypeMask;
    if (!looksLikePointer(boxType) || !looksLikePointer(tileType)) return std::nullopt;
    if (i && (boxType != a.boxType || tileType != a.tileType)) return std::nullopt;
    a.boxType = boxType;
    a.tileType = tileType;
    a.lastTile = box[1];
    a.lastApp = static_cast<std::uint32_t>(tile[1]);
    a.hasOurs |= a.lastApp == ourApp;
  }
  return a;
}

bool isYoung(const ScriptHeap& heap, std::uintptr_t object) {
  std::uintptr_t young = 0;
  return readAt(heap.youngAt, young) && young && object >= young && object - young < kYoungSize;
}

bool inHeap(const ScriptHeap& heap, std::uintptr_t object) {
  std::uintptr_t start = 0;
  std::uint32_t blocks = 0;
  std::uint64_t extra = 0;
  return readAt(heap.youngAt, start) && readAt(heap.blocksAt, blocks) &&
         readAt(heap.extraAt, extra) && start && object >= start &&
         object - start < extra + blocks * 0x10000ull;
}

bool storeObject(const ScriptHeap& heap, std::uintptr_t at, std::uintptr_t object) {
  std::uintptr_t old = 0, cards = 0;
  if (!readAt(heap.oldAt, old) || !readAt(heap.cardsAt, cards) || !old || !cards ||
      !writeAt(at, object))
    return false;
  if (!isYoung(heap, object) || at < old || at - old >= kOldSize) return true;
  return writeAt(cards + ((at - old) >> 9), std::uint8_t{1});
}

std::optional<std::uintptr_t> findAppListField(const ScriptHeap& heap, std::uintptr_t changed,
                                               std::uint32_t ourApp) {
  constexpr std::uintptr_t kAround = 0x100;
  constexpr std::size_t kMiddle = kAround / 8;
  std::array<std::uint64_t, 2 * kMiddle + 1> near{};
  changed &= ~std::uintptr_t{7};  // the changed field may be a small one
  if (!looksLikePointer(changed) || !readAt(changed - kAround, near)) return std::nullopt;
  // The closest one: something else nearby may point at the same list.
  for (std::size_t step = 0; step <= kMiddle; ++step)
    for (const std::size_t i : {kMiddle - step, kMiddle + step})
      if (inHeap(heap, near[i]) && readAppList(near[i], ourApp)) return changed - kAround + 8 * i;
  return std::nullopt;
}

const char* addTile(const ScriptHeap& heap, std::uintptr_t field, std::uint32_t app,
                    std::uint64_t icon) {
  std::uintptr_t list = 0;
  std::array<std::uint64_t, 4> model{};
  if (!readAt(field, list)) return "the list field is gone";
  const auto seen = readAppList(list, app);
  if (!seen || !readAt(seen->lastTile, model)) return "the list is not as expected";
  if (seen->hasOurs) return "already there";
  if (seen->count >= seen->room) return "the list is full";

  // Until they are in the list the new objects are known only here: a collection would drop
  // them and move the rest, so then nothing is written.
  const std::uint64_t before = heap.collections();
  const std::uintptr_t tile = heap.newObject(seen->tileType);
  const std::uintptr_t box = tile ? heap.newObject(seen->boxType) : 0;
  if (!tile || !box) return "the game made no object";
  const auto now = readAt(field, list) ? readAppList(list, app) : std::nullopt;
  if (!now || now->list != seen->list || now->data != seen->data || now->count != seen->count)
    return "the list changed meanwhile";
  std::uint64_t tileType = 0, boxType = 0;
  if (!readAt(tile, tileType) || !readAt(box, boxType) ||
      (tileType & kTypeMask) != seen->tileType || (boxType & kTypeMask) != seen->boxType ||
      (box > tile ? box - tile < 0x20 : tile - box < 0x10))
    return "the new objects are not as expected";
  if (heap.collections() != before) return "a collection ran meanwhile";

  // Like the last tile, but without its red dot, switched on, and not pulsing.
  const std::uint64_t flags = (model[3] & ~0xFFFFFFull) | 0x0100;
  const std::uint64_t counted =
      static_cast<std::uint64_t>(now->changes + 1) << 32 | (now->count + 1);
  // The count goes last: until then nothing of this is visible.
  if (!writeAt(tile + 8, std::uint64_t{app}) /* and no label */ || !writeAt(tile + 0x10, icon) ||
      !writeAt(tile + 0x18, flags) || !storeObject(heap, box + 8, tile) ||
      !storeObject(heap, now->data + kFirstBox + 8ull * now->count, box) ||
      (now->count == now->length && !writeAt(now->data + 8, now->length + 1)) ||
      !writeAt(now->list + 0x10, counted))
    return "a write failed";
  return nullptr;
}

std::optional<std::uintptr_t> homeOfListField(std::uintptr_t field) {
  for (const std::uint32_t offset : phone::kHomeLists) {
    const std::uintptr_t home = field - offset;
    std::uint64_t type = 0;
    std::uint32_t name = 0;
    if (readAt(home - 8, type) && looksLikePointer(type & kTypeMask) &&
        readAt((type & kTypeMask) + 0x18, name) && name == phone::kHomeClass)
      return home;
  }
  return std::nullopt;
}
