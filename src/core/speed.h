#pragma once
#include <string>

// Metres per second -> the whole mph number to show (0..999). Creep below 0.14 m/s and
// anything that is not a finite number shows as 0.
int mphFromMps(float metresPerSecond);

// "57 mph"
std::string speedText(int mph);
