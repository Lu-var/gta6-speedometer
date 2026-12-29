#include "core/speed.h"

#include <algorithm>
#include <cmath>

int mphFromMps(float mps) {
  constexpr float kRestMps = 0.14f;
  constexpr float kMphPerMps = 2.2369363f;
  if (!std::isfinite(mps) || mps < kRestMps) return 0;
  return static_cast<int>(std::lround(std::min(mps * kMphPerMps, 999.0f)));
}

std::string speedText(int mph) { return std::to_string(mph) + " mph"; }
