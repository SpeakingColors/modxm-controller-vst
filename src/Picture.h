// The picture of a learned Smart Morph map. The synth sends it inside the sound as a PNG file; how its eight bit bytes are folded into
// seven bit MIDI bytes is not printed, so the usual ways are tried and only one that gives a real PNG is believed. Nothing is guessed.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>
namespace mx
{
struct Picture { int w = 0, h = 0; std::vector<uint32_t> px; bool ok() const { return w > 0; } };
class PngReader
{
    using B = std::vector<uint8_t>;
    struct Bits { const B& d; size_t p = 0; uint32_t b = 0; int n = 0; bool bad = false; int get(int k) { while (n < k) { if (p >= d.size()) { bad = true; return 0; } b |= uint32_t(d[p++]) << n; n += 8; } const int v = int(b & ((1u << k) - 1)); b >>= k; n -= k; return v; } };
    struct Tree { std::array<int, 16> count {}; std::vector<int> sym; void make(const std::vector<int>& len) { count.fill(0); for (int l : len) ++count[size_t(l)]; count[0] = 0; std::array<int, 17> at {}; for (size_t i = 1; i < 16; ++i) at[i + 1] = at[i] + count[i]; sym.assign(len.size(), 0); for (size_t i = 0; i < len.size(); ++i) if (len[i]) sym[size_t(at[size_t(len[i])]++)] = int(i); }
        int read(Bits& s) const { int code = 0, first = 0, idx = 0; for (size_t l = 1; l < 16; ++l) { code |= s.get(1); if (s.bad) return -1; const int c = count[l]; if (code - first < c) return sym[size_t(idx + code - first)]; idx += c; first = (first + c) << 1; code <<= 1; } s.bad = true; return -1; } };
    static bool inflate(const B& in, B& out, size_t most)
    {
        if (in.size() < 6 || (in[0] & 15) != 8) return false; Bits s { in, 2 }; bool last = false;
        while (!last)
        {
            last = s.get(1) != 0; const int kind = s.get(2); if (s.bad || kind == 3) return false;
            if (kind == 0) { s.b = 0; s.n = 0; if (s.p + 4 > in.size()) return false; const size_t n = size_t(in[s.p]) | size_t(in[s.p + 1]) << 8; s.p += 4; if (s.p + n > in.size() || out.size() + n > most) return false; out.insert(out.end(), in.begin() + long(s.p), in.begin() + long(s.p + n)); s.p += n; continue; }
            Tree lit, dist; std::vector<int> l;
            if (kind == 1) { l.assign(288, 8); for (size_t i = 144; i < 256; ++i) l[i] = 9; for (size_t i = 256; i < 280; ++i) l[i] = 7; lit.make(l); dist.make(std::vector<int>(30, 5)); }
            else
            {
                const int a = s.get(5) + 257, b = s.get(5) + 1, c = s.get(4) + 4; static const size_t order[] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 }; std::vector<int> cl(19, 0); for (int i = 0; i < c; ++i) cl[order[i]] = s.get(3); Tree t; t.make(cl);
                while (int(l.size()) < a + b) { const int y = t.read(s); if (s.bad) return false; if (y < 16) l.push_back(y); else { int v = 0, n; if (y == 16) { if (l.empty()) return false; v = l.back(); n = 3 + s.get(2); } else n = y == 17 ? 3 + s.get(3) : 11 + s.get(7); while (n-- > 0) l.push_back(v); } } if (int(l.size()) != a + b) return false;
                lit.make({ l.begin(), l.begin() + a }); dist.make({ l.begin() + a, l.end() });
            }
            static const int lb[] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 }, le[] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 }, db[] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 }, de[] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };
            for (;;) { const int y = lit.read(s); if (s.bad || out.size() > most) return false; if (y < 256) { out.push_back(uint8_t(y)); continue; } if (y == 256) break; if (y > 285) return false; const int n = lb[y - 257] + s.get(le[y - 257]), q = dist.read(s); if (s.bad || q > 29) return false; const size_t far = size_t(db[q] + s.get(de[q])); if (s.bad || far > out.size() || out.size() + size_t(n) > most) return false; for (int i = 0; i < n; ++i) out.push_back(out[out.size() - far]); }
        }
        return true;
    }
