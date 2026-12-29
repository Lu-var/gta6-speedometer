#include <gtest/gtest.h>
#include <windows.h>

#include <filesystem>
#include <fstream>
#include <string>

#include "plugin/config.h"

namespace {
struct TempDir {
  std::filesystem::path dir = std::filesystem::temp_directory_path() /
                              ("sp_cfg_" + std::to_string(GetCurrentProcessId()));
  ~TempDir() {
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
  }
};
}  // namespace

TEST(Config, DefaultFileKeepsGameDistances) {
  TempDir t;
  const auto ini = t.dir / "Speedometer.ini";
  EXPECT_EQ(loadConfig(ini), (Margins{-1, -1}));  // no file yet
  writeDefaultConfig(ini);
  ASSERT_TRUE(std::filesystem::exists(ini));
  EXPECT_EQ(loadConfig(ini), (Margins{-1, -1}));
}

TEST(Config, ReadsClampsAndNeverOverwrites) {
  TempDir t;
  const auto ini = t.dir / "Speedometer.ini";
  std::filesystem::create_directories(t.dir);
  std::ofstream(ini) << "[Speedometer]\nMarginRight=40\nMarginBottom=99999\n";
  writeDefaultConfig(ini);
  EXPECT_EQ(loadConfig(ini), (Margins{40, 4000}));
}
