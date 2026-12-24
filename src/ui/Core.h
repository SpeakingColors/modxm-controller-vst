// Base of the window: colours, hit areas, dragging, menus, typed values, hover bubbles. Everything is drawn by us, so it looks and
// works the same in every DAW and in the browser mockup.
#pragma once
#include <functional>
#include <memory>
#include <set>
#include "Sheet.h"
#include "../Picture.h"
namespace mx
{
namespace c
{
constexpr Col bg = 0xFF0B0C0F, rail = 0xFF111216, panel = 0xFF17181C, panel2 = 0xFF1E2025, box = 0xFF0F1013, edge = 0xFF33363D, text = 0xFFF4F5F7, dim = 0xFFA9ADB8, faint = 0xFF5B606B, track = 0xFF3A3D45, cyan = 0xFF22D3DA, green = 0xFF41C07F, teal = 0xFF0F7C73, blue = 0xFF2F7FE0, sky = 0xFF6CC9F5, pink = 0xFFE4539F, red = 0xFFF0445E, yellow = 0xFFF2D06B, orange = 0xFFF08A3C, purple = 0xFFA43DFF, hot = 0xFFFF1383;
}
struct Sound { std::string name; int main = 16, sub = 7, bank = 0, no = 0, engines = -1; std::string where; };   // bank 0: preset, 1 to 5: user bank read from the synth, 100: file or saved here
struct Host
{
    virtual ~Host() = default;
    virtual Perf& perf() = 0;
    virtual void begin(const Ref&) {} virtual void set(const Ref&, int) = 0; virtual void end(const Ref&) {}
    virtual int kindAt(int) { return -1; }   // which synthesis a preset uses, -1: not known yet
    virtual void cmd(const std::string&, int = 0, int = 0, const std::string& = {}) = 0;
    virtual std::string info(const std::string&, int = 0) = 0; virtual float num(const std::string&, int = 0) = 0;
    virtual const std::vector<Sound>& sounds() = 0;   // user banks and files; the presets come from Data
    virtual int slotOf(const Ref&) { return 0; }
};
struct Item { std::string s; std::function<void()> go; bool tick = false, head = false, off = false; std::vector<Item> sub {}; };
struct Mods { bool shift = false, ctrl = false, right = false; };

class Core
{
public:
    Core(const Data& data, Host& h) : d(data), host(h) {}
    virtual ~Core() = default;
    static constexpr int W = 1440, H = 870, Cheek = 34;
    bool dirty = true, bubbles = true; std::string missing; std::set<int>* seen = nullptr;   // missing: names the tests look for
    void draw(Gfx& gg)
    {
        g = &gg; hot.clear(); g->push({ 0, 0, W, H }); page(); g->pop(); if (!menu.empty()) drawMenus(); if (editing) drawEdit(); if (bubbles && menu.empty() && !editing) drawBubble(); dirty = false; g = nullptr;
    }
    void move(float x, float y) { mx_ = x; my_ = y; if (!menu.empty()) { menuMove(x, y); return; } const int n = at(x, y); if (n != over) { over = n; since = clock; tip.clear(); if (shownTip) dirty = true; shownTip = false; } }
    friend struct Peek;
    void down(float x, float y, Mods m, int clicks)
    {
        mx_ = x; my_ = y; shownTip = false; over = -1; dirty = true;
        if (editing) { const bool in = editBox.has(x, y); if (in) return; commit(true); }
        if (!menu.empty()) { menuDown(x, y); return; }
        const int n = at(x, y); if (n < 0) return; const Hot h = hot[size_t(n)];
        if (m.right) { if (h.right) h.right(); return; }
        const bool twice = clicks > 1 && h.dbl, turned = h.ref.ok() && h.dbl && host.num("dblreset") > 0;   // turned round in the options: double click resets, Ctrl click types
        if (h.ref.ok() && (turned ? twice && !m.ctrl : m.ctrl)) { host.begin(h.ref); host.set(h.ref, def(h.ref)); host.end(h.ref); return; }
        if (turned ? m.ctrl : twice) { h.dbl(); return; }
        if (h.press) h.press(x, y); if (h.drag) { act = h; sx = lx = x; sy = ly = y; acting = true; fine = m.shift; if (h.ref.ok()) { host.begin(h.ref); start = host.perf().get(h.ref); } }
    }
    void drag(float x, float y, Mods m) { if (!acting) return; mx_ = x; my_ = y; if (m.shift != fine) { fine = m.shift; sx = x; sy = y; if (act.ref.ok()) start = host.perf().get(act.ref); } act.drag(x, y, x - sx, sy - y); lx = x; ly = y; dirty = true; }
    void up() { if (!acting) return; acting = false; if (act.ref.ok()) host.end(act.ref); if (act.done) act.done(); dirty = true; }
    void wheel(float x, float y, float delta)
    {
        if (!menu.empty()) { auto& t = menu.back(); if (t.rows > 0 && t.scrollMax > 0) { t.scroll = std::clamp(t.scroll - (delta > 0 ? 3 : -3), 0, t.scrollMax); dirty = true; } return; }
        const int n = at(x, y); if (n >= 0 && hot[size_t(n)].wheel) { hot[size_t(n)].wheel(delta > 0 ? 1 : -1); dirty = true; return; }
        for (int i = int(hot.size()) - 1; i >= 0; --i) if (hot[size_t(i)].area.has(x, y) && hot[size_t(i)].wheel && !hot[size_t(i)].press && !hot[size_t(i)].drag) { hot[size_t(i)].wheel(delta > 0 ? 1 : -1); dirty = true; return; }
    }
    // key: a character, or 8 back, 13 enter, 27 escape. Returns true when used.
    bool key(int k)
    {
        if (editing) { if (k == 13) commit(true); else if (k == 27) { editing = false; if (live) live(before); } else { if (k == 8) { if (fresh) typed.clear(); else if (!typed.empty()) typed.pop_back(); } else if (k >= 32 && k < 127) { if (fresh) typed.clear(); if (typed.size() < 40) typed += char(k); } fresh = false; if (live) live(typed); } dirty = true; return true; }
        if (!menu.empty()) { if (k == 27) menu.clear(); dirty = true; return true; }
        return keyPage(k);
    }
    void menuClose() { menu.clear(); editing = false; }
    bool typing() const { return editing; }
    std::vector<Ref> onScreen() const { std::vector<Ref> v; for (auto& h : hot) if (h.ref.ok()) v.push_back(h.ref); return v; }
    const std::vector<Rect> spots() const { std::vector<Rect> v; for (auto& h : hot) v.push_back(h.area); return v; }
    void tick(double ms) { clock += ms; if (!shownTip && over >= 0 && clock - since > 700 && !acting) { shownTip = true; dirty = true; } if (editing && std::fmod(clock, 1000) < 40) dirty = true; ticking(ms); }
    std::string valueText(const Ref& r) const { return valueText(r, host.perf().get(r)); }
    std::string valueText(const Ref& r, int v) const
    {
        if (!r.ok()) return "-"; const auto& p = d.params[size_t(r.param)];
        if (p.fmt == "X") { if (p.off == 0) { const auto* t = d.fxType(v, fxSlot(d.blocks[size_t(p.block)].key)); return t ? t->name : "Type " + std::to_string(v); } const auto* t = fxOf(r); if (p.off == 2) return t && v > 0 && size_t(v) <= t->presets.size() ? t->presets[size_t(v - 1)] : t && v == 0 && !t->presets.empty() ? t->presets[0] : "---"; if (const auto* q = fxPar(r)) return d.text(q->fmt, v, q->lo, q->hi); return std::to_string(v); }
        if (const int bk = curveBank(r); bk > 0) { if (bk > 1) return "Curve " + std::to_string(v + 1); const auto n = host.perf().str("cvname", { 0, uint8_t(v) }); return std::to_string(v + 1) + ": " + (n.empty() ? "User" : n); }
        if (p.fmt == "F:sub") { Ref m = r; m.param = r.param - 1; return d.subCategory(host.perf().get(m), v); }
        if (p.fmt == "N:-200:3.125:%") { char b[16]; std::snprintf(b, sizeof b, "%+.0f%%", (v - 64) * 3.125); return v == 64 ? "0%" : b; }
        return d.text(p.fmt, v, p.lo, p.hi);
    }
    std::string label(const Ref& r) const { if (!r.ok()) return "?"; const auto& p = d.params[size_t(r.param)]; if (p.fmt == "X" && p.off > 2) { if (const auto* q = fxPar(r)) return q->name; return "-"; } return brief(p.name); }
    // Full name with part and unit, for bubbles, automation and undo
    std::string fullName(const Ref& r) const
    {
        if (!r.ok()) return {}; const auto& p = d.params[size_t(r.param)]; const auto& b = d.blocks[size_t(p.block)]; std::string s = p.fmt == "X" && p.off > 2 ? label(r) : p.name; const auto& t = b.t[2];
        if (t == "ee") s = "El " + std::to_string(r.i.u + 1) + " " + s; else if (t == "0o") s = (b.t[0] == "4p" ? "Osc " : "Op ") + std::to_string(r.i.u + 1) + " " + s; else if (t == "0f") s = "Filter " + std::to_string(r.i.u + 1) + " " + s; else if (t == "kk") s = "Key " + Data::note(r.i.u + 24) + " " + s; else if (t == "bb") s = "Set " + std::to_string(r.i.u + 1) + " " + s;
        if (t == "L0" || t == "Lm") s = "L" + std::to_string(r.i.l + 1) + " " + s; if (t == "Lm" || t == "0m") s += " (seq " + std::to_string(r.i.m + 1) + ")"; if (t == "0c") s = "Sc " + std::to_string(r.i.m + 1) + " " + s;
        if (p.fmt == "X") { static const std::map<std::string, std::string> n { { "insa", "InsA " }, { "insb", "InsB " }, { "rev", "Rev " }, { "var", "Var " }, { "mfx", "MFX " }, { "rot", "Rotary " }, { "adinsa", "A/D InsA " }, { "adinsb", "A/D InsB " } }; const auto it = n.find(b.key); if (it != n.end() && p.off > 2) s = it->second + s; }
        return b.perPart() ? "P" + std::to_string(r.i.p + 1) + " " + s : s;
    }
    static char fxSlot(const std::string& k) { return k == "rev" ? 'R' : k == "var" ? 'V' : k == "insa" ? 'A' : k == "insb" ? 'B' : k == "rot" ? 'O' : k == "mfx" ? 'M' : 'D'; }
    const FxType* fxOf(const Ref& r) const { Ref t = r; t.param = d.blocks[size_t(d.params[size_t(r.param)].block)].params[0]; return d.fxType(host.perf().get(t), fxSlot(d.blocks[size_t(d.params[size_t(r.param)].block)].key)); }
    const FxParam* fxPar(const Ref& r) const { const auto* t = fxOf(r); if (!t) return nullptr; const int n = d.params[size_t(r.param)].off / 2 - 1; for (auto& p : t->params) if (p.no == n) return &p; return nullptr; }
    // A curve type names a preset, one of the 32 user curves, or a curve of a library, depending on the bank next to it: 0, 1, 2 and up. -1: not a curve type
    int curveBank(const Ref& r) const { if (!r.ok()) return -1; const auto& p = d.params[size_t(r.param)]; if (p.fmt.compare(0, 10, "E:Standard") != 0) return -1; Ref b = r; b.param = d.find(d.blocks[size_t(p.block)].key, p.off - 2); return b.ok() ? host.perf().get(b) : 0; }
    int lo(const Ref& r) const { const auto& p = d.params[size_t(r.param)]; if (p.fmt == "X" && p.off > 2) if (const auto* q = fxPar(r)) return q->lo; return p.lo; }
    int hi(const Ref& r) const { const auto& p = d.params[size_t(r.param)]; if (p.fmt == "X" && p.off > 2) if (const auto* q = fxPar(r)) return q->hi; if (p.fmt == "F:flt") return 18; if (const int b = curveBank(r); b == 0) return 19; else if (b > 1) return 23; return p.hi; }
    int def(const Ref& r) const { return std::clamp(d.params[size_t(r.param)].def, lo(r), hi(r)); }
    float norm(const Ref& r) const { const int a = lo(r), b = hi(r); return b > a ? std::clamp(float(host.perf().get(r) - a) / float(b - a), 0.0f, 1.0f) : 0; }
    const Data& d; Host& host;
protected:
    struct Hot { Rect area; Ref ref; std::string tip; std::function<void(float, float)> press; std::function<void(float, float, float, float)> drag; std::function<void()> dbl, right, done; std::function<void(int)> wheel; };
    virtual void page() = 0; virtual bool keyPage(int) { return false; } virtual void ticking(double) {} virtual void refMenu(const Ref&, std::vector<Item>&) {}
    Hot& zone(const Rect& r, const std::string& tipText = {}) { hot.push_back({}); hot.back().area = r; hot.back().tip = tipText; return hot.back(); }
    void button(const Rect& r, const std::string& tipText, std::function<void()> f) { zone(r, tipText).press = [f](float, float) { f(); }; }
    bool hover(const Rect& r) const { return menu.empty() && !acting && r.has(mx_, my_); }
    int get(const Ref& r) const { return r.ok() ? host.perf().get(r) : 0; }
    void put(const Ref& r, int v) { if (!r.ok()) return; host.begin(r); host.set(r, v); host.end(r); dirty = true; }
    static std::string S(int v) { return std::to_string(v); }

