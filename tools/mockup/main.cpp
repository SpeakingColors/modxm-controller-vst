// The browser mockup: the plugin's own window code compiled to WebAssembly, drawing on a canvas, talking to a pretend synth.
#include <emscripten.h>
#include <emscripten/html5.h>
#include <fstream>
#include <sstream>
#include "../../src/Demo.h"
using namespace mx;
EM_JS(void, j_fill, (float x, float y, float w, float h, unsigned c, float r), { X.fillStyle = col(c); if (r > 0) { X.beginPath(); X.roundRect(x, y, Math.max(0, w), Math.max(0, h), Math.min(r, w / 2, h / 2)); X.fill(); } else X.fillRect(x, y, w, h); });
EM_JS(void, j_grad, (float x, float y, float w, float h, unsigned a, unsigned b, int across, float r), { const g = across ? X.createLinearGradient(x, y, x + w, y) : X.createLinearGradient(x, y, x, y + h); g.addColorStop(0, col(a)); g.addColorStop(1, col(b)); X.fillStyle = g; X.beginPath(); X.roundRect(x, y, Math.max(0, w), Math.max(0, h), r); X.fill(); });
EM_JS(void, j_frame, (float x, float y, float w, float h, unsigned c, float lw, float r), { X.strokeStyle = col(c); X.lineWidth = lw; X.beginPath(); X.roundRect(x + lw / 2, y + lw / 2, Math.max(0, w - lw), Math.max(0, h - lw), r); X.stroke(); });
EM_JS(void, j_line, (float a, float b, float c, float d, unsigned k, float w), { X.strokeStyle = col(k); X.lineWidth = w; X.beginPath(); X.moveTo(a, b); X.lineTo(c, d); X.stroke(); });
EM_JS(void, j_path, (const float* p, int n, unsigned c, float w, int fill, unsigned to), { const f = HEAPF32.subarray(p >> 2, (p >> 2) + 2 * n); X.beginPath(); let y0 = 1e9, y1 = -1e9; for (let i = 0; i < n; ++i) { const x = f[2 * i], y = f[2 * i + 1]; if (i) X.lineTo(x, y); else X.moveTo(x, y); y0 = Math.min(y0, y); y1 = Math.max(y1, y); } if (fill) { X.closePath(); if (to) { const g = X.createLinearGradient(0, y0, 0, y1); g.addColorStop(0, col(c)); g.addColorStop(1, col(to)); X.fillStyle = g; } else X.fillStyle = col(c); X.fill(); } else { X.strokeStyle = col(c); X.lineWidth = w; X.lineJoin = 'round'; X.stroke(); } });
EM_JS(void, j_arc, (float x, float y, float r, float a, float b, unsigned c, float w), { X.strokeStyle = col(c); X.lineWidth = w; X.beginPath(); X.arc(x, y, Math.max(0, r), a - Math.PI / 2, b - Math.PI / 2); X.stroke(); });
EM_JS(void, j_circle, (float x, float y, float r, unsigned c), { X.fillStyle = col(c); X.beginPath(); X.arc(x, y, Math.max(0, r), 0, 7); X.fill(); });
EM_JS(void, j_text, (const char* s, float x, float y, float w, float h, unsigned c, float z, int al, int b), { let t = UTF8ToString(s); X.font = font(z, b); X.fillStyle = col(c); X.textBaseline = 'middle'; if (X.measureText(t).width > w + 0.5) { while (t.length > 1 && X.measureText(t + '...').width > w) t = t.slice(0, -1); t = t.trimEnd() + '...'; } X.textAlign = al == 0 ? 'left' : al == 1 ? 'center' : 'right'; X.fillText(t, al == 0 ? x : al == 1 ? x + w / 2 : x + w, y + h / 2 + z * 0.04); });
EM_JS(float, j_width, (const char* s, float z, int b), { X.font = font(z, b); return X.measureText(UTF8ToString(s)).width; });
EM_JS(void, j_push, (float x, float y, float w, float h), { X.save(); X.beginPath(); X.rect(x, y, w, h); X.clip(); });
EM_JS(void, j_pop, (), { X.restore(); });
EM_JS(void, j_pic, (int id, float x, float y, float w, float h), { const i = PIC[id]; if (i && i.complete) X.drawImage(i, x, y, w, h); });
struct Canvas : Gfx
{
    void fill(const Rect& r, Col c, float q) override { j_fill(r.x, r.y, r.w, r.h, c, q); } void grad(const Rect& r, Col a, Col b, bool k, float q) override { j_grad(r.x, r.y, r.w, r.h, a, b, k, q); } void frame(const Rect& r, Col c, float w, float q) override { j_frame(r.x, r.y, r.w, r.h, c, w, q); }
    void line(float a, float b, float c, float d, Col k, float w) override { j_line(a, b, c, d, k, w); } void path(const std::vector<Pt>& p, Col c, float w, bool f, Col t) override { if (!p.empty()) j_path(&p[0].x, int(p.size()), c, w, f, t); }
    void arc(float x, float y, float r, float a, float b, Col c, float w) override { j_arc(x, y, r, a, b, c, w); } void circle(float x, float y, float r, Col c) override { j_circle(x, y, r, c); }
    void text(const std::string& s, const Rect& r, Col c, float z, Al a, int b) override { j_text(s.c_str(), r.x, r.y, r.w, r.h, c, z, int(a), b); } float width(const std::string& s, float z, int b) override { return j_width(s.c_str(), z, b); }
    void push(const Rect& r) override { j_push(r.x, r.y, r.w, r.h); } void pop() override { j_pop(); } void picture(int i, const Rect& r) override { j_pic(i, r.x, r.y, r.w, r.h); }
};
struct Page : Brain
{
    using Brain::Brain; std::set<int> keysOn; double t = 0; double energy = 0; bool dblReset = false; std::map<std::string, int> slots; int nextSlot = 0; std::map<std::string, std::string> learned;
    void platform(const std::string& c, int a, int b, const std::string& s) override
    { if (c == "key") { if (b) { keysOn.insert(a); energy = 1; } else keysOn.erase(a); } else if (c == "slot") { slots[s] = ++nextSlot; say("Now automation slot " + std::to_string(nextSlot) + " in the DAW"); } else if (c == "unslot") slots.erase(s); else if (c == "learn") { learned[s] = "CC 74"; say("Learned CC 74 (in the plugin: move a knob on your controller now)"); } else if (c == "forget") learned.erase(s); else if (c == "url") say("Opens your browser in the plugin"); else if (c == "load" || c == "folder" || c == "sendbank") say("Opens a file window in the plugin"); else if (c == "toggle:dblreset") dblReset = !dblReset; else if (c == "zoom") EM_ASM({ size(($0 || D) / 100) }, a); else if (c == "zoomdefault") { EM_ASM(D = Math.round(Z * 100)); say("In the plugin, new windows and resets use this size"); } else (void) a; }
    void saveBytes(const std::string& n, const Bytes& b) override { EM_ASM({ const a = document.createElement('a'); a.href = URL.createObjectURL(new Blob([HEAPU8.slice($1, $1 + $2)])); a.download = UTF8ToString($0).trim() + '.syx'; a.click(); }, n.c_str(), b.data(), int(b.size())); }
    std::string platInfo(const std::string& k, int) override { if (k == "version") return "mockup"; if (k == "zoom") return std::to_string(EM_ASM_INT(return Math.round(Z * 100))) + "%"; if (k == "zoomdefault") return std::to_string(EM_ASM_INT(return D)) + "%"; if (k == "port") return "Automatic: MODX M"; if (k == "soundname") return "MODX M, 14 ms"; if (k == "ports") return "*Automatic\nMODX M\nOff (through the DAW)"; if (k == "sounds") return "*Automatic\nLine (MODX M)\nOff"; if (k == "status") return "Looking for the synth"; if (k == "log") return "This is the mockup, with a pretend synth"; if (k == "peaktext") return "-6.2 dB"; if (k == "lufs") return "-14.1 LUFS"; if (k == "width") return "62 %"; if (k == "delay") return "14 ms"; if (k.compare(0, 8, "learned:") == 0) { const auto i = learned.find(k.substr(8)); return i == learned.end() ? "" : i->second; } return {}; }
    float platNum(const std::string& k, int i) override { if (k == "lit") return keysOn.count(i) > 0; if (k == "dblreset") return dblReset; if (k == "sound" || k == "bubbles") return 1; const double e = 0.12 + energy * 0.8; if (k == "scope") return float(e * (std::sin(i * 0.31 + t * 0.004) * 0.6 + std::sin(i * 0.93 + t * 0.007) * 0.3)); if (k == "peak") return float(-6 + 20 * std::log10(e) + (i ? -0.7 : 0)); if (k == "spec") return float(-22 - i * 0.16 + 8 * std::sin(i * 0.5) * std::exp(-i / 90.0) + 20 * std::log10(e) + 2 * std::sin(i * 1.7 + t * 0.01)); return 0; }
    int slotOf(const Ref& r) override { const auto i = slots.find(App::pack(r)); return i == slots.end() ? 0 : i->second; }
};
static Data data; static Page* brain; static FakeSynth* synth; static App* app; static Canvas canvas; static double last = 0, budget = 0;
static std::string file(const char* n) { std::ifstream f(std::string("/data/") + n); std::stringstream s; s << f.rdbuf(); return s.str(); }
extern "C"
{
EMSCRIPTEN_KEEPALIVE void m_draw() { app->draw(canvas); }
EMSCRIPTEN_KEEPALIVE int m_tick(double now)
{
    const double ms = std::min(100.0, last > 0 ? now - last : 16); last = now; brain->t = now; brain->energy *= std::exp(-ms / 900); brain->tick(ms); app->tick(ms); budget = std::min(budget + ms, 60.0); Outbox::M m; while (budget > 0 && brain->out.pop(m)) { synth->midi(m.b); budget -= m.gap * 0.5; } for (int k = 0; k < 400 && !synth->answers.empty(); ++k) { const Bytes b = synth->answers.front(); synth->answers.pop_front(); brain->receive(b.data(), b.size()); app->dirty = true; } static double slow = 0; slow += ms; if (slow > 60) { slow = 0; app->dirty = true; } return app->dirty;
}
EMSCRIPTEN_KEEPALIVE void m_mouse(int k, float x, float y, int shift, int ctrl, int right, int clicks) { Mods m { shift != 0, ctrl != 0, right != 0 }; if (k == 0) app->down(x, y, m, clicks); else if (k == 1) { app->move(x, y); app->drag(x, y, m); } else app->up(); }
EMSCRIPTEN_KEEPALIVE void m_wheel(float x, float y, float d) { app->wheel(x, y, d); }
EMSCRIPTEN_KEEPALIVE int m_key(int k) { return app->key(k); }
EMSCRIPTEN_KEEPALIVE void m_view(int nav, int part, int drawer, int det, int top, int quick, int scene) { app->v.nav = nav; app->v.part = part; app->openDrawer(drawer); if (part < 0) app->v.detC = det; else app->v.detP = det; app->v.tabTop = top; app->v.quick = quick; app->v.scene = scene; app->dirty = true; }
EMSCRIPTEN_KEEPALIVE int m_sections() { return app->sections(); }
EMSCRIPTEN_KEEPALIVE void m_sound(int n) { synth->buf.mem.clear(); demoSound(data, n, synth->buf); brain->load(synth->buf.mem, false); }
EMSCRIPTEN_KEEPALIVE const char* m_missing() { return app->missing.c_str(); }
}
int main()
{
    data.load(file("blocks.tsv"), file("params.tsv"), file("lists.tsv"), file("fx.tsv"), file("tables.tsv"), file("names.tsv")); brain = new Page(data); synth = new FakeSynth(data); synth->preset = [](int msb, int l, int pc, Perf& p) { const int n = l * 128 + pc; if (msb != 65 || size_t(n) >= data.perfs.size()) return false; p.mem.clear(); demoSound(data, n, p); return true; }; for (int i = 0; i < 9; ++i) { Perf p(data); demoSound(data, 40 + i * 211, p); synth->user[i] = p.mem; } app = new App(data, *brain); app->algos = loadAlgos(file("algo.tsv")); m_sound(1290); EM_ASM(ready()); return 0;
}
