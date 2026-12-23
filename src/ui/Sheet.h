// Short labels and small helpers for the window.
#pragma once
#include "../Model.h"
#include "Gfx.h"
namespace mx
{
inline void swapAll(std::string& s, const std::string& a, const std::string& b) { size_t p = 0; while ((p = s.find(a, p)) != std::string::npos) { s.replace(p, a.size(), b); p += b.size(); } }
// "Oscillator Pitch EG Depth Velocity Sensitivity" -> "Pitch EG Depth / Vel"
inline std::string brief(std::string s)
{
    static const char* drop[] = { "Performance ", "Oscillator Key ", "Lane Motion Seq ", "Super Knob Motion Seq ", "AD Part Motion Seq ", "A/D Part ", "Digital Part ", "Master EQ ", "Master Effect ", "Arpeggio ", "Assignable ", "Controller Set ", "Drum Key ", "2nd LFO ", "3-band EQ ", "2-band EQ ", "Zone ", "Tone Generator ", "Lane ", "Scene " };
    for (auto* d : drop) { const std::string q = d; if (s.compare(0, q.size(), q) == 0 && s.size() > q.size() + 1 && !std::isdigit(s[q.size()])) { s = s.substr(q.size()); break; } }
    static const char* re[][2] = { { " Velocity Sensitivity", " / Vel" }, { " Key Follow Sensitivity", " / Key" }, { " Key Follow", " / Key" }, { "Velocity Limit", "Vel Limit" }, { "Velocity", "Vel" }, { "Sensitivity", "Sens" }, { "Frequency", "Freq" }, { "Resonance/ Width", "Resonance" }, { "Resonance/Width", "Resonance" }, { "Modulation", "Mod" }, { "Variation", "Var" }, { "Reverb", "Rev" }, { "Attack", "Atk" }, { "Sustain", "Sus" }, { "Release", "Rel" }, { "Portamento", "Porta" }, { "Destination", "Dest" }, { "Parameter", "Param" }, { "Center Note", "Center" }, { "Oscillator", "Osc" }, { "Break Point", "BP" }, { "Time Length", "Time" }, { "Step Length", "Step" }, { "Amplitude", "Amp" }, { " Switch", "" }, { "Insertion-A", "Ins A" }, { "Insertion-B", "Ins B" }, { "Insertion", "Ins" }, { "Controller", "Ctrl" }, { "Shape Control", "Control" }, { "Memorize", "Memory" }, { "Receive", "Rx" }, { "Transmit", "Tx" }, { "Envelope Follower", "Env F." }, { "Quantize", "Quant" }, { "Arpeggio", "Arp" }, { "Motion Seq", "MS" }, { "Keyboard", "Kbd" }, { "Curve A ", "A " }, { "Curve B ", "B " }, { "Bank Select", "Bank" }, { "Program Change", "Prog" }, { "Control Number", "CC" }, { "Selected Part", "Part" } };
    for (auto& r : re) swapAll(s, r[0], r[1]); return s;
}
inline double hzOf(const std::string& t) { size_t i = t.find_first_of("0123456789"); if (t.find('(') != std::string::npos) i = t.find('(') + 1; if (i == std::string::npos) return 1000; const double v = std::atof(t.c_str() + i); return t.find('k') != std::string::npos ? v * 1000 : v; }
// |H| in dB of the usual second order shapes at 48 kHz. kind: 0 off, 1 low pass, 2 high pass, 3 low shelf, 4 high shelf, 5 peak
inline double bandDb(int kind, double f0, double db, double q, double f)
{
    if (kind == 0) return 0; const double pi = 3.14159265358979, w = 2 * pi * std::min(f0, 23000.0) / 48000, cw = std::cos(w), sw = std::sin(w), A = std::pow(10.0, db / 40), al = sw / (2 * std::max(0.1, q)); double b0, b1, b2, a0, a1, a2;
    if (kind == 1) { b0 = (1 - cw) / 2; b1 = 1 - cw; b2 = b0; a0 = 1 + al; a1 = -2 * cw; a2 = 1 - al; } else if (kind == 2) { b0 = (1 + cw) / 2; b1 = -1 - cw; b2 = b0; a0 = 1 + al; a1 = -2 * cw; a2 = 1 - al; }
    else if (kind == 5) { b0 = 1 + al * A; b1 = -2 * cw; b2 = 1 - al * A; a0 = 1 + al / A; a1 = b1; a2 = 1 - al / A; }
    else { const double s = 2 * std::sqrt(A) * (sw / 2 * 1.41421356), g = kind == 3 ? 1.0 : -1.0; b0 = A * (A + 1 - g * (A - 1) * cw + s); b1 = 2 * g * A * (A - 1 - g * (A + 1) * cw); b2 = A * (A + 1 - g * (A - 1) * cw - s); a0 = A + 1 + g * (A - 1) * cw + s; a1 = -2 * g * (A - 1 + g * (A + 1) * cw); a2 = A + 1 + g * (A - 1) * cw - s; }
    const double z = 2 * pi * f / 48000, c1 = std::cos(z), s1 = std::sin(z), c2 = std::cos(2 * z), s2 = std::sin(2 * z); const double nr = b0 + b1 * c1 + b2 * c2, ni = b1 * s1 + b2 * s2, dr = a0 + a1 * c1 + a2 * c2, di = a1 * s1 + a2 * s2; return 10 * std::log10(std::max(1e-12, (nr * nr + ni * ni) / std::max(1e-12, dr * dr + di * di)));
}
struct Algo { int n = 0, chain = 0, fbFrom = 0, fbTo = 0; std::vector<int> car; std::vector<std::pair<int, int>> edges; std::array<Pt, 9> pos {}; };
inline std::vector<Algo> loadAlgos(const std::string& s) { std::vector<Algo> o; for (auto& l : split(s, '\n')) { const auto r = split(l, '\t'); if (r.size() < 6) continue; Algo a; a.n = toInt(r[0]); a.chain = toInt(r[1]); for (auto& c : split(r[2], ',')) a.car.push_back(toInt(c)); if (r[3] != "-") for (auto& e : split(r[3], ',')) a.edges.push_back({ toInt(e), toInt(e.substr(2)) }); a.fbFrom = toInt(r[4]); a.fbTo = toInt(r[4].substr(2)); for (auto& p : split(r[5], ',')) { const auto q = split(p, ':'); if (q.size() == 3) a.pos[size_t(toInt(q[0]) & 7 ? toInt(q[0]) : 8)] = { float(std::atof(q[1].c_str())), float(std::atof(q[2].c_str())) }; } o.push_back(a); } return o; }
}
