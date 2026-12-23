// Displays: envelopes, filters, equalisers, waves, key scaling, steps, algorithms. All react to the values and can be dragged.
#pragma once
#include "Core.h"
namespace mx
{
struct Stage { Ref t, l; };   // time and level of one point; an empty level keeps the last one
class Graphs : public Core
{
public:
    using Core::Core; std::vector<Algo> algos;
protected:
    void screen(const Rect& r) { g->fill(r, 0xFF050608); g->frame(r, c::edge); }
    // first: level where the curve starts. hold: index after which the key is held (a flat piece is drawn there), -1 none
    void envelope(const Rect& r, const Ref& first, const std::vector<Stage>& st, int hold, Col col, bool both = false, bool lines = true)
    {
        if (lines) { screen(r); g->line(r.x, r.cy(), r.r(), r.cy(), 0xFF2A2D34); } const Rect q = r.in(6, 7); const float seg = q.w / (float(st.size()) + (hold >= 0 ? 0.7f : 0.0f)); float x = q.x, l = first.ok() ? norm(first) : both ? 0.5f : 0.0f; std::vector<Pt> p; const auto Y = [&](float v) { return q.b() - q.h * v; }; p.push_back({ x, Y(l) }); std::vector<Pt> dots { p[0] };
        for (size_t i = 0; i < st.size(); ++i) { const float n = st[i].t.ok() ? norm(st[i].t) : 0.4f; x += seg * (0.04f + 0.96f * n); if (st[i].l.ok()) l = norm(st[i].l); else if (!both && i + 1 == st.size()) l = 0; else if (!both && i == 0) l = 1; p.push_back({ x, Y(l) }); dots.push_back(p.back()); if (int(i) == hold) { x += seg * 0.7f; p.push_back({ x, Y(l) }); } }
        if (p.back().x < q.r()) p.push_back({ q.r(), p.back().y });
        auto f = p; const float base = both ? r.cy() : q.b(); f.insert(f.begin(), { q.x, base }); f.push_back({ q.r(), base }); g->push(r); g->path(f, alpha(col, both ? 0.35f : 0.75f), 0, true, alpha(col, 0.12f)); g->path(p, col, 2); g->pop();
        if (!lines) return;
        for (size_t i = 0; i < dots.size(); ++i)
        {
            const Ref t = i ? st[i - 1].t : Ref(), v = i ? st[i - 1].l : first; if (!t.ok() && !v.ok()) continue; const Rect z { dots[i].x - 8, dots[i].y - 8, 16, 16 }; g->circle(dots[i].x, dots[i].y, hover(z) ? 5.5f : 4.5f, mix(col, 0xFF000000, 0.35f)); g->arc(dots[i].x, dots[i].y, 4.5f, 0, 6.283f, col, 1.5f);
            auto& h = zone(z, (t.ok() ? tipOf(t) : std::string()) + (t.ok() && v.ok() ? "\n" : "") + (v.ok() ? tipOf(v) : std::string())); auto s0 = std::make_shared<std::pair<int, int>>(); h.press = [this, t, v, s0](float, float) { if (t.ok()) { s0->first = get(t); host.begin(t); } if (v.ok()) { s0->second = get(v); host.begin(v); } };
            h.drag = [this, t, v, s0, seg, q](float, float, float dx, float dy) { const float k = fine ? 0.2f : 1.0f; if (t.ok()) host.set(t, std::clamp(s0->first + int(dx * k / (seg * 0.96f) * float(hi(t) - lo(t))), lo(t), hi(t))); if (v.ok()) host.set(v, std::clamp(s0->second + int(dy * k / q.h * float(hi(v) - lo(v))), lo(v), hi(v))); }; h.done = [this, t, v] { if (t.ok()) host.end(t); if (v.ok()) host.end(v); };
        }
    }
    static int bandOf(const std::string& t) { return t == "Thru" ? 0 : t.compare(0, 3, "HPF") == 0 ? 2 : t.compare(0, 3, "LPF") == 0 ? 1 : 5; }
    // The filter as its type, cutoff and resonance describe it (a drawing, not a measurement)
    void filter(const Rect& r, const Ref& type, const Ref& cut, const Ref& res, Col col = c::sky)
    {
        screen(r); const std::string t = valueText(type); const float f0 = 20 * std::pow(1000.0f, norm(cut)), q = 0.7f + norm(res) * norm(res) * 14; std::vector<Pt> p; const auto Y = [&](double db) { return r.y + r.h * std::clamp(0.36f - float(db) / 60.0f, 0.0f, 1.0f); }; const bool hp = t.find("HPF") == 0 || t == "Dual HPF", bp = t.find("BPF") != std::string::npos, be = t.find("BEF") != std::string::npos, thru = t == "Thru"; const int poles = t.find("24") != std::string::npos ? 2 : 1;
        for (float x = 0; x <= r.w; x += 3) { const double f = 20 * std::pow(1000.0, x / r.w); double db = 0; if (!thru) { if (be) { const double z = std::log2(f / f0) * (1.5 + q * 0.2); db = -34 / (1 + z * z * 8); } else if (bp && t.find("LPF") == std::string::npos) db = bandDb(1, f0, 0, 0.7, f) + bandDb(2, f0, 0, 0.7, f) + 6 + q / (1 + 40 * std::pow(std::log2(f / f0), 2)); else if (hp) db = bandDb(2, f0, 0, q, f) + (poles > 1 ? bandDb(2, f0, 0, 0.7, f) : 0); else db = bandDb(1, f0, 0, q, f) + (poles > 1 ? bandDb(1, f0, 0, 0.7, f) : 0); } p.push_back({ r.x + x, Y(db) }); }
        auto z = p; z.insert(z.begin(), { r.x, r.b() }); z.push_back({ r.r(), r.b() }); g->push(r); g->line(r.x, Y(0), r.r(), Y(0), 0xFF2A2D34); g->path(z, alpha(col, 0.55f), 0, true, alpha(col, 0.1f)); g->path(p, col, 2); g->pop(); const float dx = r.x + r.w * norm(cut), dy = Y(-norm(res) * 0 + (thru ? 0 : std::min(18.0f, norm(res) * 18))); g->circle(dx, dy, 5, 0xFF1D4E89); g->arc(dx, dy, 5, 0, 6.283f, col, 1.5f); xy(r, cut, res);
    }
    void xy(const Rect& r, const Ref& a, const Ref& b, float vy = 1)   // left and right: a, up and down: b
    {
        auto& h = zone(r, tipOf(a) + (b.ok() ? "\n" + tipOf(b) : std::string())); auto s0 = std::make_shared<std::pair<int, int>>(); h.press = [this, a, b, s0](float, float) { s0->first = get(a); host.begin(a); if (b.ok()) { s0->second = get(b); host.begin(b); } };
        h.drag = [this, a, b, s0, r, vy](float, float, float dx, float dy) { const float k = fine ? 0.2f : 1.0f; host.set(a, std::clamp(s0->first + int(dx * k / r.w * float(hi(a) - lo(a))), lo(a), hi(a))); if (b.ok()) host.set(b, std::clamp(s0->second + int(dy * k * vy / r.h * float(hi(b) - lo(b))), lo(b), hi(b))); }; h.done = [this, a, b] { host.end(a); if (b.ok()) host.end(b); };
    }
    struct Band { int kind = 5; Ref type, f, gain, q; Col col = c::cyan; };
    double dbOf(const Ref& r) const { return std::atof(valueText(r).c_str()); }
    void equaliser(const Rect& r, const std::vector<Band>& bands, float top = 24, Col line = c::green, bool on = true, const Ref& level = {})
    {
        screen(r); const Rect q { r.x + 30, r.y + 6, r.w - 36, r.h - 22 }; const auto X = [&](double f) { return q.x + q.w * float(std::log10(f / 20) / 3); }; const auto Y = [&](double db) { return q.y + q.h * float(0.5 - db / (2 * top)); };
        for (float db : { top, top / 2, 0.0f, -top / 2, -top }) { g->line(q.x, Y(db), q.r(), Y(db), db == 0 ? 0xFF3A3D45 : 0xFF202329); g->text((db > 0 ? "+" : "") + S(int(db)), { r.x, Y(db) - 7, 27, 14 }, c::sky, 10.5f, Al::R); }
        for (auto& v : std::vector<std::pair<int, const char*>> { { 20, "20" }, { 50, "50" }, { 100, "100" }, { 200, "200" }, { 500, "500" }, { 1000, "1k" }, { 2000, "2k" }, { 5000, "5k" }, { 10000, "10k" }, { 20000, "20k" } }) { g->line(X(v.first), q.y, X(v.first), q.b(), 0xFF202329); g->text(v.second, { X(v.first) - 18, r.b() - 15, 36, 13 }, c::sky, 10.5f); }
        std::vector<Pt> p; struct B { int k; double f, g, q; }; std::vector<B> b; for (auto& z : bands) { int k = z.kind; if (z.type.ok()) { const auto t = valueText(z.type); k = t == "Thru" ? 0 : t == "LPF" ? 1 : t == "HPF" ? 2 : t == "Low Shelf" ? 3 : t == "High Shelf" ? 4 : t == "Shelf" ? (z.kind == 3 ? 3 : 4) : 5; } b.push_back({ k, hzOf(valueText(z.f)), z.gain.ok() ? dbOf(z.gain) : 0, z.q.ok() ? std::max(0.1, std::atof(valueText(z.q).c_str())) : 0.7 }); }
        const double lift = level.ok() ? dbOf(level) : 0; for (float x = 0; x <= q.w; x += 3) { const double f = 20 * std::pow(1000.0, x / q.w); double db = lift; for (auto& z : b) db += bandDb(z.k, z.f, z.g, z.q, f); p.push_back({ q.x + x, std::clamp(Y(db), q.y, q.b()) }); } g->push(r); g->path(p, on ? line : c::faint, 2); g->pop();
        for (size_t i = 0; i < bands.size(); ++i) { if (b[i].k == 0) continue; const float x = X(std::clamp(b[i].f, 20.0, 20000.0)), y = std::clamp(Y(b[i].k < 3 ? 0 : b[i].g), q.y, q.b()); g->circle(x, y, 7, bands[i].col); g->text(S(int(i) + 1), { x - 7, y - 7, 14, 14 }, 0xFF08090B, 10.5f, Al::C, 2); xy({ x - 9, y - 9, 18, 18 }, bands[i].f, b[i].k < 3 ? Ref() : bands[i].gain); auto& h = hot.back(); auto pr = h.press; auto s0 = std::make_shared<std::pair<int, int>>(); const Ref fr = bands[i].f, ga = b[i].k < 3 ? Ref() : bands[i].gain, qu = bands[i].q; h.press = [this, fr, ga, s0, pr](float a, float e) { pr(a, e); s0->first = get(fr); s0->second = ga.ok() ? get(ga) : 0; };
            const float spanF = q.w / 3 * float(std::log10(hzOf(valueText(fr, hi(fr))) / std::max(1.0, hzOf(valueText(fr, lo(fr)))))), spanG = ga.ok() ? q.h * float((std::atof(valueText(ga, hi(ga)).c_str()) - std::atof(valueText(ga, lo(ga)).c_str())) / (2 * top)) : 1; h.drag = [this, fr, ga, s0, spanF, spanG](float, float, float dx, float dy) { const float k = fine ? 0.2f : 1.0f; host.set(fr, std::clamp(s0->first + int(dx * k / spanF * float(hi(fr) - lo(fr))), lo(fr), hi(fr))); if (ga.ok()) host.set(ga, std::clamp(s0->second + int(dy * k / spanG * float(hi(ga) - lo(ga))), lo(ga), hi(ga))); }; if (qu.ok()) h.wheel = [this, qu](int s) { put(qu, std::clamp(get(qu) + s, lo(qu), hi(qu))); }; if (ga.ok()) h.dbl = [this, ga] { put(ga, def(ga)); }; }
    }
    static float wave(const std::string& w, float p)
    {
        p -= std::floor(p); const auto has = [&](const char* s) { return w.find(s) != std::string::npos; }; if (has("S/H") || has("Random")) { const int k = int(p * 8); static const float s[] = { 0.3f, -0.7f, 0.9f, -0.2f, 0.6f, -1, 0.1f, 0.8f }; return s[k & 7]; } if (has("Sine")) return std::sin(p * 6.2832f); if (has("Tri")) return p < 0.25f ? p * 4 : p < 0.75f ? 2 - p * 4 : p * 4 - 4; if (has("Trap")) return std::clamp((p < 0.25f ? p * 4 : p < 0.75f ? 2 - p * 4 : p * 4 - 4) * 2, -1.0f, 1.0f); if (has("Squ1/4")) return p < 0.25f ? 1 : -1; if (has("Squ1/3")) return p < 0.333f ? 1 : -1; if (has("Squ2/3")) return p < 0.667f ? 1 : -1; if (has("Squ3/4")) return p < 0.75f ? 1 : -1; if (has("Squ")) return p < 0.5f ? 1 : -1; if (has("Up") || (has("Saw") && !has("Down"))) return p * 2 - 1; if (has("Down")) return 1 - p * 2; return std::sin(p * 6.2832f);
    }
    void waveform(const Rect& r, const std::string& w, float cycles, Col col, float depth = 1) { screen(r); std::vector<Pt> p; for (float x = 0; x <= r.w; x += 1.5f) p.push_back({ r.x + x, r.cy() - wave(w, x / r.w * cycles) * depth * r.h * 0.42f }); g->push(r); g->line(r.x, r.cy(), r.r(), r.cy(), 0xFF2A2D34); g->path(p, col, 1.8f); g->pop(); }
    // Four break points with an offset each, over the keyboard
    void keyScale(const Rect& r, const std::array<Ref, 4>& bp, const std::array<Ref, 4>& of, Col col)
    {
        screen(r); const auto X = [&](int n) { return r.x + 4 + (r.w - 8) * float(n) / 127; }; const auto Y = [&](const Ref& f) { return r.b() - 4 - (r.h - 8) * norm(f); }; g->line(r.x, r.cy(), r.r(), r.cy(), 0xFF2A2D34); for (int o = 0; o < 11; ++o) { g->line(X(o * 12), r.y, X(o * 12), r.b(), 0xFF1B1E24); if (o % 2 == 0) g->text("C" + S(o - 2), { X(o * 12) - 12, r.b() - 14, 24, 12 }, c::faint, 9.5f); }
        std::vector<Pt> p { { r.x, Y(of[0]) } }; for (int i = 0; i < 4; ++i) p.push_back({ X(get(bp[size_t(i)])), Y(of[size_t(i)]) }); p.push_back({ r.r(), p.back().y }); g->path(p, col, 2); for (int i = 0; i < 4; ++i) { const Pt z = p[size_t(i) + 1]; g->circle(z.x, z.y, 5, mix(col, 0xFF000000, 0.3f)); g->arc(z.x, z.y, 5, 0, 6.283f, col, 1.4f); xy({ z.x - 8, z.y - 8, 16, 16 }, bp[size_t(i)], of[size_t(i)]); auto& h = hot.back(); (void) h; }
    }
    float ownCurve(int n, float x) const   // user curve n at x, both 0 to 1
    {
        const auto P = [&](int off) { Ref r; r.param = d.find("curve", off); r.i.u = uint8_t(n); return float(get(r)) / 1023.0f; }; const Ref ty { d.find("curve", 32), { 0, uint8_t(n) } }; float x0 = P(0), y0 = P(16); if (x <= x0) return y0; for (int i = 1; i < 8; ++i) { const float x1 = P(2 * i), y1 = P(16 + 2 * i); if (x < x1) return get(ty) || x1 - x0 < 1e-6f ? y0 : y0 + (y1 - y0) * (x - x0) / (x1 - x0); x0 = x1; y0 = y1; } return y0;
    }
    // The curve a set uses: a preset shape, or your own curve as the synth has it
    void curve(const Rect& r, const Ref& type, float a, bool uni, float ratio, Col col)
    {
        const int b = curveBank(type), n = get(type); if (b < 1) { curve(r, n, a, uni, ratio, col); return; } if (b > 1) { screen(r); g->text("Library curve", r, c::faint, 11.5f); return; } screen(r); std::vector<Pt> p; for (int i = 0; i <= 60; ++i) { const float x = float(i) / 60, y = ownCurve(n, x), z = uni ? y * ratio : (y - 0.5f) * ratio * 2; p.push_back({ r.x + r.w * x, r.cy() - z * (r.h * 0.46f) }); }
        auto f = p; f.insert(f.begin(), { r.x, r.cy() }); f.push_back({ r.r(), r.cy() }); g->push(r); g->line(r.x, r.cy(), r.r(), r.cy(), 0xFF2A2D34); g->path(f, alpha(col, 0.35f), 0, true, alpha(col, 0.35f)); g->path(p, col, 1.8f); g->pop(); button({ r.r() - 40, r.y + 2, 38, 16 }, "Edit this curve", [this, n] { editCurve(n); }); g->fill({ r.r() - 40, r.y + 2, 38, 16 }, 0xFF2A2D34, 3); g->text("Edit", { r.r() - 40, r.y + 2, 38, 16 }, c::text, 10.5f);
    }
    virtual void editCurve(int) {}
    void curve(const Rect& r, int type, float a, bool uni, float ratio, Col col)   // controller curves by name order: Standard, Sigmoid, Threshold, Bell, Dogleg, FM, AM, M, Discrete Saw, Smooth Saw, Triangle, Square, Trapezoid, Tilt Sine, Bounce, Resonance, Sequence, Hold
    {
        screen(r); std::vector<Pt> p; const float pw = 0.25f + a * 5; for (int i = 0; i <= 60; ++i) { const float x = float(i) / 60; float y; switch (type) { case 1: y = 1 / (1 + std::exp(-(x - 0.5f) * (4 + a * 30))); break; case 2: y = x < 0.5f ? 0 : 1; break; case 3: y = std::exp(-std::pow((x - 0.5f) * (3 + a * 10), 2.0f)); break; case 4: y = x < 0.5f ? x * 0.5f : 0.25f + (x - 0.5f) * 1.5f; break; case 5: y = 0.5f + 0.5f * std::sin(x * x * 30); break; case 6: y = 0.5f + 0.5f * x * std::sin(x * 40); break; case 7: y = 1 - std::abs(std::sin(x * 6.283f)); break; case 8: y = std::floor(std::fmod(x * 3, 1.0f) * 6) / 5; break; case 9: y = std::fmod(x * 3, 1.0f); break; case 10: y = std::abs(1 - std::fmod(x * 4, 2.0f)); break; case 11: y = std::fmod(x * 4, 2.0f) < 1 ? 0 : 1; break; case 12: y = std::clamp(1.5f - std::abs(x - 0.5f) * 4, 0.0f, 1.0f); break; case 13: y = 0.5f + 0.5f * std::sin(x * 6.283f + std::sin(x * 6.283f)); break; case 14: y = std::abs(std::sin(x * 9)) * (1 - x); break; case 15: y = 0.5f + 0.5f * std::sin(x * 25) * x; break; case 16: y = std::floor(std::fmod(x * 7.3f, 1.0f) * 4) / 3; break; case 17: y = 0.5f; break; case 18: y = 0.5f + 0.3f * std::sin(x * 6.283f) + 0.2f * std::sin(x * 18.85f); break; case 19: y = std::floor(std::min(x, 0.999f) * 6) / 5; break; default: y = std::pow(x, pw); } const float z = uni ? y * ratio : (y - 0.5f) * ratio * 2; p.push_back({ r.x + r.w * x, r.cy() - z * (r.h * 0.46f) }); }
        auto f = p; f.insert(f.begin(), { r.x, r.cy() }); f.push_back({ r.r(), r.cy() }); g->push(r); g->line(r.x, r.cy(), r.r(), r.cy(), 0xFF2A2D34); g->line(r.cx(), r.y, r.cx(), r.b(), 0xFF2A2D34); g->path(f, alpha(col, 0.35f), 0, true, alpha(col, 0.35f)); g->path(p, col, 1.8f); g->pop();
    }
    static const char* curveName(int i) { static const char* n[] = { "Standard", "Sigmoid", "Threshold", "Bell", "Dogleg", "FM", "AM", "M", "Discrete Saw", "Smooth Saw", "Triangle", "Square", "Trapezoid", "Tilt Sine", "Bounce", "Resonance", "Sequence", "Hold", "Harmonic", "Steps" }; return i >= 0 && i < 20 ? n[i] : "User"; }
    void algorithm(const Rect& r, int n, float most = 26, Col boxCol = 0xFFD5D8DE, Col ink = 0xFF111216, Col wire = 0xFF8E949D, bool colours = true)
    {
        if (n < 0 || size_t(n) >= algos.size()) return; const auto& a = algos[size_t(n)]; float mx = 0, my = 0; for (int i = 1; i < 9; ++i) { mx = std::max(mx, a.pos[size_t(i)].x); my = std::max(my, a.pos[size_t(i)].y); } const float u = std::min({ most, (r.w - 4) / (mx + 0.8f), (r.h - 8) / (my + 1.1f) }), b = u * 0.74f, ox = r.cx() - (mx * u + b) / 2, oy = r.cy() + (my * u + b) / 2 - b - u * 0.1f;
        const auto P = [&](int i) { return Pt { ox + a.pos[size_t(i)].x * u, oy - a.pos[size_t(i)].y * u }; }; const float w = std::max(1.0f, u * 0.05f);
        for (auto& e : a.edges) { const Pt s = P(e.first), t = P(e.second); const float x1 = s.x + b / 2, x2 = t.x + b / 2, ym = s.y + b + (u - b) * 0.55f; if (std::abs(x1 - x2) < 1) g->line(x1, s.y + b, x2, t.y, wire, w); else g->path({ { x1, s.y + b }, { x1, ym }, { x2, ym }, { x2, t.y } }, wire, w); }
        { float x1 = 1e9f, x2 = 0; const float y = oy + b + (u - b) * 0.8f; for (int k : a.car) { const Pt p = P(k); x1 = std::min(x1, p.x + b / 2); x2 = std::max(x2, p.x + b / 2); g->line(p.x + b / 2, p.y + b, p.x + b / 2, y, wire, w); } g->line(x1, y, x2, y, wire, w); }
        { const Pt s = P(a.fbFrom), t = P(a.fbTo); const float x = std::max(s.x, t.x) + b + (u - b) * 0.45f, o = (u - b) * 0.35f; g->path({ { t.x + b / 2, t.y }, { t.x + b / 2, t.y - o }, { x, t.y - o }, { x, s.y + b + o }, { s.x + b * 0.75f, s.y + b + o }, { s.x + b * 0.75f, s.y + b } }, c::orange, w); }
        for (int i = 1; i < 9; ++i) { const Pt p = P(i); const bool car = std::find(a.car.begin(), a.car.end(), i) != a.car.end(); g->fill({ p.x, p.y, b, b }, colours ? car ? c::blue : c::pink : boxCol, 2); g->text(S(i), { p.x, p.y, b, b }, colours ? c::text : ink, b * 0.72f, Al::C, 2); }
    }
    static Col opCol(int i) { static const Col k[] = { 0xFFE0445E, 0xFFE8743A, 0xFFE8B13A, 0xFF52B955, 0xFF2BA7C4, 0xFF4A7BE8, 0xFF8A5CE0, 0xFFD04BB0 }; return k[i & 7]; }
    static Col engineCol(Engine e) { return e == Engine::AWM2 ? 0xFF41C07F : e == Engine::Drum ? 0xFFF08A3C : e == Engine::FMX ? 0xFF2F7FE0 : e == Engine::ANX ? 0xFFD9489B : 0xFF3A3D45; }
};
}