public:
    static Picture png(const B& f, size_t at = 0)
    {
        Picture r; static const uint8_t sig[] = { 0x89, 'P', 'N', 'G', 13, 10, 26, 10 }; if (f.size() < at + 33) return r; for (size_t i = 0; i < 8; ++i) if (f[at + i] != sig[i]) return r; size_t p = at + 8; int w = 0, h = 0, depth = 0, kind = -1; B z, pal;
        const auto u32 = [&](size_t i) { return size_t(f[i]) << 24 | size_t(f[i + 1]) << 16 | size_t(f[i + 2]) << 8 | f[i + 3]; };
        while (p + 12 <= f.size()) { const size_t n = u32(p); const std::string t(f.begin() + long(p + 4), f.begin() + long(p + 8)); if (n > f.size() || p + 12 + n > f.size()) break; const size_t q = p + 8; if (t == "IHDR" && n >= 13) { if (u32(q) > 512 || u32(q + 4) > 512) return r; w = int(u32(q)); h = int(u32(q + 4)); depth = f[q + 8]; kind = f[q + 9]; if (f[q + 12]) return r; } else if (t == "PLTE") pal.assign(f.begin() + long(q), f.begin() + long(q + n)); else if (t == "IDAT") z.insert(z.end(), f.begin() + long(q), f.begin() + long(q + n)); else if (t == "IEND") break; p += 12 + n; }
        const int ch = kind == 0 || kind == 3 ? 1 : kind == 2 ? 3 : kind == 4 ? 2 : kind == 6 ? 4 : 0; if (w < 1 || h < 1 || !ch || (depth != 8 && !(ch == 1 && (depth == 1 || depth == 2 || depth == 4)))) return r;
        const size_t line = (size_t(w) * size_t(ch * depth) + 7) / 8, bpp = size_t(std::max(1, ch * depth / 8)); B o; if (!inflate(z, o, (line + 1) * size_t(h)) || o.size() < (line + 1) * size_t(h)) return r;
        for (size_t y = 0; y < size_t(h); ++y) { uint8_t* c = &o[y * (line + 1) + 1]; const uint8_t* u = y ? c - line - 1 : nullptr; const int k = c[-1]; if (k > 4) return r; for (size_t x = 0; x < line; ++x) { const int a = x >= bpp ? c[x - bpp] : 0, b = u ? u[x] : 0, e = u && x >= bpp ? u[x - bpp] : 0, g = a + b - e, pa = std::abs(g - a), pb = std::abs(g - b), pc = std::abs(g - e); c[x] = uint8_t(c[x] + (k == 1 ? a : k == 2 ? b : k == 3 ? (a + b) / 2 : k == 4 ? pa <= pb && pa <= pc ? a : pb <= pc ? b : e : 0)); } }
        r.px.resize(size_t(w) * size_t(h)); for (size_t y = 0; y < size_t(h); ++y) for (size_t x = 0; x < size_t(w); ++x) { const uint8_t* c = &o[y * (line + 1) + 1]; uint32_t R, G, Bl; if (kind == 3 || kind == 0) { const int per = 8 / depth; int v = c[x / size_t(per)] >> ((per - 1 - int(x) % per) * depth) & ((1 << depth) - 1); if (kind == 3) { if (size_t(v) * 3 + 2 >= pal.size()) return {}; R = pal[size_t(v) * 3]; G = pal[size_t(v) * 3 + 1]; Bl = pal[size_t(v) * 3 + 2]; } else R = G = Bl = uint32_t(v * 255 / ((1 << depth) - 1)); } else { c += x * size_t(ch); R = c[0]; G = ch > 2 ? c[1] : c[0]; Bl = ch > 2 ? c[2] : c[0]; } r.px[y * size_t(w) + x] = 0xFF000000u | R << 16 | G << 8 | Bl; }
        r.w = w; r.h = h; return r;
    }
    // pieces: the data of each message that carried a part of the file
    static Picture fromMidi(const std::vector<B>& pieces)
    {
        size_t shortest = SIZE_MAX; for (auto& p : pieces) shortest = std::min(shortest, p.size()); if (pieces.empty()) return {};
        for (size_t skip = 0; skip < std::min<size_t>(32, shortest); ++skip) for (int way = 0; way < 4; ++way) for (int join = 0; join < 2; ++join)
        {
            if (join && pieces.size() < 2) continue; B f; const auto open = [&](const uint8_t* d, size_t n)
            { if (way < 2) for (size_t i = 0; i < n; i += 8) for (size_t k = 1; k < 8 && i + k < n; ++k) f.push_back(uint8_t(d[i + k] | (d[i] >> (way ? k - 1 : 7 - k) & 1) << 7)); else for (size_t i = 0; i + 1 < n; i += 2) f.push_back(uint8_t(way == 2 ? d[i] << 4 | (d[i + 1] & 15) : d[i + 1] << 4 | (d[i] & 15))); };
            if (join) { B all; for (auto& p : pieces) all.insert(all.end(), p.begin() + long(skip), p.end()); open(all.data(), all.size()); } else for (auto& p : pieces) open(p.data() + skip, p.size() - skip);
            if (f.size() > 8 && f[0] == 0x89 && f[1] == 'P') { auto r = png(f); if (r.ok()) return r; }
        }
        return {};
    }
};
}
