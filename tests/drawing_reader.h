#pragma once
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "core/shape_path.h"

// Reads a Drawing back into its parts, in UI units.
struct ReadCommand {
  char op;  // M L Q
  float v[4];
};
struct ReadPath {
  int fill, stroke;  // 1-based, 0 = none
  bool newLayer;
  std::vector<ReadCommand> commands;
};

inline std::vector<ReadPath> readDrawing(const Drawing& d) {
  std::vector<ReadPath> out;
  std::size_t i = 0;
  auto f = [&] { float v; std::memcpy(&v, &d.bytes.at(i + 3) - 3, 4); i += 4; return v / 20; };
  while (i < d.bytes.size()) {
    ReadPath p{};
    if (d.bytes[i] == 0) p.newLayer = true, ++i;
    if (d.bytes.at(i++) != 1) throw 1;
    p.fill = d.bytes.at(i++) >> 2;
    if (d.bytes.at(i++) != 0) throw 2;
    p.stroke = d.bytes.at(i++) >> 2;
    for (;;) {
      const int op = d.bytes.at(i++);
      if (op == 6) break;
      if (op < 2 || op > 4) throw 3;
      ReadCommand c{"  MLQ"[op], {}};
      for (int k = 0; k < (op == 4 ? 4 : 2); ++k) c.v[k] = f();
      p.commands.push_back(c);
    }
    out.push_back(p);
  }
  return out;
}

// For the previews.
inline std::string svg(const Drawing& d) {
  std::string s;
  char b[200];
  for (const auto& p : readDrawing(d)) {
    const std::uint32_t f = p.fill ? d.fills[p.fill - 1] : 0;
    const std::uint32_t k = p.stroke ? d.strokes[p.stroke - 1].argb : 0;
    std::snprintf(b, sizeof b, "<path fill='#%06x' fill-opacity='%.3f' stroke='#%06x' "
                  "stroke-opacity='%.3f' stroke-width='%.2f' d='", f & 0xFFFFFF,
                  (f >> 24) / 255.0, k & 0xFFFFFF, (k >> 24) / 255.0,
                  p.stroke ? d.strokes[p.stroke - 1].width / 20 : 0);
    s += b;
    for (const auto& c : p.commands) {
      if (c.op == 'Q')
        std::snprintf(b, sizeof b, "Q%.2f %.2f %.2f %.2f", c.v[0], c.v[1], c.v[2], c.v[3]);
      else
        std::snprintf(b, sizeof b, "%c%.2f %.2f", c.op, c.v[0], c.v[1]);
      s += b;
    }
    s += "'/>\n";
  }
  return s;
}
