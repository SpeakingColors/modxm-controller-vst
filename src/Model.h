// The MODX M sound model: pure C++ (no JUCE). All parameters, effects and names come from data/*.tsv, which tools/gen_data.py
// makes from the Yamaha MODX M Data List. Nothing here talks to a device.
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace mx
{
using Bytes = std::vector<uint8_t>;
inline std::vector<std::string> split(const std::string& s, char c) { std::vector<std::string> o; size_t a = 0; for (;;) { const size_t b = s.find(c, a); o.push_back(s.substr(a, b == std::string::npos ? b : b - a)); if (b == std::string::npos) return o; a = b + 1; } }
inline int toInt(const std::string& s, int def = 0) { char* e = nullptr; const long v = std::strtol(s.c_str(), &e, 10); return e == s.c_str() ? def : int(v); }

struct Param
{
    int block = 0, off = 0, size = 2, lo = 0, hi = 127, def = 0, id = 0; std::vector<int> extra; std::string name, fmt, note;
    bool reserved() const { return name.find("eserved") != std::string::npos; }
    int clamp(int v) const { for (int e : extra) if (v == e) return v; return std::clamp(v, lo, hi); }
    bool isSwitch() const { return lo == 0 && hi == 1 && extra.empty(); }
};
// Which copy of a block: part, unit (element, drum key, operator, oscillator, filter, knob, controller box), lane, sequence or scene
struct Idx { uint8_t p = 0, u = 0, l = 0, m = 0; bool operator==(const Idx& o) const { return p == o.p && u == o.u && l == o.l && m == o.m; } };
struct Block
{
    std::string key; std::string t[3]; int size = 0; std::vector<int> params;
    uint32_t addr(const Idx& i) const
    {
        uint32_t a = 0;
        for (int k = 0; k < 3; ++k)
        {
            const char h = t[k][0], g = t[k][1]; int v;
            if (h == g && h >= 'a' && !std::isxdigit(h)) v = i.u; else if ((h == 'e' && g == 'e') || (h == 'b' && g == 'b')) v = i.u; else v = nib(h, i) << 4 | nib(g, i);
            a = a << 7 | uint32_t(v & 127);
        }
        return a;
    }
    bool perPart() const { return t[0].size() == 2 && t[0][1] == 'p'; }
private:
    static int nib(char c, const Idx& i)
    {
        if (c >= '0' && c <= '9') return c - '0'; if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        switch (c) { case 'p': return i.p; case 'L': return i.l; case 'm': case 'c': case 's': return i.m; default: return i.u; }   // o, f, k, n
    }
};
struct FxParam { int no = 0, lo = 0, hi = 127; std::string name, fmt; };
struct FxType { int code = 0; std::string cat, name, use; bool sidechain = false; std::vector<FxParam> params; std::vector<std::string> presets; };
struct Named { std::string name, cat, sub, extra; };

class Data
{
public:
    std::vector<Block> blocks; std::vector<Param> params; std::vector<FxType> fx; std::map<std::string, int> blockByKey;
    std::map<std::string, std::map<int, std::pair<std::string, std::string>>> lists; std::map<int, std::pair<int, std::vector<std::string>>> tables;
    mutable std::unordered_map<uint32_t, int> index;   // address to block, built by makeIndex()
    std::vector<Named> perfs, waves, arps; std::vector<std::pair<std::string, std::vector<std::string>>> cats;
    bool load(const std::string& b, const std::string& p, const std::string& l, const std::string& f, const std::string& t, const std::string& n)
    {
        each(b, 3, [&](auto& r) { Block x; x.key = r[0]; const auto a = split(r[1], ' '); if (a.size() != 3) return; for (int i = 0; i < 3; ++i) x.t[i] = a[size_t(i)]; x.size = toInt(r[2]); blockByKey[x.key] = int(blocks.size()); blocks.push_back(x); });
        each(p, 9, [&](auto& r)
        {
            const auto it = blockByKey.find(r[0]); if (it == blockByKey.end()) return; Param x; x.block = it->second; x.off = toInt(r[1]); x.size = toInt(r[2]); x.lo = toInt(r[3]); x.hi = toInt(r[4]);
            if (r[5] != "-") for (auto& e : split(r[5], ',')) x.extra.push_back(toInt(e)); x.def = toInt(r[6]); x.name = r[7]; x.fmt = r[8]; if (r.size() > 9) x.note = r[9];
            x.id = int(params.size()); blocks[size_t(x.block)].params.push_back(x.id); params.push_back(x);
        });
        each(l, 4, [&](auto& r) { if (r[0] == "cat") cats.push_back({ r[2], split(r[3], '|') }); else lists[r[0]][toInt(r[1])] = { r[2], r[3] }; });
        each(f, 2, [&](auto& r)
        {
            if (r[0] == "T" && r.size() > 5) { FxType x; x.code = toInt(r[1]); x.cat = r[2]; x.name = r[3]; x.use = r[4]; x.sidechain = r[5] == "1"; fx.push_back(x); }
            else if (r[0] == "P" && r.size() > 5 && !fx.empty()) fx.back().params.push_back({ toInt(r[1]), toInt(r[3]), toInt(r[4]), r[2], r[5] });
            else if (r[0] == "S" && !fx.empty()) fx.back().presets = split(r[1], '|');
        });
        each(t, 3, [&](auto& r) { tables[toInt(r[0])] = { toInt(r[1]), split(r[2], '|') }; });
        each(n, 5, [&](auto& r) { Named x { r[2], r[3], r[4], r.size() > 7 ? r[5] + "  " + r[6] + " bar  " + r[7] + " bpm" : std::string() }; (r[0] == "perf" ? perfs : r[0] == "wave" ? waves : arps).push_back(x); });
        return blocks.size() > 70 && params.size() > 1800 && fx.size() > 90 && tables.size() > 60;
    }
    int find(const std::string& key, int off) const { const auto it = blockByKey.find(key); if (it == blockByKey.end()) return -1; for (int i : blocks[size_t(it->second)].params) if (params[size_t(i)].off == off) return i; return -1; }
    int find(const std::string& key, const std::string& name) const { const auto it = blockByKey.find(key); if (it == blockByKey.end()) return -1; for (int i : blocks[size_t(it->second)].params) if (params[size_t(i)].name == name) return i; return -1; }
    const FxType* fxType(int code, char slot) const   // slot: R reverb, V variation, A insertion A, B insertion B, D audio in, O rotary, M master
    { for (auto& t : fx) if (t.code == code && t.use.find(slot) != std::string::npos) return &t; return nullptr; }

    // Text shown for a value, written the way the synth's own screen counts (offsets, notes, tables)
    std::string text(const std::string& fmt, int v, int lo = 0, int hi = 127) const
    {
        char b[64]; const auto f = [&](const char* s, auto... a) { std::snprintf(b, sizeof b, s, a...); return std::string(b); };
        if (fmt.empty()) return std::to_string(v); const char k = fmt[0]; const std::string a = fmt.size() > 2 ? fmt.substr(2) : std::string();
        if (k == 'E')
        {
            const auto e = split(a, '|'); double star = 0;
            for (auto& x : e) { const auto q = x.find('='); if (q != std::string::npos && q > 0 && std::isdigit(x[0]) && x.find_first_not_of("0123456789") == q) { if (toInt(x) == v) return x.substr(q + 1); } else if (x[0] == '*') star = x.size() > 1 ? std::atof(x.c_str() + 1) : 1.0; }
            if (star > 0) return star == 1.0 ? std::to_string(v) : f("%.1f", v * star);
            const int i = v - lo; if (i >= 0 && size_t(i) < e.size() && !(std::isdigit(e[size_t(i)][0]) && e[size_t(i)].find('=') != std::string::npos)) return e[size_t(i)]; return std::to_string(v);
        }
        if (k == 'N')
        {
            const auto e = split(a, ':'); const double base = std::atof(e[0].c_str()), st = e.size() > 1 ? std::atof(e[1].c_str()) : 1.0, x = base + st * (v - lo); const std::string u = e.size() > 2 && !e[2].empty() ? " " + e[2] : "";
            const int dec = st == std::floor(st) && base == std::floor(base) ? 0 : std::abs(x) >= 1000 || st >= 0.8 ? 0 : st >= 0.09 ? 1 : 2; const bool sign = base < 0 && x >= (dec == 0 ? 0.5 : dec == 1 ? 0.05 : 0.005);
            return f("%s%.*f", sign ? "+" : "", dec, std::abs(x) < (dec == 0 ? 0.5 : dec == 1 ? 0.05 : 0.005) ? 0.0 : x) + (u == " %" ? "%" : u);
        }
        if (k == 'P') return v == 64 ? "C" : v < 64 ? "L" + std::to_string(64 - v) : "R" + std::to_string(v - 64);
        if (k == 'K') return note(v);
        if (k == 'T') { const auto it = tables.find(toInt(a)); if (it != tables.end()) { const int i = v - it->second.first; if (i >= 0 && size_t(i) < it->second.second.size()) return it->second.second[size_t(i)]; } return std::to_string(v); }
        if (k == 'D') { const auto it = lists.find(a); if (it != lists.end()) { const auto j = it->second.find(v); if (j != it->second.end()) return j->second.second.empty() ? j->second.first : j->second.second; } return std::to_string(v); }
        if (k == 'F')
        {
            const auto e = split(a, ':'); const double x = hi > lo ? double(v - lo) / (hi - lo) : 0.0;
            if ((e[0] == "hz" || e[0] == "time") && e.size() > 2)
            {
                const double y = std::atof(e[1].c_str()) * std::pow(std::atof(e[2].c_str()) / std::atof(e[1].c_str()), x);
                if (e[0] == "hz") return y >= 1000 ? f("%.2f kHz", y / 1000) : f(y < 100 ? "%.1f Hz" : "%.0f Hz", y);
                return y >= 1000 ? f("%.2f s", y / 1000) : f(y < 10 ? "%.1f ms" : "%.0f ms", y);
            }
            if (e[0] == "drywet") return v == 64 ? "D=W" : v < 64 ? "D" + std::to_string(64 - v) + ">W" : "D<W" + std::to_string(v - 64);
            if (e[0] == "bal" && e.size() > 2) { const int mid = (lo + hi + 1) / 2; return v == mid ? e[1] + "=" + e[2] : v < mid ? e[1] + std::to_string(mid - v) + ">" + e[2] : e[1] + "<" + e[2] + std::to_string(v - mid); }
            if (e[0] == "qexp" && e.size() > 3) { if (v == lo) return e[1]; const double y = std::atof(e[2].c_str()) * std::pow(std::atof(e[3].c_str()) / std::atof(e[2].c_str()), double(v - lo - 1) / (hi - lo - 1)); return f("%.2f", y); }
            if (e[0] == "flt") { static const char* n[] = { "LPF24D", "LPF24A", "LPF18", "LPF18s", "LPF12+HPF12", "LPF6+HPF12", "HPF24D", "HPF12", "BPF12D", "BPFw", "BPF6", "BEF12", "BEF6", "Dual LPF", "Dual HPF", "Dual BPF", "Dual BEF", "LPF12+BPF6", "Thru" }; return filterName(v, n); }
            if (e[0] == "arp") return v == 0 ? "Off" : v >= 1 && size_t(v) <= arps.size() && v < 10240 ? arps[size_t(v - 1)].name : "User " + std::to_string(v);
            if (e[0] == "cat") return size_t(v) < cats.size() ? cats[size_t(v)].first : "No Assign";
            if (e[0] == "bits") { std::string s; for (int i = 0; i < 4; ++i) if (v >> i & 1) s += char('A' + i); return s.empty() ? "Off" : s; }
            if (e[0] == "pw") return f("%.1f%%", 1.0 + 98.0 * x);
            if (e[0] == "ringfm") return v == 256 ? "0" : v < 256 ? "Ring " + std::to_string(256 - v) : "FM " + std::to_string(v - 256);
            if (e[0] == "fmkey") return note(v + 21);   // A-1 to C8
            if (e[0] == "tune") { static const char* n[] = { "Equal", "Pure Major", "Pure Minor", "Werckmeister", "Kirnberger", "Vallotti&Y", "1/4 Shift", "1/4 Tone", "1/8 Tone", "Indian", "Arabic 1", "Arabic 2", "Arabic 3" }; return v < 13 ? n[v] : v < 21 ? "User " + std::to_string(v - 12) : "Lib " + std::to_string((v - 21) / 8 + 1) + "-" + std::to_string((v - 21) % 8 + 1); }
        }
        return std::to_string(v);
    }
    static std::string note(int n) { static const char* s[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; n = std::clamp(n, 0, 127); return s[n % 12] + std::to_string(n / 12 - 2); }
    std::string subCategory(int main, int sub) const { if (size_t(main) >= cats.size()) return "--"; const auto& s = cats[size_t(main)].second; return size_t(sub) < s.size() ? s[size_t(sub)] : "--"; }
private:
    // Types 0 to 21 hold 19 names; the Data List prints the names in this order, the last codes are read as Thru
    static std::string filterName(int v, const char* const* n) { return v < 18 ? n[v] : "Thru"; }
    template <class F> static void each(const std::string& s, size_t cols, F f) { size_t a = 0; while (a < s.size()) { size_t b = s.find('\n', a); if (b == std::string::npos) b = s.size(); size_t e = b; if (e > a && s[e - 1] == '\r') --e; if (e > a) { const auto r = split(s.substr(a, e - a), '\t'); if (r.size() >= cols) f(r); } a = b + 1; } }
};

struct Ref { int param = -1; Idx i; bool ok() const { return param >= 0; } bool operator==(const Ref& o) const { return param == o.param && i == o.i; } };
enum class Engine { None, AWM2, Drum, FMX, ANX };
inline const char* engineName(Engine e) { static const char* n[] = { "", "AWM2", "DRUM", "FM-X", "AN-X" }; return n[int(e)]; }

// ----- messages -----
constexpr uint8_t kModel = 0x0D;
inline uint8_t check(const uint8_t* d, size_t n) { unsigned s = 0; for (size_t i = 0; i < n; ++i) s += d[i]; return uint8_t((128 - (s & 127)) & 127); }
inline Bytes request(int dev, uint32_t a3, int off, bool bulk) { return { 0xF0, 0x43, uint8_t((bulk ? 0x20 : 0x30) | (dev & 15)), 0x7F, 0x1C, kModel, uint8_t(a3 >> 14 & 127), uint8_t(a3 >> 7 & 127), uint8_t(a3 & 127), uint8_t(off & 127), 0xF7 }; }
inline Bytes change(int dev, uint32_t a3, int off, const uint8_t* d, int n) { Bytes m { 0xF0, 0x43, uint8_t(0x10 | (dev & 15)), 0x7F, 0x1C, kModel, uint8_t(a3 >> 14 & 127), uint8_t(a3 >> 7 & 127), uint8_t(a3 & 127), uint8_t(off & 127) }; m.insert(m.end(), d, d + n); m.push_back(0xF7); return m; }
// The byte count of a bulk message. Yamaha's list does not say what it counts. A real Montage answers with "00 04" for a header without data,
// so model and address are in it: here 1 + 4 bytes. When the synth answers, its own way is taken over. 0.3.2 and older wrote files that count the data only.
struct Count { static constexpr int usual = 5; std::atomic<int> extra { usual }; };
inline Count& counting() { static Count c; return c; }
inline Bytes bulk(int dev, uint32_t a4, const Bytes& data)   // a4: all four address bytes
{
    const size_t n = data.size() + size_t(counting().extra.load()); Bytes m { 0xF0, 0x43, uint8_t(dev & 15), 0x7F, 0x1C, uint8_t(n >> 7 & 127), uint8_t(n & 127), kModel, uint8_t(a4 >> 21 & 127), uint8_t(a4 >> 14 & 127), uint8_t(a4 >> 7 & 127), uint8_t(a4 & 127) };
    m.insert(m.end(), data.begin(), data.end()); m.push_back(check(m.data() + 7, m.size() - 7)); m.push_back(0xF7); return m;
}
inline Bytes identityRequest() { return { 0xF0, 0x7E, 0x7F, 0x06, 0x01, 0xF7 }; }
struct Msg { enum Kind { Other, Change, Bulk, Identity } kind = Other; int dev = 0; uint32_t addr = 0; const uint8_t* data = nullptr; size_t n = 0; bool ok = false; int model = 0, extra = 0; };   // addr: four 7 bit bytes
inline Msg parse(const uint8_t* m, size_t n)
{
    Msg r; if (n < 6 || m[0] != 0xF0 || m[n - 1] != 0xF7) return r; for (size_t i = 1; i + 1 < n; ++i) if (m[i] > 127) return r;
    if (n == 15 && m[1] == 0x7E && m[3] == 6 && m[4] == 2 && m[5] == 0x43) { if (m[6] == 0 && m[7] == 0x41 && m[9] == 6 && m[8] >= 0x6E && m[8] <= 0x70) { r.kind = Msg::Identity; r.model = m[8] - 0x6E + 6; r.ok = true; } return r; }
    if (n < 11 || m[1] != 0x43 || m[3] != 0x7F || m[4] != 0x1C) return r; r.dev = m[2] & 15; const int k = m[2] >> 4;
    const auto ad = [&](size_t a) { return uint32_t(m[a]) << 21 | uint32_t(m[a + 1]) << 14 | uint32_t(m[a + 2]) << 7 | m[a + 3]; };
    if (k == 1 && m[5] == kModel && n > 11) { r.kind = Msg::Change; r.addr = ad(6); r.data = m + 10; r.n = n - 11; r.ok = true; }
    else if (k == 0 && n >= 14 && m[7] == kModel) { r.kind = Msg::Bulk; r.addr = ad(8); r.data = m + 12; r.n = n - 14; r.extra = (m[5] << 7 | m[6]) - int(r.n & 0x3FFF); r.ok = check(m + 7, n - 9) == m[n - 2] && (r.extra == 0 || r.extra == 4 || r.extra == 5); }
    return r;
}
inline uint32_t addr4(int a, int b, int c, int d) { return uint32_t(a) << 21 | uint32_t(b) << 14 | uint32_t(c) << 7 | uint32_t(d); }
constexpr int kHeader = 0x04, kFooter = 0x05;

// One performance: the bytes of every block the synth sent. Blocks that never arrived read as the printed defaults.
class Perf
{
public:
    explicit Perf(const Data& data) : d(&data) {}
    using Mem_t = std::map<uint32_t, Bytes>;
    std::map<uint32_t, Bytes> mem;   // key: first three address bytes
    void clear() { mem.clear(); }
    const Param& par(int i) const { return d->params[size_t(i)]; }
    uint32_t addr(const Ref& r) const { return d->blocks[size_t(par(r.param).block)].addr(r.i); }
    bool known(const Ref& r) const { return r.ok() && mem.count(addr(r)) > 0; }
    int get(const Ref& r) const
    {
        if (!r.ok()) return 0; const auto& p = par(r.param); const auto it = mem.find(addr(r)); if (it == mem.end() || it->second.size() < size_t(p.off + p.size)) return p.def;
        const auto* b = &it->second[size_t(p.off)]; return p.size == 1 ? b[0] : b[0] << 7 | b[1];
    }
    void set(const Ref& r, int v)
    {
        const auto& p = par(r.param); auto& b = block(addr(r), p.block); if (b.size() < size_t(p.off + p.size)) return;
        if (p.size == 1) b[size_t(p.off)] = uint8_t(v & 127); else { b[size_t(p.off)] = uint8_t(v >> 7 & 127); b[size_t(p.off) + 1] = uint8_t(v & 127); }
    }
    Bytes changeFor(int dev, const Ref& r) const { const auto& p = par(r.param); const int v = get(r); const uint8_t b[2] = { uint8_t(p.size == 1 ? v & 127 : v >> 7 & 127), uint8_t(v & 127) }; return change(dev, addr(r), p.off, b, p.size); }
    std::string str(const std::string& key, const Idx& i, int n = 20) const { const auto it = d->blockByKey.find(key); if (it == d->blockByKey.end()) return {}; const auto m = mem.find(d->blocks[size_t(it->second)].addr(i)); if (m == mem.end()) return {}; std::string s; for (int k = 0; k < n && size_t(k) < m->second.size(); ++k) { const char c = char(m->second[size_t(k)]); s += c >= 32 && c < 127 ? c : ' '; } while (!s.empty() && s.back() == ' ') s.pop_back(); return s; }
    // Bytes from the synth. Returns false for an address this model does not know.
    bool write(uint32_t a4, const uint8_t* data, size_t n)
    {
        const uint32_t a = a4 >> 7; const size_t off = a4 & 127; const int bi = blockAt(a); if (bi < 0) return false; if (isFile(a)) { if (n < 8) return true; mem.erase(a); add(mem, a4, data, n); return true; } const auto& B = d->blocks[size_t(bi)];
        if (off == 0 && int(n) >= std::max(1, B.size)) { mem[a].assign(data, data + n); return true; }   // a whole block
        auto& b = block(a, bi); if (b.size() < off + n) return false; std::copy(data, data + n, b.begin() + long(off)); return true;
    }
    Engine engine(int p) const
    {
        const auto has = [&](int hi, int mid) { const uint32_t a = uint32_t(hi | p) << 14 | uint32_t(mid) << 7; const auto it = mem.lower_bound(a); return it != mem.end() && it->first < a + 128; };
        if (has(0x20, 0x10)) return Engine::Drum; if (has(0x20, 0)) return Engine::AWM2; if (has(0x30, 0)) return Engine::FMX; if (has(0x40, 0)) return Engine::ANX; return Engine::None;
    }
    // Every address known to the model, for finding what an incoming message is about
    int blockAt(uint32_t a) const { build(); const auto it = index().find(a); return it == index().end() ? -1 : it->second; }
    // Whole performance as a dump, header and footer pointing at "to" (0x0400xxxx style low three bytes: kind, number)
    std::vector<Bytes> dump(int dev, int b, int c, int e) const { std::vector<Bytes> o; o.push_back(bulk(dev, addr4(kHeader, b, c, e), {})); for (auto& m : mem) if (isFile(m.first)) { for (auto& p : pieces(m.second)) o.push_back(bulk(dev, m.first << 7 | uint32_t(p.first), p.second)); } else if (isPerf(m.first)) o.push_back(bulk(dev, m.first << 7, m.second)); o.push_back(bulk(dev, addr4(kFooter, b, c, e), {})); return o; }
    // One part of this performance as a dump for part "to" of the edit buffer
    std::vector<Bytes> partDump(int dev, int from, int to) const
    {
        std::vector<Bytes> o; o.push_back(bulk(dev, addr4(kHeader, 4, 1, to), {}));
        for (auto& m : mem) if (partOf(m.first) == from) o.push_back(bulk(dev, ((m.first & ~(15u << 14)) | uint32_t(to) << 14) << 7, m.second));
        o.push_back(bulk(dev, addr4(kFooter, 4, 1, to), {})); return o;
    }
    // The Smart Morph files have no printed size and may come in several messages with one address: every piece is kept as it came,
    // framed as length (3 bytes), last address byte, data.
    static bool isFile(uint32_t a) { return a == addr4(0, 6, 0, 0x10) || a == addr4(0, 6, 0, 0x11) || a == addr4(0, 6, 0, 0x20) || a == addr4(0, 6, 0, 0x21); }
    static void add(std::map<uint32_t, Bytes>& to, uint32_t a4, const uint8_t* data, size_t n) { const uint32_t a = a4 >> 7; if (!isFile(a)) { to[a] = Bytes(data, data + n); return; } auto& b = to[a]; if (b.size() + n > (1u << 20)) return; b.push_back(uint8_t(n >> 14 & 127)); b.push_back(uint8_t(n >> 7 & 127)); b.push_back(uint8_t(n & 127)); b.push_back(uint8_t(a4 & 127)); b.insert(b.end(), data, data + n); }
    static std::vector<std::pair<int, Bytes>> pieces(const Bytes& b) { std::vector<std::pair<int, Bytes>> o; size_t i = 0; while (i + 4 <= b.size()) { const size_t n = size_t(b[i]) << 14 | size_t(b[i + 1]) << 7 | b[i + 2]; if (i + 4 + n > b.size()) break; o.push_back({ b[i + 3], Bytes(b.begin() + long(i + 4), b.begin() + long(i + 4 + n)) }); i += 4 + n; } return o; }
    static int partOf(uint32_t a) { const int hi = int(a >> 14); return hi >= 0x10 && hi < 0x80 && (hi >> 4) != 5 && (hi >> 4) != 6 ? hi & 15 : -1; }
    static bool isPerf(uint32_t a) { const int hi = int(a >> 14); return hi == 6 || partOf(a) >= 0 || a == 127u; }   // 00 00 7F is the format version that belongs to a performance dump
    void copyPart(const Perf& src, int from, int to)
    {
        for (auto it = mem.begin(); it != mem.end();) if (partOf(it->first) == to) it = mem.erase(it); else ++it;
        std::map<uint32_t, Bytes> add; for (auto& m : src.mem) if (partOf(m.first) == from) add[(m.first & ~(15u << 14)) | uint32_t(to) << 14] = m.second; for (auto& a : add) mem[a.first] = a.second;
    }
    const Data& data() const { return *d; }
private:
    Bytes& block(uint32_t a, int bi)
    {
        auto it = mem.find(a); if (it != mem.end()) return it->second; const auto& B = d->blocks[size_t(bi)]; Bytes b(size_t(std::max(1, B.size)), 0);
        for (int i : B.params) { const auto& p = d->params[size_t(i)]; if (p.size == 1) b[size_t(p.off)] = uint8_t(p.def & 127); else { b[size_t(p.off)] = uint8_t(p.def >> 7 & 127); b[size_t(p.off) + 1] = uint8_t(p.def & 127); } } return mem[a] = b;
    }
    std::unordered_map<uint32_t, int>& index() const { return d->index; }
    void build() const
    {
        if (!d->index.empty()) return;
        for (size_t k = 0; k < d->blocks.size(); ++k)
        {
            const auto& b = d->blocks[k]; const std::string s = b.t[0] + b.t[1] + b.t[2]; const bool p = b.t[0].find('p') != std::string::npos || b.t[1].find('p') != std::string::npos, l = s.find('L') != std::string::npos, m = b.t[2] == "Lm" || b.t[2] == "0m" || b.t[2] == "0c" || b.t[2] == "0s";
            int u = 1; const auto& c = b.t[2]; if (c == "ee") u = 128; else if (c == "kk") u = 73; else if (c == "bb") u = b.key == "pbox" ? 33 : 32; else if (c == "nn") u = 32; else if (c == "0o") u = b.t[0] == "4p" ? 3 : 8; else if (c == "0f") u = 2; else if (c == "0k" || c == "0n") u = 8;
            for (int ip = 0; ip < (p ? 16 : 1); ++ip) for (int iu = 0; iu < u; ++iu) for (int il = 0; il < (l ? 4 : 1); ++il) for (int im = 0; im < (m ? (c == "0s" ? 16 : 8) : 1); ++im) d->index[b.addr({ uint8_t(ip), uint8_t(iu), uint8_t(il), uint8_t(im) })] = int(k);
        }
    }
    const Data* d;
};
}
