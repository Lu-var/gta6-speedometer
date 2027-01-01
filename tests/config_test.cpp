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

Settings load(const std::string& text) {
  TempDir t;
  std::filesystem::create_directories(t.dir);
  const auto ini = t.dir / "Speedometer.ini";
  std::ofstream(ini) << "[Speedometer]\n" << text;
  return loadConfig(ini);
}

std::string contents(const std::filesystem::path& p) {
  std::ifstream f(p, std::ios::binary);
  return {std::istreambuf_iterator<char>(f), {}};
}
}  // namespace

TEST(Config, DefaultFileMeansTheDefaults) {
  TempDir t;
  const auto ini = t.dir / "Speedometer.ini";
  EXPECT_EQ(loadConfig(ini), Settings{});  // no file yet
  writeDefaultConfig(ini, true);
  ASSERT_TRUE(std::filesystem::exists(ini));
  EXPECT_EQ(loadConfig(ini), Settings{});
  const std::string first = contents(ini);
  writeDefaultConfig(ini, true);  // nothing is missing from it
  EXPECT_EQ(contents(ini), first);
}

TEST(Config, ReadsEverySetting) {
  EXPECT_EQ(load("Units=kmh\nLimitPopup=always\nSimple=1\nUpdateRate=2s\nMarginRight=40\nMarginBottom=99999\n"),
            (Settings{{40, 4000}, Units::kmh, LimitShow::always, true, 2000}));
}

TEST(Config, IsForgivingAboutSpelling) {
  for (const char* v : {"kmh", "KMH", "km/h", "Km / h", "kph"})
    EXPECT_EQ(load(std::string("Units=") + v).units, Units::kmh) << v;
  for (const char* v : {"1s", "1 s", "1S", "1"})
    EXPECT_EQ(load(std::string("UpdateRate=") + v).updateMs, 1000u) << v;
  for (const char* v : {"off", "No", "false", "0"})  // the last three from when it was a switch
    EXPECT_EQ(load(std::string("LimitPopup=") + v).limitShow, LimitShow::off) << v;
  for (const char* v : {"dynamic", "Dynamic", "1", "on"})
    EXPECT_EQ(load(std::string("LimitPopup=") + v).limitShow, LimitShow::dynamic) << v;
  EXPECT_EQ(load("LimitPopup= Always ").limitShow, LimitShow::always);
  for (const char* v : {"on", "Yes", "TRUE", "1"}) EXPECT_TRUE(load(std::string("Simple=") + v).simple) << v;
}

TEST(Config, NonsenseMeansTheDefault) {
  EXPECT_EQ(load("Units=furlongs\nLimitPopup=maybe\nSimple=\nUpdateRate=-5\nNumberPoints=large\n"
                 "WideNumberPoints=32px\n"),
            Settings{});
}

TEST(Config, ReadsAndClampsNumberSizes) {
  const Settings sizes = load("NumberPoints=52\nWideNumberPoints=27\n");
  EXPECT_EQ(sizes.numberPoints, 52);
  EXPECT_EQ(sizes.wideNumberPoints, 27);
  const Settings clamped = load("NumberPoints=1\nWideNumberPoints=500\n");
  EXPECT_EQ(clamped.numberPoints, gauge::kMinNumberPoints);
  EXPECT_EQ(clamped.wideNumberPoints, gauge::kMaxNumberPoints);
}

TEST(Config, AnOlderFileGetsTheNewSettingsAndKeepsItsOwn) {
  TempDir t;
  const auto ini = t.dir / "Speedometer.ini";
  std::filesystem::create_directories(t.dir);
  std::ofstream(ini) << "; mine\n[Speedometer]\nMarginRight=40\n; note\nMarginBottom=20\nSimple=1\n";
  writeDefaultConfig(ini, true);
  EXPECT_EQ(loadConfig(ini), (Settings{.margins = {40, 20}, .simple = true}));
  const std::string s = contents(ini);
  for (const char* part : {"; mine", "; note", "MarginRight=40", "Simple=1", "Units=mph",
                           "LimitPopup=dynamic", "UpdateRate=instant", "NumberPoints=40",
                           "WideNumberPoints=32"})
    EXPECT_NE(s.find(part), std::string::npos) << part << " in\n" << s;
  EXPECT_EQ(s.find("Simple=0"), std::string::npos);
}

TEST(Config, WhatThePhoneAppSavesIsReadBack) {
  TempDir t;
  const auto ini = t.dir / "Speedometer.ini";
  writeDefaultConfig(ini, true);
  WritePrivateProfileStringW(L"Speedometer", L"MarginRight", L"12", ini.c_str());
  for (const std::uint32_t ms : {0u, 1000u, 2000u})
    for (const LimitShow show : {LimitShow::dynamic, LimitShow::always, LimitShow::off}) {
      const bool on = show == LimitShow::always;
      const Settings s{.margins = {12, -1}, .units = on ? Units::kmh : Units::mph,
                       .limitShow = show, .simple = on, .updateMs = ms,
                       .numberPoints = 53, .wideNumberPoints = 29};
      saveConfig(ini, s);
      EXPECT_EQ(loadConfig(ini), s);
    }
  EXPECT_NE(contents(ini).find("; mph or kmh"), std::string::npos);  // the comments stay
}

TEST(Config, AVersionWithFixedUnitsDoesNotOfferThem) {
  TempDir t;
  const auto ini = t.dir / "Speedometer.ini";
  writeDefaultConfig(ini, false);
  EXPECT_EQ(contents(ini).find("Units"), std::string::npos);
  EXPECT_EQ(loadConfig(ini), Settings{});
  writeDefaultConfig(ini, false);
  EXPECT_EQ(contents(ini).find("Units"), std::string::npos);
  writeDefaultConfig(ini, true);  // changed to the version with the phone app
  EXPECT_NE(contents(ini).find("Units=mph"), std::string::npos);
}
