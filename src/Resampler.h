// Moves sound from one clock to another: the synth's USB audio runs on the synth's clock, the DAW on the interface's clock.
// One writer (audio device thread), one reader (plugin audio thread), no locks and no allocation after prepare().
// A 32 tap windowed sinc reads the ring; the reading speed follows the fill level very slowly, so clock drift never clicks.
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

namespace mx
{
class ClockBridge
{
public:
    static constexpr int kRing = 1 << 16, kTaps = 32, kPhases = 256;
    void prepare(double sourceRate, double targetRate, int sourceBlock, int targetBlock)
    {
        ratio = sourceRate / targetRate; const double cut = std::min(1.0, targetRate / sourceRate) * 0.96; pi = std::acos(-1.0);
        for (auto& r : ring) r.assign(size_t(kRing), 0.0f);
        table.assign(size_t((kPhases + 1) * kTaps), 0.0f);
        for (int p = 0; p <= kPhases; ++p)
        {
            double sum = 0; float* t = &table[size_t(p * kTaps)];
            for (int k = 0; k < kTaps; ++k)
            {
                const double x = double(k - kTaps / 2 + 1) - double(p) / kPhases, w = x / (kTaps / 2);
                const double win = std::abs(w) >= 1.0 ? 0.0 : 0.42 + 0.5 * std::cos(pi * w) + 0.08 * std::cos(2 * pi * w);
                const double s = std::abs(x) < 1e-9 ? cut : std::sin(pi * x * cut) / (pi * x); t[k] = float(s * win); sum += t[k];
            }
            for (int k = 0; k < kTaps; ++k) t[k] = float(t[k] / sum);
        }
        target = double(std::max(sourceBlock, int(std::ceil(targetBlock * ratio)))) + sourceBlock * 1.6 + kTaps + 32; rate = sourceRate; most = target + rate * 0.08; grow = std::max(64.0, sourceBlock * 0.5); delay.store(float(target / rate * 1000.0));
        written.store(0); pos = 0; running = false; smooth = target; gain = 0; underruns = 0;
    }
    void write(const float* l, const float* r, int n)
    {
        const uint64_t w = written.load(std::memory_order_relaxed);
        for (int i = 0; i < n; ++i) { const size_t k = size_t((w + uint64_t(i)) & (kRing - 1)); ring[0][k] = l[i]; ring[1][k] = r[i]; }
        written.store(w + uint64_t(n), std::memory_order_release);
    }
    // Adds n samples to l and r. Returns the loudest sample.
    float addTo(float* l, float* r, int n)
    {
        if (table.empty()) return 0;
        const double w = double(written.load(std::memory_order_acquire)); double fill = w - pos;
        if (!running) { if (w < target) return 0; pos = w - target; smooth = target; running = true; gain = 0; fill = target; }
        if (fill > kRing / 2) { pos = w - target; smooth = target; gain = 0; fill = target; }          // the DAW stood still for a while: start again near now
        smooth += (fill - smooth) * std::min(1.0, n * ratio / rate / 0.8);
        const double step = ratio * (1.0 + std::clamp((smooth - target) / (rate * 6.0), -0.004, 0.004)); float peak = 0; const float fade = float(1.0 / (0.01 * rate / ratio));
        for (int i = 0; i < n; ++i)
        {
            const int64_t at = int64_t(pos);
            if (double(at) + kTaps / 2 + 1 >= w) { running = false; underruns.fetch_add(1); target = std::min(most, target + grow); delay.store(float(target / rate * 1000.0)); break; }   // the source delivers in bigger lumps than it said: keep more in store from now on
            const double fr = (pos - double(at)) * kPhases; const int p = int(fr); const float mix = float(fr - p); const float *a = &table[size_t(p * kTaps)], *b = a + kTaps; float sl = 0, sr = 0;
            for (int k = 0; k < kTaps; ++k) { const float c = a[k] + (b[k] - a[k]) * mix; const size_t q = size_t((at + k - kTaps / 2 + 1) & (kRing - 1)); sl += c * ring[0][q]; sr += c * ring[1][q]; }
            gain = std::min(1.0f, gain + fade); sl *= gain; sr *= gain; l[i] += sl; if (r) r[i] += sr; peak = std::max(peak, std::max(std::abs(sl), std::abs(sr))); pos += step;
        }
        return peak;
    }
    double delaySamples() const { return (target) / ratio; }
    std::atomic<float> delay { 0 };   // milliseconds
    std::atomic<int> underruns { 0 }; uint64_t framesIn() const { return written.load(std::memory_order_relaxed); }
private:
    std::array<std::vector<float>, 2> ring; std::vector<float> table; std::atomic<uint64_t> written { 0 }; double most = 0, grow = 0, ratio = 1, pos = 0, target = 0, smooth = 0, rate = 48000, pi = 3.14159265358979; bool running = false; float gain = 0;
};
}
