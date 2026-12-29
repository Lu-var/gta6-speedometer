#pragma once
#include <filesystem>

#include "core/layout.h"

// Writes the commented default ini if there is none. Never overwrites.
void writeDefaultConfig(const std::filesystem::path& ini);
// Missing or unreadable values come back as the defaults.
Margins loadConfig(const std::filesystem::path& ini);
