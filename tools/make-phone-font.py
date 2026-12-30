"""Writes src/phone/font_data.inc: the outlines of the characters the phone app shows, from the
Liberation Sans TrueType files (SIL Open Font License 1.1).

    python tools/make-phone-font.py <LiberationSans-Regular.ttf> <LiberationSans-Bold.ttf>

Each glyph becomes contours of lines and quadratic curves. A hole is joined to the outline around it
by a line there and back, so the result does not depend on how the renderer fills holes."""
import pathlib
import struct
import sys

CHARS = " ’,./0123456789ABDIJKLNOSU" + "abcdefghijklmnopqrstuvwxyz"


class Font:
    def __init__(self, path):
        self.b = pathlib.Path(path).read_bytes()
        n = self.u16(4)
        self.t = {}
        for i in range(n):
            tag, _, off, _ = struct.unpack_from(">4sIII", self.b, 12 + 16 * i)
            self.t[tag.decode()] = off
        self.units = self.u16(self.t["head"] + 18)
        self.long_loca = self.u16(self.t["head"] + 50)
        self.metrics = self.u16(self.t["hhea"] + 34)

    def u16(self, at):
        return struct.unpack_from(">H", self.b, at)[0]

    def i16(self, at):
        return struct.unpack_from(">h", self.b, at)[0]

    def glyph_id(self, ch):
        cmap = self.t["cmap"]
        for i in range(self.u16(cmap + 2)):
            platform, encoding, off = struct.unpack_from(">HHI", self.b, cmap + 4 + 8 * i)
            sub = cmap + off
            if (platform, encoding) != (3, 1) or self.u16(sub) != 4:
                continue
            segments = self.u16(sub + 6) // 2
            ends = sub + 14
            starts = ends + 2 * segments + 2
            for s in range(segments):
                if ch > self.u16(ends + 2 * s):
                    continue
                start = self.u16(starts + 2 * s)
                if ch < start:
                    return 0
                delta = self.u16(starts + 2 * segments + 2 * s)
                at = starts + 4 * segments + 2 * s
                offset = self.u16(at)
                if not offset:
                    return (ch + delta) & 0xFFFF
                g = self.u16(at + offset + 2 * (ch - start))
                return (g + delta) & 0xFFFF if g else 0
        raise SystemExit("no usable cmap")

    def advance(self, g):
        return self.u16(self.t["hmtx"] + 4 * min(g, self.metrics - 1))

    def contours(self, g):
        """Lists of (x, y, on curve)."""
        loca, glyf = self.t["loca"], self.t["glyf"]
        if self.long_loca:
            a, z = struct.unpack_from(">II", self.b, loca + 4 * g)
        else:
            a, z = (2 * v for v in struct.unpack_from(">HH", self.b, loca + 2 * g))
        if a == z:
            return []
        p = glyf + a
        count = self.i16(p)
        p += 10
        if count < 0:
            return self.composite(p)
        ends = [self.u16(p + 2 * i) for i in range(count)]
        p += 2 * count
        p += 2 + self.u16(p)
        flags = []
        while len(flags) <= ends[-1]:
            f = self.b[p]
            p += 1
            flags.append(f)
            if f & 8:
                flags += [f] * self.b[p]
                p += 1
        axes = []
        for short, same in ((2, 16), (4, 32)):
            v, out = 0, []
            for f in flags:
                if f & short:
                    v += self.b[p] if f & same else -self.b[p]
                    p += 1
                elif not f & same:
                    v += self.i16(p)
                    p += 2
                out.append(v)
            axes.append(out)
        pts = [(x, y, bool(f & 1)) for x, y, f in zip(*axes, flags)]
        return [pts[s:e + 1] for s, e in zip([0] + [e + 1 for e in ends], ends)]

    def composite(self, p):
        out = []
        while True:
            flags, g = self.u16(p), self.u16(p + 2)
            p += 4
            if not flags & 2 or flags & (8 | 64 | 128):
                raise SystemExit("composite glyph with an unsupported part")
            if flags & 1:
                dx, dy = self.i16(p), self.i16(p + 2)
                p += 4
            else:
                dx, dy = struct.unpack_from(">bb", self.b, p)
                p += 2
            out += [[(x + dx, y + dy, on) for x, y, on in c] for c in self.contours(g)]
            if not flags & 32:
                return out


