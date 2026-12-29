#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <cstring>

#include "game/addresses.h"
#include "game/image.h"
#include "test_support.h"

TEST(Image, MatchesOnlyBuild1021) {
  auto h = makePeHeader(1794606036, 0x0B06D000);
  EXPECT_TRUE(imageMatches(h));
  EXPECT_TRUE(imageMatches(makePeHeader(1794606036, 0x0B073000)));  // Darner's darner.exe
  EXPECT_TRUE(imageMatches(makePeHeader(1794606036, 0x0B0F9000)));  // other converted copies
  EXPECT_FALSE(imageMatches(makePeHeader(1794606036, 0x1B06D000)));
  EXPECT_FALSE(imageMatches(makePeHeader(1794606035, 0x0B06D000)));
  EXPECT_FALSE(imageMatches(makePeHeader(1794606036, 0x0B06C000)));
  // ImageBase neither preferred nor the actual base: rejected.
  EXPECT_FALSE(imageMatches(makePeHeader(1794606036, 0x0B06D000, 0x180000000)));
  EXPECT_FALSE(imageMatches(makePeHeader(1794606036, 0x0B06D000, 0x180000000), 0x190000000));
}

TEST(Image, AcceptsRelocatedInMemoryHeader) {
  // The loader rewrites ImageBase to the real base after relocating.
  auto h = makePeHeader(1794606036, 0x0B06D000, 0x7FF600000000);
  EXPECT_TRUE(imageMatches(h, 0x7FF600000000));
  EXPECT_FALSE(imageMatches(h));  // on-disk check has no actual base
}

TEST(Image, RejectsMalformedHeaders) {
  EXPECT_FALSE(imageMatches({}));
  auto h = makePeHeader(1794606036, 0x0B06D000);
  h.resize(0x40);
  EXPECT_FALSE(imageMatches(h));
  auto bad = makePeHeader(1794606036, 0x0B06D000);
  bad[0] = std::byte{'X'};
  EXPECT_FALSE(imageMatches(bad));
}

TEST(Image, CodeMayOnlyDifferByARunnersThreadStorageCall) {
  int rewritten = 0;
  for (const rva::Fn& f : rva::kAll) {
    EXPECT_TRUE(codeMatches(f.bytes, f.bytes));
    // What VODKA and Larp More Better do to `mov reg, gs:[58h]` (nine bytes).
    rva::Bytes16 live = f.bytes;
    constexpr std::uint8_t kCall[]{0xE8, 0x12, 0x34, 0x56, 0x78, 0x0F, 0x1F, 0x40, 0x00};
    std::size_t at = live.size();
    for (std::size_t i = 0; i + 2 < live.size() && at == live.size(); ++i)
      if (live[i] == 0x65 && (live[i + 1] & 0xFB) == 0x48 && live[i + 2] == 0x8B) at = i;
    if (at < live.size()) ++rewritten;
    for (std::size_t i = at; i < live.size(); ++i) live[i] = kCall[i - at];
    EXPECT_TRUE(codeMatches(live, f.bytes)) << std::hex << f.rva;
    // Any other change is refused: a hook at the entry, or a different byte anywhere before.
    live[0] = 0xE9 ^ (f.bytes[0] == 0xE9 ? 1 : 0);
    EXPECT_FALSE(codeMatches(live, f.bytes)) << std::hex << f.rva;
    for (std::size_t i = 0; i < f.bytes.size(); ++i) {
      live = f.bytes;
      live[i] ^= 0x01;
      EXPECT_FALSE(codeMatches(live, f.bytes)) << std::hex << f.rva << ' ' << i;
    }
  }
  EXPECT_EQ(rewritten, 2);  // entering and leaving a heap
}

TEST(Image, FindTitleImageReturnsNothingOnHost) {
  EXPECT_FALSE(findTitleImage(std::chrono::milliseconds(0)).has_value());
}

TEST(Image, RealGameExeHeadersMatch) {
  int seen = 0;
  for (const char* p : {R"(C:\GTAVI\Grand Theft Auto VI\game\game_scarlett_master.exe)",
                        R"(C:\GTAVI\Grand Theft Auto VI\game\native\darner.exe)"}) {
    std::ifstream f(std::filesystem::path(p), std::ios::binary);
    if (!f) continue;
    std::vector<std::byte> hdr(0x400);
    f.read(reinterpret_cast<char*>(hdr.data()), hdr.size());
    ASSERT_EQ(static_cast<std::size_t>(f.gcount()), hdr.size());
    EXPECT_TRUE(imageMatches(hdr)) << p;
    ++seen;
  }
  if (seen == 0) GTEST_SKIP() << "game exe not present";
}

namespace {
// Reserves a region and (optionally) writes a header whose ImageBase is the
// region's own address, like a relocated image.
struct Region {
  std::uint8_t* p;
  explicit Region(std::size_t size = 0x2000) {
    p = static_cast<std::uint8_t*>(VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
  }
  ~Region() { VirtualFree(p, 0, MEM_RELEASE); }
  void writeHeader(std::size_t off, std::uint32_t stamp) {
    auto h = makePeHeader(stamp, 0x0B06D000, reinterpret_cast<std::uint64_t>(p + off));
    std::memcpy(p + off, h.data(), h.size());
  }
};
constexpr auto kShort = std::chrono::milliseconds(0);
}  // namespace

TEST(Image, FindsMatchingRegion) {
  Region r;
  r.writeHeader(0, 1794606036);
  auto found = findTitleImage(kShort);
  ASSERT_TRUE(found.has_value());
  EXPECT_EQ(found->base, reinterpret_cast<std::uintptr_t>(r.p));
  EXPECT_EQ(found->size, 0x0B06D000u);
}

TEST(Image, SkipsRegionWithoutHeaderOrWrongStamp) {
  Region none;
  EXPECT_FALSE(findTitleImage(kShort).has_value());
  Region wrong;
  wrong.writeHeader(0, 1794606035);
  EXPECT_FALSE(findTitleImage(kShort).has_value());
}

TEST(Image, SkipsUnreadableRegion) {
  Region r;
  r.writeHeader(0, 1794606036);
  DWORD old;
  ASSERT_TRUE(VirtualProtect(r.p, 0x1000, PAGE_NOACCESS, &old));
  EXPECT_FALSE(findTitleImage(kShort).has_value());
}

TEST(Image, SkipsHeaderNotAtAllocationBase) {
  Region r;  // two pages; header on page 2, page 1 split off by protection
  r.writeHeader(0x1000, 1794606036);
  DWORD old;
  ASSERT_TRUE(VirtualProtect(r.p, 0x1000, PAGE_READONLY, &old));
  EXPECT_FALSE(findTitleImage(kShort).has_value());
}
