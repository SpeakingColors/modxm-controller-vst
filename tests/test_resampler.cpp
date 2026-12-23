// The clock bridge between the synth's USB sound and the DAW: clean tone, no gaps, with different rates and drifting clocks.
#include <cstdio>
#include <random>
#include "../src/Resampler.h"
static int fails = 0;
#define CHECK(x) do { if (!(x)) { ++fails; std::printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
static void run(double src, double dst, double drift, int sb, int db, double hz, double worstDb)
{
    mx::ClockBridge b; b.prepare(src, dst, sb, db); const double pi = std::acos(-1.0), realSrc = src * (1 + drift); std::vector<float> l, r, out; double tw = 0; size_t k = 0; std::vector<float> a((size_t) db), c((size_t) db); std::mt19937 rng(1); std::uniform_real_distribution<double> jit(0, 0.4);
    double nextWrite = 0; const double secs = 40;
    for (double t = 0; t < secs; t += db / dst)
    {
        while (nextWrite <= t) { l.resize(size_t(sb)); for (auto& x : l) x = float(0.5 * std::sin(2 * pi * hz * double(k++) / src)); b.write(l.data(), l.data(), sb); tw += sb / realSrc; nextWrite = tw + jit(rng) * sb / realSrc; }
        std::fill(a.begin(), a.end(), 0.f); std::fill(c.begin(), c.end(), 0.f); b.addTo(a.data(), c.data(), db); out.insert(out.end(), a.begin(), a.end());
    }
    CHECK(b.underruns == 0);
    // Fit the tone in short pieces of the last 10 s (the pitch moves by the drift) and look at what is left over.
    double sig = 0, err = 0; const size_t n = 512; for (size_t s = out.size() - size_t(dst * 10); s + n < out.size(); s += n)
    {
        double best = 1e9, bs = 0; for (int f = -12; f <= 12; ++f)
        { const double w = 2 * pi * hz / dst * (1 + drift + f * 2e-5); double ss = 0, cc = 0, sc = 0, ys = 0, yc = 0, yy = 0; for (size_t i = 0; i < n; ++i) { const double S = std::sin(w * double(i)), C = std::cos(w * double(i)), y = out[s + i]; ss += S * S; cc += C * C; sc += S * C; ys += y * S; yc += y * C; yy += y * y; }
          const double det = ss * cc - sc * sc, A = (ys * cc - yc * sc) / det, B = (yc * ss - ys * sc) / det, e = yy - A * ys - B * yc; if (e < best) { best = e; bs = yy; } }
        sig += bs; err += best;
    }
    const double db1 = 10 * std::log10(err / sig + 1e-20), lev = std::sqrt(2 * sig / (dst * 10)); std::printf("%6.0f to %6.0f, drift %+5.0f ppm, blocks %4d/%4d, %5.0f Hz: residue %6.1f dB, level %.3f, delay %.1f ms\n", src, dst, drift * 1e6, sb, db, hz, db1, lev, b.delaySamples() / dst * 1000);
    CHECK(db1 < worstDb); CHECK(std::abs(lev - 0.5) < 0.02);
}
int main()
{
    run(48000, 48000, 0, 480, 256, 1000, -70); run(48000, 48000, 1e-4, 480, 512, 1000, -70); run(44100, 48000, -1e-4, 441, 256, 1000, -70); run(48000, 44100, 1e-4, 480, 1024, 5000, -60); run(48000, 96000, -5e-5, 480, 128, 440, -70); run(48000, 44100, 0, 480, 64, 12000, -55);
    std::printf(fails ? "%d FAILED\n" : "resampler tests passed\n", fails); return fails != 0;
}