    // ---- controls ----
    void bind(const Rect& r, const Ref& f, bool horizontal = false, float px = 0)   // a value you drag, scroll, double click to type, right click for the menu
    {
        if (seen && f.ok()) seen->insert(f.param); auto& h = zone(r); h.ref = f; if (!f.ok()) return; const int a = lo(f), b = hi(f);
        h.drag = [this, f, a, b, horizontal, px](float, float, float dx, float dy) { const float span = px > 0 ? px : std::clamp(float(b - a) * 3.0f, 90.0f, 220.0f), t = horizontal ? dx : dy + dx * 0.4f; host.set(f, std::clamp(start + int(std::lround(t / span * float(b - a) / (fine ? 8.0f : 1.0f))), a, b)); };
        h.wheel = [this, f, a, b](int s) { const int st = std::max(1, (b - a) / 128); put(f, std::clamp(get(f) + s * st, a, b)); };
        h.dbl = [this, f, r] { typeValue(f, r); }; h.right = [this, f] { valueMenu(f); };
    }
    void arcKnob(float cx, float cy, float r, const Ref& f, Col col, bool ok = true)
    {
        const float a0 = -2.35f, a1 = 2.35f, n = f.ok() ? norm(f) : 0; const bool bi = f.ok() && centred(f); const float mid = bi ? float(centre(f) - lo(f)) / float(std::max(1, hi(f) - lo(f))) : 0;
        g->arc(cx, cy, r, a0, a1, c::track, r * 0.17f); const float z = a0 + (a1 - a0) * n, m = a0 + (a1 - a0) * mid; if (ok && std::abs(z - m) > 0.02f) g->arc(cx, cy, r, std::min(z, m), std::max(z, m), col, r * 0.17f);
        const float s = std::sin(z), k = -std::cos(z); g->line(cx + s * r * 0.55f, cy + k * r * 0.55f, cx + s * r * 1.05f, cy + k * r * 1.05f, c::text, std::max(1.6f, r * 0.14f));
    }
    bool centred(const Ref& f) const { const auto& p = d.params[size_t(f.param)]; std::string t = p.fmt; if (t == "X") if (const auto* q = fxPar(f)) t = q->fmt; return t[0] == 'P' || (t[0] == 'N' && t.size() > 2 && t[2] == '-') || t == "F:drywet" || t == "F:ringfm" || t.compare(0, 5, "F:bal") == 0; }
    int centre(const Ref& f) const { const int a = lo(f), b = hi(f); if (a <= 64 && b >= 64 && b <= 127) return 64; return b == 255 && a >= 0 ? 128 : a + (b - a + 1) / 2; }
    // Round knob with the value under it
    void knob(const Rect& r, const Ref& f, const std::string& name, Col col = c::cyan)
    {
        const float s = std::min(r.w * 0.8f, r.h - 26); g->text(name, { r.x - 4, r.y, r.w + 8, 13 }, c::dim, 11.5f); arcKnob(r.cx(), r.y + 15 + s / 2, s / 2 - 2, f, col); g->text(f.ok() ? valueText(f) : "-", { r.x - 6, r.b() - 13, r.w + 12, 13 }, col, 12, Al::C, 2); bind(r, f);
    }
    void boxFrame(const Rect& r, const std::string& name, Col strip = 0, bool arrow = false)
    {
        g->fill(r, c::box); g->frame(r, hover(r) ? c::faint : c::edge); if (strip) g->fill({ r.x, r.y, r.w, 2.5f }, strip); g->text(name, { r.x + 5, r.y + 3, r.w - (arrow ? 18 : 9), 14 }, c::dim, 11.5f, Al::L);
        if (arrow) g->path({ { r.r() - 13, r.y + 6 }, { r.r() - 5, r.y + 6 }, { r.r() - 9, r.y + 11 } }, c::dim, 0, true);
    }
    void boxKnob(const Rect& r, const Ref& f, const std::string& name = {}, Col col = c::cyan, Col strip = 0)
    {
        boxFrame(r, name.empty() ? label(f) : name, strip); const float k = std::min(15.0f, (r.h - 22) / 2); arcKnob(r.x + 6 + k, r.y + 19 + k + (r.h - 22 - 2 * k) / 2, k, f, col); g->text(valueText(f), { r.x + 2 * k + 10, r.y + 18, r.w - 2 * k - 13, r.h - 20 }, c::text, 13, Al::C, 2); bind(r, f);
    }
    void boxValue(const Rect& r, const Ref& f, const std::string& name = {}, Col strip = 0) { boxFrame(r, name.empty() ? label(f) : name, strip); g->text(valueText(f), { r.x + 3, r.y + 17, r.w - 6, r.h - 19 }, c::text, 14, Al::C, 2); bind(r, f); }
    void boxMenu(const Rect& r, const Ref& f, const std::string& name = {}, Col strip = 0)
    {
        boxFrame(r, name.empty() ? label(f) : name, strip, true); g->text(valueText(f), { r.x + 4, r.y + 17, r.w - 8, r.h - 19 }, c::text, 13.5f, Al::C, 2);
        auto& h = zone(r); h.ref = f; h.press = [this, f, r](float, float) { choose(f, r); }; h.wheel = [this, f](int s) { put(f, std::clamp(get(f) - s, lo(f), hi(f))); }; h.right = [this, f] { valueMenu(f); }; h.ref = {}; h.tip = tipOf(f);
    }
    void toggle(float x, float y, const Ref& f, Col on = c::blue, float w = 32) { sw({ x, y, w, w * 0.53f }, get(f) != 0, on); auto& h = zone({ x - 3, y - 4, w + 6, w * 0.53f + 8 }, tipOf(f)); h.press = [this, f](float, float) { put(f, get(f) ? 0 : 1); }; h.right = [this, f] { valueMenu(f); }; }
    void sw(const Rect& r, bool on, Col col) { g->fill(r, on ? col : 0xFF2B2E35, r.h / 2); const float k = r.h / 2; g->circle(on ? r.r() - k : r.x + k, r.y + k, k - 2, on ? 0xFFFFFFFF : 0xFFD0D3DA); }
    void boxToggle(const Rect& r, const Ref& f, const std::string& name = {}, Col strip = 0) { boxFrame(r, name.empty() ? label(f) : name, strip); sw({ r.cx() - 18, r.y + 18 + (r.h - 20 - 19) / 2, 36, 19 }, get(f) != 0, c::blue); auto& h = zone(r, tipOf(f)); h.press = [this, f](float, float) { put(f, get(f) ? 0 : 1); }; h.right = [this, f] { valueMenu(f); }; }
    void segments(const Rect& r, const Ref& f, const std::vector<std::string>& n, Col col = c::teal) { for (size_t i = 0; i < n.size(); ++i) { const float w = r.w / float(n.size()); const Rect q { r.x + w * float(i), r.y, w, r.h }; const bool on = get(f) == lo(f) + int(i); if (on) g->grad(q, 0xFF128A62, 0xFF0F6C84, true); else g->fill(q, 0xFF2A2C32); if (i) g->line(q.x, q.y + 4, q.x, q.b() - 4, 0xFF3C3F47); g->text(n[i], q, on ? c::text : c::dim, 13, Al::C, 2); auto& h = zone(q, tipOf(f)); const int v = lo(f) + int(i); h.press = [this, f, v](float, float) { put(f, v); }; h.right = [this, f] { valueMenu(f); }; } (void) col; }
    void slider(const Rect& r, const Ref& f, Col col = 0xFFDDE1E6)
    {
        const float n = norm(f), y = r.cy(); g->fill({ r.x, y - 2.5f, r.w, 5 }, c::track, 2.5f); if (f.ok() && centred(f)) { const float m = r.x + r.w / 2; g->fill({ std::min(m, r.x + r.w * n), y - 2.5f, std::abs(r.x + r.w * n - m), 5 }, col, 0); } else g->fill({ r.x, y - 2.5f, r.w * n, 5 }, col, 2.5f); g->fill({ r.x + (r.w - 5) * n, y - 7, 5, 14 }, 0xFFFFFFFF, 1.5f);
        auto& h = zone({ r.x - 4, r.y - 2, r.w + 8, r.h + 4 }); h.ref = f; const Rect q = r; const auto to = [this, f, q](float x) { host.set(f, lo(f) + int(std::lround(std::clamp((x - q.x) / q.w, 0.0f, 1.0f) * float(hi(f) - lo(f))))); };
        h.drag = [this, to, f](float x, float, float dx, float) { if (fine) host.set(f, std::clamp(start + int(dx / 6), lo(f), hi(f))); else to(x); }; h.wheel = [this, f](int s) { put(f, std::clamp(get(f) + s, lo(f), hi(f))); }; h.dbl = [this, f, r] { typeValue(f, r); }; h.right = [this, f] { valueMenu(f); };
    }
    void range(const Rect& r, const Ref& a, const Ref& b, Col col = c::cyan)   // low and high limit in one bar
    {
        const float A = norm(a), B = norm(b); g->text(valueText(a), { r.x, r.y, r.w / 2, r.h - 7 }, c::text, 11.5f, Al::L); g->text(valueText(b), { r.cx(), r.y, r.w / 2, r.h - 7 }, c::text, 11.5f, Al::R); g->fill({ r.x, r.b() - 6, r.w, 4 }, c::track); g->fill({ r.x + r.w * std::min(A, B), r.b() - 6, r.w * std::abs(B - A), 4 }, col);
        for (float n : { A, B }) g->fill({ r.x + (r.w - 3) * n, r.b() - 9, 3, 9 }, 0xFFFFFFFF);
        for (int k = 0; k < 2; ++k) { const Ref f = k ? b : a; const Rect q { k ? r.x + r.w / 2 : r.x, r.y - 2, r.w / 2, r.h + 4 }; auto& h = zone(q); h.ref = f; const float w = r.w; h.drag = [this, f, w](float, float, float dx, float dy) { host.set(f, std::clamp(start + int((dx + dy) / w * float(hi(f) - lo(f)) * (fine ? 0.2f : 1.0f)), lo(f), hi(f))); }; h.wheel = [this, f](int s) { put(f, std::clamp(get(f) + s, lo(f), hi(f))); }; h.dbl = [this, f, q] { typeValue(f, q); }; h.right = [this, f] { valueMenu(f); }; }
    }
    // The right control for any parameter
    void autoBox(const Rect& r, const Ref& f, const std::string& name = {}, Col col = c::cyan, Col strip = 0)
    {
        if (!f.ok()) return; const auto& p = d.params[size_t(f.param)]; std::string t = p.fmt; if (t == "X" && p.off > 2) if (const auto* q = fxPar(f)) t = q->fmt;
        if (p.fmt == "X" && p.off <= 2) boxMenu(r, f, name, strip); else if (p.isSwitch() && (t == "E:Off|On" || t == "E:On|Off")) boxToggle(r, f, name, strip); else if ((t[0] == 'E' && t.find('*') == std::string::npos) || t[0] == 'D' || t == "F:flt" || t == "F:tune" || t == "F:arp" || t == "F:cat" || t == "F:sub") boxMenu(r, f, name, strip); else boxKnob(r, f, name, col, strip);
    }
    void tab(const Rect& r, const std::string& s, bool on, std::function<void()> f, Col a = 0xFF14805A, Col b = 0xFF12A08C, float size = 13.5f) { if (on) g->grad(r, a, b, true, 3); else g->fill(r, hover(r) ? 0xFF30333A : 0xFF24262C, 3); g->text(s, r, on ? c::text : c::dim, size, Al::C, 2); button(r, {}, f); }
    void push(const Rect& r, const std::string& s, std::function<void()> f, Col col = 0xFF2A2D34, const std::string& tipText = {}, float size = 13) { g->fill(r, hover(r) ? mix(col, 0xFFFFFFFF, 0.12f) : col, 4); g->text(s, r.in(4, 0), c::text, size, Al::C, 2); button(r, tipText, f); }
    static Col mix(Col a, Col b, float t) { Col o = 0xFF000000; for (int k = 0; k < 24; k += 8) o |= Col(float(a >> k & 255) * (1 - t) + float(b >> k & 255) * t) << k; return o; }