def segments(points):
    """[start, (x, y) or (cx, cy, x, y), ...], closed, y down."""
    full = []
    for i, (x, y, on) in enumerate(points):
        px, py, pon = points[i - 1]
        if not on and not pon:
            full.append(((x + px) / 2, (y + py) / 2, True))
        full.append((x, y, on))
    first = next(i for i, p in enumerate(full) if p[2])
    full = full[first:] + full[:first + 1]
    out = [(full[0][0], -full[0][1])]
    control = None
    for x, y, on in full[1:]:
        if not on:
            control = (x, -y)
        elif control:
            out.append((*control, x, -y))
            control = None
        else:
            out.append((x, -y))
    return out


def area(c):
    pts = [s[-2:] for s in c]
    return sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(pts, pts[1:] + pts[:1])) / 2


def inside(pt, c):
    x, y = pt
    pts = [s[-2:] for s in c]
    odd = False
    for (ax, ay), (bx, by) in zip(pts, pts[1:] + pts[:1]):
        if (ay > y) != (by > y) and x < (bx - ax) * (y - ay) / (by - ay) + ax:
            odd = not odd
    return odd


def join(outer, hole):
    ends = lambda c: [s[-2:] for s in c]
    _, i, j = min(((a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2, i, j)
                  for i, a in enumerate(ends(outer)) for j, b in enumerate(ends(hole)))
    around = hole[j + 1:] + hole[1:j + 1]
    return outer[:i + 1] + [ends(hole)[j]] + around + [ends(outer)[i]] + outer[i + 1:]


def outlines(font, g):
    cs = [segments(c) for c in font.contours(g)]
    if not cs:
        return []
    sign = 1 if area(max(cs, key=lambda c: abs(area(c)))) > 0 else -1
    solid = [c for c in cs if area(c) * sign > 0]
    for hole in (c for c in cs if area(c) * sign < 0):
        i = next(i for i, c in enumerate(solid) if inside(hole[0], c))
        solid[i] = join(solid[i], hole)
    return solid


def main():
    out = ["// Made by tools/make-phone-font.py from Liberation Sans 2.1.5, Copyright (c) 2010 Google",
           "// Corporation, Copyright (c) 2012 Red Hat, Inc. This data is under the SIL Open Font License",
           "// 1.1, see THIRD_PARTY_NOTICES.txt.",
           "// Per contour: number of steps, start x y, then per step 0 x y (line) or 1 cx cy x y (curve)."]
    for name, path in (("Regular", sys.argv[1]), ("Bold", sys.argv[2])):
        font = Font(path)
        if font.units != 2048:
            raise SystemExit("unexpected units")
        data, table = [], []
        for ch in CHARS:
            g = font.glyph_id(ord(ch))
            if not g:
                raise SystemExit("missing " + ch)
            contours = outlines(font, g)
            table.append(f"    {{0x{ord(ch):04X}, {font.advance(g)}, {len(contours)}, {len(data)}}},")
            for c in contours:
                data += [len(c) - 1, *c[0]]
                for s in c[1:]:
                    data += [0 if len(s) == 2 else 1, *s]
        out.append(f"constexpr std::int16_t k{name}Steps[]{{")
        line = "   "
        for v in data:
            word = f" {round(v)},"
            if len(line) + len(word) > 100:
                out.append(line)
                line = "   "
            line += word
        out += [line, "};", f"constexpr FontGlyph k{name}Glyphs[]{{", *table, "};"]
    target = pathlib.Path(__file__).parent.parent / "src" / "phone" / "font_data.inc"
    target.write_text("\n".join(out) + "\n", encoding="utf-8", newline="\n")
    print(target, target.stat().st_size, "bytes")


main()
