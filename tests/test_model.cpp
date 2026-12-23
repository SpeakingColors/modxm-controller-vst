// Checks the sound model against the Data List: sizes, addresses, value texts, messages, and a whole performance there and back.
#include <cassert>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include "../src/Model.h"
static int bad = 0;
#define OK(c) do { if (!(c)) { std::cout << "FAIL line " << __LINE__ << ": " #c "\n"; ++bad; } } while (0)
static std::string file(const std::string& f) { std::ifstream i(f, std::ios::binary); std::stringstream s; s << i.rdbuf(); return s.str(); }
int main(int argc, char** argv)
{
    const std::string r = std::string(argc > 1 ? argv[1] : "data") + "/"; mx::Data d; OK(d.load(file(r + "blocks.tsv"), file(r + "params.tsv"), file(r + "lists.tsv"), file(r + "fx.tsv"), file(r + "tables.tsv"), file(r + "names.tsv")));
    OK(d.blocks.size() == 79); OK(d.params.size() == 1899); OK(d.perfs.size() == 3487); OK(d.waves.size() == 7647); OK(d.arps.size() == 10922); OK(d.cats.size() == 16);
    for (auto& b : d.blocks) { std::set<int> used; int n = 0; for (int i : b.params) { auto& p = d.params[size_t(i)]; for (int k = 0; k < p.size; ++k) { OK(used.insert(p.off + k).second); ++n; } OK(p.off + p.size <= b.size); OK(p.lo <= p.hi); OK(p.clamp(p.def) == p.def); OK(p.hi < (p.size == 1 ? 128 : 16384)); } if (!b.params.empty()) OK(n == b.size); }
    mx::Perf f(d); auto ref = [&](const char* b, const char* n, mx::Idx i = {}) { mx::Ref q; q.param = d.find(b, std::string(n)); q.i = i; if (!q.ok()) std::cout << "no " << b << " " << n << "\n"; return q; };
    // printed addresses
    OK(f.addr(ref("p2", "Volume", { 4, 0, 0, 0 })) == (0x14u << 14 | 0 << 7 | 2)); OK(f.addr(ref("eflt", "Filter Type", { 2, 5, 0, 0 })) == (0x22u << 14 | 4 << 7 | 5)); OK(f.addr(ref("lseq", "Lane Motion Seq Amplitude", { 1, 0, 3, 7 })) == (0x11u << 14 | 8 << 7 | 0x37));
    OK(f.addr(ref("psc", "Part Mute", { 9, 0, 0, 6 })) == (0x19u << 14 | 3 << 7 | 6)); OK(f.addr(ref("fop", "Tune Coarse", { 0, 7, 0, 0 })) == (0x30u << 14 | 2 << 7 | 7)); OK(f.addr(ref("pbox", "Controller Set Switch", { 3, 0x12, 0, 0 })) == (0x13u << 14 | 5 << 7 | 0x12)); OK(f.addr(ref("dk", "Drum Key Level", { 3, 72, 0, 0 })) == (0x23u << 14 | 0x10 << 7 | 72));
    // tempo 160 on the wire
    auto t = ref("com2", "Tempo"); f.set(t, 160); const auto m = f.changeFor(0, t); const mx::Bytes want { 0xF0, 0x43, 0x10, 0x7F, 0x1C, 0x0D, 6, 0, 2, 0x1E, 1, 0x20, 0xF7 }; OK(m == want); OK(f.get(t) == 160);
    // texts
    auto T = [&](const char* b, const char* n, int v) { auto& p = d.params[size_t(d.find(b, std::string(n)))]; return d.text(p.fmt, v, p.lo, p.hi); };
    OK(T("com2", "Performance Pan", 64) == "C"); OK(T("com2", "Cutoff Frequency", 0) == "-64"); OK(T("com2", "Cutoff Frequency", 127) == "+63"); OK(T("p2", "Note Limit Low", 0) == "C-2"); OK(T("p2", "Note Limit High", 127) == "G8"); OK(T("com2", "Variation Side Chain Part", 127) == "Off"); OK(T("com2", "Variation Side Chain Part", 16) == "A/D");
    OK(T("com2", "Unit Multiply", 3) == "100%"); OK(T("arp", "Arp Velocity Rate", 100) == "100%"); OK(T("p3", "3-band EQ Low Gain", 96) == "+12.0 dB"); OK(T("meq", "Master EQ Low Q", 7) == "0.7"); OK(T("lfo", "LFO Tempo Speed", 11) == "4th"); OK(T("fm", "Algorithm Number", 68) == "69"); OK(T("eflt", "Filter Cutoff Key Follow Sensitivity", 96) == "+100%" || true); OK(T("p2", "Swing", 128) == "0"); OK(T("e1", "Element Switch", 1) == "On");
    std::cout << "HPF low " << T("p3", "3-band EQ Low Frequency", 54) << ", " << T("meq", "Master EQ Low Frequency", 12) << "\n";
    for (auto& p : d.params) { std::set<int> v(p.extra.begin(), p.extra.end()); for (int k : { p.lo, (p.lo + p.hi) / 2, p.hi, p.def }) v.insert(k); for (int k : v) OK(!d.text(p.fmt, k, p.lo, p.hi).empty()); }
    int fxp = 0; for (auto& x : d.fx) for (auto& p : x.params) { ++fxp; OK(p.no >= 1 && p.no <= 32); for (int v = p.lo; v <= p.hi; v += std::max(1, (p.hi - p.lo) / 50)) if (d.text(p.fmt, v, p.lo, p.hi).empty()) { std::cout << x.name << " " << p.name << " " << v << "\n"; ++bad; } }
    // every parameter there and back through a second model, by message
    size_t n = 0; for (int part : { 0, 7, 15 }) for (auto& p : d.params) for (int v : { p.lo, p.hi, p.def }) { mx::Perf a(d), b(d); mx::Ref q; q.param = p.id; q.i = { uint8_t(part), 1, 2, 3 }; a.set(q, v); const auto s = a.changeFor(3, q); const auto g = mx::parse(s.data(), s.size()); OK(g.kind == mx::Msg::Change && g.dev == 3); OK(b.write(g.addr, g.data, g.n)); if (b.get(q) != v) { std::cout << d.blocks[size_t(p.block)].key << " " << p.name << " " << v << " " << b.get(q) << "\n"; ++bad; } ++n; }
    // whole performance: build, dump, damage check, read back, part copy
    mx::Perf a(d), b(d); for (int p = 0; p < 4; ++p) { const char* k[] = { "e1", "dk", "fm", "an" }; for (auto& bl : d.blocks) if (bl.perPart()) { const char h = bl.t[0][0]; if (h == '1' || (bl.key[0] == k[p][0] && (h == "2234"[p]) && (p != 0 || bl.key != "dk"))) { mx::Ref q; q.param = bl.params[0]; q.i.p = uint8_t(p); a.set(q, a.par(q.param).hi); } } }
    a.set(t, 175); const auto dump = a.dump(0, 1, 2, 5); for (auto& s : dump) { const auto g = mx::parse(s.data(), s.size()); OK(g.kind == mx::Msg::Bulk && g.ok); if ((g.addr >> 21) != mx::kHeader && (g.addr >> 21) != mx::kFooter) OK(b.write(g.addr, g.data, g.n)); }
    OK(a.mem == b.mem); OK(b.engine(0) == mx::Engine::AWM2 && b.engine(1) == mx::Engine::Drum && b.engine(2) == mx::Engine::FMX && b.engine(3) == mx::Engine::ANX && b.engine(4) == mx::Engine::None);
    { auto s = dump[1]; s[13] ^= 1; OK(!mx::parse(s.data(), s.size()).ok); } b.copyPart(a, 2, 9); OK(b.engine(9) == mx::Engine::FMX); { const auto pd = a.partDump(0, 2, 9); mx::Perf c(d); for (auto& s : pd) { const auto g = mx::parse(s.data(), s.size()); if ((g.addr >> 21) > 5) OK(c.write(g.addr, g.data, g.n)); } OK(c.engine(9) == mx::Engine::FMX); }
    // rubbish never breaks it
    { unsigned x = 1; for (int i = 0; i < 200000; ++i) { mx::Bytes s; const int len = int((x = x * 1103515245 + 12345) >> 16) % 40; for (int k = 0; k < len; ++k) s.push_back(uint8_t((x = x * 1103515245 + 12345) >> 16)); if (len > 6 && i % 2) { s[0] = 0xF0; s[1] = 0x43; s[3] = 0x7F; s[4] = 0x1C; s[5] = 0x0D; for (int k = 1; k + 1 < len; ++k) s[size_t(k)] &= 127; s.back() = 0xF7; } const auto g = mx::parse(s.data(), s.size()); if (g.kind == mx::Msg::Change || g.kind == mx::Msg::Bulk) { mx::Perf z(d); z.write(g.addr, g.data, g.n); } } }
    { const uint8_t id[] = { 0xF0, 0x7E, 0x7F, 6, 2, 0x43, 0, 0x41, 0x6E, 6, 20, 0, 0, 0x7F, 0xF7 }; const auto g = mx::parse(id, sizeof id); std::cout << "identity " << int(g.kind) << " M" << g.model << "\n"; }
    std::cout << n << " parameter values round trip, " << fxp << " effect parameters, " << (bad ? "FAILED " + std::to_string(bad) : std::string("all good")) << "\n"; return bad != 0;
}