    // ---- menus and typing ----
    void open(std::vector<Item> v, float x, float y) { menu.clear(); if (!v.empty()) addMenu(std::move(v), x, y); dirty = true; }
    void choose(const Ref& f, const Rect& r)
    {
        const auto& p = d.params[size_t(f.param)]; std::vector<Item> v; const int now = get(f);
        if (p.fmt == "X" && p.off == 0)
        {
            const char slot = fxSlot(d.blocks[size_t(p.block)].key); std::string cat; for (auto& t : d.fx) { if (t.use.find(slot) == std::string::npos) continue; if (t.cat == "---") { v.push_back({ t.name, [this, f, q = t.code] { put(f, q); host.cmd("fxtype", f.param, f.i.p); }, t.code == now }); continue; } if (t.cat != cat) { cat = t.cat; Item h; h.s = nice(cat); v.push_back(h); } auto& in = v.back(); in.sub.push_back({ t.name, [this, f, q = t.code] { put(f, q); host.cmd("fxtype", f.param, f.i.p); }, t.code == now }); if (t.code == now) in.tick = true; }
        }
        else if (p.fmt == "X" && p.off == 2) { if (const auto* t = fxOf(f)) for (size_t i = 0; i < t->presets.size(); ++i) v.push_back({ t->presets[i], [this, f, i] { put(f, int(i) + 1); host.cmd("fxtype", f.param, f.i.p); }, now == int(i) + 1 }); }
        else if (p.fmt == "D:box") { std::map<std::string, size_t> at; for (auto& e : d.lists.at("box")) { const std::string n = e.second.first; const std::string k = n.substr(0, n.find(' ')); if (!at.count(k)) { at[k] = v.size(); Item h; h.s = k; v.push_back(h); } auto& in = v[at[k]]; in.sub.push_back({ n, [this, f, q = e.first] { put(f, q); }, now == e.first }); if (now == e.first) in.tick = true; } }
        else { std::vector<int> all; for (int i = lo(f); i <= hi(f); ++i) all.push_back(i); for (int e : p.extra) if (e < lo(f) || e > hi(f)) all.push_back(e); if (p.fmt.find("127=") != std::string::npos) all.erase(std::remove_if(all.begin(), all.end(), [&](int i) { return i > 17 && i < 127; }), all.end()); if (p.fmt.find("0=Main") != std::string::npos) all = { 0, 9, 10, 11, 12, 66, 67, 68, 69, 70, 71, 72, 73, 125, 127 }; std::string last; for (int i : all) { const auto s = valueText(f, i); if (s == last && i != now) continue; last = s; v.push_back({ s, [this, f, i] { put(f, i); }, i == now }); } }
        open(std::move(v), r.x, r.b());
    }
    static std::string nice(std::string s) { bool up = true; for (auto& ch : s) { if (!up) ch = char(std::tolower(ch)); up = !std::isalpha((unsigned char) ch); } return s; }
    void valueMenu(const Ref& f)
    {
        std::vector<Item> v; Item h; h.s = fullName(f) + ": " + valueText(f); h.head = true; v.push_back(h); v.push_back({ "Type a value...", [this, f] { typeValue(f, { mx_ - 40, my_ - 12, 90, 24 }); } }); v.push_back({ "Back to the default (" + valueText(f, def(f)) + ")", [this, f] { put(f, def(f)); } }); refMenu(f, v); open(std::move(v), mx_, my_);
    }
    void typeValue(const Ref& f, const Rect& r)
    {
        type({ std::clamp(r.cx() - 50, 4.0f, float(W - 104)), std::clamp(r.cy() - 13, 4.0f, float(H - 30)), 100, 26 }, valueText(f), [this, f](const std::string& s)
        { int best = get(f); const std::string w = low(s); bool hit = false; for (int i = lo(f); i <= hi(f) && !hit; ++i) if (low(valueText(f, i)) == w) { best = i; hit = true; } if (!hit && !w.empty() && (std::isdigit((unsigned char) w[0]) || w[0] == '-' || w[0] == '+' || w[0] == '.')) { const double t = std::atof(w.c_str()) * (w.find('k') != std::string::npos ? 1000 : 1); double e = 1e18; const bool hz = valueText(f, lo(f)).find("Hz") != std::string::npos; for (int i = lo(f); i <= hi(f); ++i) { const auto q = valueText(f, i); const double x = hz ? hzOf(q) : std::atof(q.c_str()); if (std::abs(x - t) < e) { e = std::abs(x - t); best = i; } } } put(f, best); });
    }
    static std::string low(std::string s) { std::string o; for (char ch : s) if (ch != ' ') o += char(std::tolower((unsigned char) ch)); return o; }
    void type(const Rect& r, const std::string& s, std::function<void(const std::string&)> ok, std::function<void(const std::string&)> now = {}) { menu.clear(); editing = fresh = true; editBox = r; typed = before = s; done = std::move(ok); live = std::move(now); dirty = true; }
    std::string tipOf(const Ref& f) const
    { if (seen && f.ok()) seen->insert(f.param);
        if (!f.ok()) return {}; const auto& p = d.params[size_t(f.param)]; const uint32_t a = host.perf().addr(f); char b[48]; std::snprintf(b, sizeof b, "%02X %02X %02X %02X", a >> 14 & 127, a >> 7 & 127, a & 127, unsigned(p.off)); std::string s = fullName(f) + "\nNow " + valueText(f) + ", from " + valueText(f, lo(f)) + " to " + valueText(f, hi(f)) + (p.note.empty() ? "" : "\n" + p.note) + "\nAddress " + b; if (const int n = host.slotOf(f)) s += ", automation slot " + S(n); return s;
    }
    Gfx* g = nullptr; std::vector<Hot> hot; float mx_ = 0, my_ = 0, sx = 0, sy = 0, lx = 0, ly = 0; int start = 0; bool fine = false, acting = false; double clock = 0;
    std::string typedNow() const { return typed; }
private:
    int at(float x, float y) const { for (int i = int(hot.size()) - 1; i >= 0; --i) if (hot[size_t(i)].area.has(x, y) && (hot[size_t(i)].press || hot[size_t(i)].drag || hot[size_t(i)].ref.ok() || !hot[size_t(i)].tip.empty())) return i; return -1; }
    void commit(bool ok) { if (!editing) return; editing = false; if (ok && done) { auto f = done; f(typed); } }
    void drawEdit() { g->fill(editBox, 0xFF050608, 3); g->frame(editBox, c::cyan, 1.5f, 3); const float w = std::min(g->width(typed, 14, 1), editBox.w - 14); if (fresh && !typed.empty()) g->fill({ editBox.x + 6, editBox.y + 4, w + 3, editBox.h - 8 }, 0xFF1F5E8C); g->text(typed, editBox.in(7, 0), c::text, 14, Al::L); if (std::fmod(clock, 1000) < 500) g->line(editBox.x + 8 + w, editBox.y + 5, editBox.x + 8 + w, editBox.b() - 5, c::cyan, 1.5f); }
    void drawBubble()
    {
        if (!shownTip || over < 0 || size_t(over) >= hot.size()) return; const auto& h = hot[size_t(over)]; const std::string t = h.tip.empty() ? tipOf(h.ref) : h.tip; if (t.empty()) return; std::vector<std::string> ln; float w = 0;
        for (auto& l : split(t, '\n')) { std::string cur; for (auto& word : split(l, ' ')) { if (!cur.empty() && g->width(cur + " " + word, 12.5f, 0) > 330) { ln.push_back(cur); cur = word; } else cur += (cur.empty() ? "" : " ") + word; } ln.push_back(cur); } for (auto& l : ln) w = std::max(w, g->width(l, 12.5f, 1)); const float hh = 16.0f * float(ln.size()) + 12; float x = mx_ + 14, y = my_ + 18; if (x + w + 20 > W) x = W - w - 20; if (y + hh > H - 4) y = my_ - hh - 8;
        const Rect r { std::max(4.0f, x), std::max(4.0f, y), w + 18, hh }; g->fill(r, 0xF2101A2A, 6); g->frame(r, 0xFF3E6A9A, 1, 6); for (size_t i = 0; i < ln.size(); ++i) g->text(ln[i], { r.x + 9, r.y + 6 + 16.0f * float(i), w + 4, 16 }, i ? c::dim : c::text, 12.5f, Al::L, i ? 0 : 1);
    }
    struct Menu { std::vector<Item> v; Rect box; int hover = -1, cols = 1, rows = 0, scroll = 0, scrollMax = 0; float cw = 0; };
    static constexpr float kRow = 22;
    void addMenu(std::vector<Item> v, float x, float y)
    {
        Menu m; m.v = std::move(v); size_t longest = 4; for (auto& i : m.v) longest = std::max(longest, i.s.size()); m.cw = std::clamp(float(longest) * 7.0f + 44, 110.0f, 330.0f); const int most = int((H - 24) / kRow), n = int(m.v.size()); m.rows = std::min(n, n > most ? std::max(most, (n + 5) / 6) : most); m.cols = (n + most - 1) / most; const int fit = std::max(1, int((W - 20) / m.cw)); if (m.cols > fit) m.cols = fit; m.rows = std::min(most, (n + m.cols - 1) / m.cols); m.scrollMax = std::max(0, (n + m.cols - 1) / m.cols - m.rows);
        m.box = { std::clamp(x, 6.0f, std::max(6.0f, W - m.cw * float(m.cols) - 10)), std::clamp(y, 6.0f, std::max(6.0f, H - float(m.rows) * kRow - 14)), m.cw * float(m.cols) + 4, float(m.rows) * kRow + 8 }; menu.push_back(std::move(m));
    }
    Rect rowOf(const Menu& m, int i) const { const int n = int(m.v.size()), per = m.scrollMax > 0 ? m.rows + m.scrollMax : (n + m.cols - 1) / m.cols; return { m.box.x + 2 + m.cw * float(i / per), m.box.y + 4 + kRow * float(i % per - m.scroll), m.cw, kRow }; }
    void drawMenus()
    {
        for (auto& m : menu)
        {
            g->fill({ m.box.x + 4, m.box.y + 5, m.box.w, m.box.h }, 0x70000000, 5); g->fill(m.box, 0xFF23252B, 5); g->frame(m.box, 0xFF4A4E58, 1, 5); g->push(m.box.in(1, 3));
            for (int i = 0; i < int(m.v.size()); ++i) { const Rect r = rowOf(m, i); if (r.b() < m.box.y || r.y > m.box.b()) continue; const auto& it = m.v[size_t(i)]; if (it.head) { g->text(it.s, r.in(8, 0), c::cyan, 12.5f, Al::L, 2); g->line(r.x + 6, r.b() - 1, r.r() - 6, r.b() - 1, c::edge); continue; } if (i == m.hover) g->fill(r.in(1, 1), 0xFF2F5F86, 3); if (it.tick) g->path({ { r.x + 7, r.cy() }, { r.x + 11, r.cy() + 4 }, { r.x + 17, r.cy() - 5 } }, c::green, 2); g->text(it.s, { r.x + 24, r.y, r.w - 38, r.h }, it.off ? c::faint : c::text, 13, Al::L); if (!it.sub.empty()) g->path({ { r.r() - 13, r.cy() - 4 }, { r.r() - 9, r.cy() }, { r.r() - 13, r.cy() + 4 } }, c::dim, 1.5f); }
            g->pop();
        }
    }
    int hitMenu(size_t k, float x, float y) const { const auto& m = menu[k]; if (!m.box.has(x, y)) return -1; for (int i = 0; i < int(m.v.size()); ++i) if (rowOf(m, i).has(x, y)) return i; return -1; }
    void menuMove(float x, float y)
    {
        for (int k = int(menu.size()) - 1; k >= 0; --k) { if (!menu[size_t(k)].box.has(x, y)) continue; const int i = hitMenu(size_t(k), x, y); if (i != menu[size_t(k)].hover) { menu[size_t(k)].hover = i; menu.resize(size_t(k) + 1); if (i >= 0 && !menu[size_t(k)].v[size_t(i)].sub.empty()) { const Rect r = rowOf(menu[size_t(k)], i); auto s = menu[size_t(k)].v[size_t(i)].sub; const float bx = menu[size_t(k)].box.x; addMenu(std::move(s), r.r(), r.y - 4); auto& q = menu.back(); if (q.box.x < r.r() - 2) q.box.x = std::max(6.0f, bx - q.box.w); } dirty = true; } return; }
    }
    void menuDown(float x, float y) { for (int k = int(menu.size()) - 1; k >= 0; --k) if (menu[size_t(k)].box.has(x, y)) { const int i = hitMenu(size_t(k), x, y); if (i < 0) return; const auto& it = menu[size_t(k)].v[size_t(i)]; if (it.head || it.off) return; if (!it.sub.empty()) { menuMove(x, y); return; } auto f = it.go; menu.clear(); if (f) f(); return; } menu.clear(); }
    std::vector<Menu> menu; Hot act; int over = -1; double since = 0; bool shownTip = false, editing = false, fresh = false; std::string typed, before, tip; Rect editBox; std::function<void(const std::string&)> done, live;
};
}
