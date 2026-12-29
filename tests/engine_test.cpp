// Scatterz engine tests: python tools/run_tests.py. Prints what it measures and fails on what must hold.
#include "../src/sz_engine.h"
#include <chrono>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>
using namespace sz;
using V = std::vector<float>;
static int fails = 0;
static void check(bool ok, const char* what) { std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++fails; }
static const float SR = 48000;
struct Out { V l, r; };
static Out run(Engine& e, const Settings& s, const V& l, const V& r, int block = 128, std::function<void(size_t, Settings&)> move = nullptr)
{
    Out o; o.l.resize(l.size()); o.r.resize(l.size());
    Settings now = s;
    for (size_t at = 0; at < l.size(); at += size_t(block)) { const int n = int(std::min(l.size() - at, size_t(block))); if (move) move(at, now); e.process(now, &l[at], &r[at], &o.l[at], &o.r[at], n); }
    return o;
}
static double rms(const V& x, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; i++) s += double(x[i]) * x[i]; return std::sqrt(s / double(b - a)); }
static double db(double x) { return 20 * std::log10(std::max(x, 1e-12)); }
static double amp(const V& x, double f, size_t a, size_t b) { double c = 0, s = 0; for (size_t i = a; i < b; i++) { const double p = 6.283185307 * f * double(i) / SR, win = .5 - .5 * std::cos(6.283185307 * double(i - a) / double(b - a)); c += win * x[i] * std::cos(p); s += win * x[i] * std::sin(p); } return 4 * std::sqrt(c * c + s * s) / double(b - a); }
static V zeros(double sec) { return V(size_t(sec * SR), 0.f); }
static V tone(double f, double a, double sec, double total) { V x = zeros(total); for (size_t i = 0; i < size_t(sec * SR); i++) { const double t = i / SR; x[i] = float(a * std::sin(6.283185307 * f * t) * std::min(1.0, std::min(t, sec - t) / .01)); } return x; }
static V click(double total) { V x = zeros(total); for (int i = 0; i < 24; i++) x[200 + i] = .5f * float(.5 - .5 * std::cos(6.2831853 * i / 24)); return x; }
static uint32_t Q = 12345;
static float noise() { Q = Q * 1664525u + 1013904223u; return float(Q >> 8) / 8388608.f - 1.f; }
static V chord(double total, double sec) { V x = zeros(total); for (size_t i = 0; i < size_t(sec * SR); i++) { const double t = i / SR; double y = 0; for (double f : {220.0, 261.63, 329.63, 392.0}) for (int h = 1; h < 8; h++) y += std::sin(6.283185307 * f * h * t) / (h * h); x[i] = float(.11 * y * std::min(1.0, t / .01)); } return x; }
static V drums(double total, double sec)
{
    V x = zeros(total);
    for (size_t i = 0; i < size_t(sec * SR); i++)
    {
        const double t = std::fmod(i / SR, .5), n = std::floor(i / SR / .5);
        double y = .6 * std::sin(6.2831853 * (50 * t + 4 * (1 - std::exp(-t * 30)))) * std::exp(-t * 14);
        if (int(n) & 1) y += .3 * noise() * std::exp(-t * 26) + .2 * std::sin(6.2831853 * 190 * t) * std::exp(-t * 30);
        const double h = std::fmod(t, .25); y += .08 * noise() * std::exp(-h * 90);
        x[i] = float(y * std::min(1.0, t / .001));
    }
    return x;
}
// wet only, nothing moving, no grit, filter open
static Settings plain() { Settings s; s.mix = 1; s.dwell = 0; s.amount = 0; s.spread = 0; s.grit = 0; s.filter = 1; s.preamp = .3333f; s.trails = true; return s; }
static const char* MODE[4] = {"X1", "X2", "Matrix", "Nonlin"};

// arrival times (ms after the click) of the peaks of a click's response
static std::vector<double> arrivals(const V& y, double floorRel, double gapMs)
{
    double top = 0; for (float v : y) top = std::max(top, double(std::fabs(v)));
    std::vector<double> t; const size_t gap = size_t(gapMs * SR / 1000);
    for (size_t i = 1; i + 1 < y.size(); i++)
    {
        if (std::fabs(y[i]) < top * floorRel) continue;
        size_t k = i; for (size_t j = i; j < std::min(y.size(), i + gap); j++) if (std::fabs(y[j]) > std::fabs(y[k])) k = j;
        t.push_back((double(k) - 212) / SR * 1000); i = k + gap;
    }
    return t;
}

int main(int argc, char** argv)
{
    Engine e; e.prepare(SR);
    std::string only = argc > 1 ? argv[1] : "";

    std::printf("tap times against the ratios 396 662 1194 1726 2790 3328 (X1)\n");
    for (float sp : {0.f, .2f, .4f, .6f, .75f})
    {
        Settings s = plain(); s.space = sp; e.prepare(SR);
        const double fc = spaceClock(sp), last = 3328 / fc * 1000;
        const V x = click(last / 1000 + .2); Out o = run(e, s, x, x);
        std::vector<double> got = arrivals(o.l, .3, 396 / fc * 1000 * .5);
        double worst = 0; std::printf("  Space %2.0f, clock %6.0f Hz:", sp * 100, fc);
        if (got.size() >= 6)
        {
            // the converters add one fixed delay: take it from the first tap
            const double off = got[0] - 396 / fc * 1000;
            for (int i = 0; i < 6; i++) { std::printf(" %.1f", got[size_t(i)] - off); worst = std::max(worst, std::fabs(got[size_t(i)] - off - kStage[i] / fc * 1000)); }
            std::printf(" ms; converters add %.2f ms, worst error %.2f ms\n", off, worst);
            check(worst < std::max(.3, 2000 / fc) && off < 6000 / fc + 1.2, "six taps on the ratios");
        }
        else check(false, "six taps found");
    }

    std::printf("bandwidth: wet level of a tone against 200 Hz (dB); Grit 0\n");
    for (float sp : {0.f, .25f, .5f, .75f, 1.f})
    {
        Settings s = plain(); s.space = sp; std::printf("  Space %3.0f (%5.0f Hz):", sp * 100, spaceClock(sp));
        // the spectrum of the first tap alone (a click, windowed round it)
        const double fc = spaceClock(sp); V x = zeros(.4 + 700 / fc); x[212] = .3f; e.prepare(SR); Out o = run(e, s, x, x);
        const size_t a = size_t(std::max(0.0, 212 + (396 - 260) / fc * SR)), b = size_t(212 + (396 + 250) / fc * SR);
        double ref = 0;
        for (double f : {200., 1000., 2000., 4000., 8000., 14000.})
        { const double l = db(amp(o.l, f, a, b) / amp(x, f, 0, 424)); if (f == 200) ref = l; std::printf(" %g:%.0f", f, l - ref); }
        std::printf("\n");
    }

    std::printf("filter: wet level by knob, white noise in (dB, against knob 100), and the response at knob 60\n");
    {
        V x = zeros(2); for (auto& v : x) v = .15f * noise();
        double top = 0;
        for (float k : {1.f, .8f, .6f, .4f, .2f, 0.f}) { Settings s = plain(); s.space = 0; s.filter = k; e.prepare(SR); Out o = run(e, s, x, x); const double l = db(rms(o.l, size_t(SR), x.size())); if (k == 1) top = l; std::printf("  Filter %3.0f (%.0f Hz): %.1f\n", k * 100, 4 * std::exp2(k * 12.7f), l - top); if (k == 0) check(l - top < -40, "closed: the reverb is gone"); }
        double ref = 0; std::printf("  knob 60:");
        for (double f : {100., 400., 1150., 2300., 4600., 9200.}) { double a[2]; for (int j = 0; j < 2; j++) { Settings s = plain(); s.space = 0; s.filter = j ? .6f : 1.f; const V t = tone(f, .05, 1.9, 2); e.prepare(SR); Out o = run(e, s, t, t); a[j] = rms(o.l, size_t(SR), size_t(1.8 * SR)); } std::printf(" %g:%.1f", f, db(a[1] / a[0])); if (f == 1150) ref = db(a[1] / a[0]); }
        std::printf("  (4*2^(.6*12.7) = %.0f Hz)\n", 4 * std::exp2(.6 * 12.7)); (void)ref;
    }

    std::printf("Matrix at Dwell 100: a chord for 1 s, then 60 s alone\n");
    for (float sp : {.1f, .4f, .7f})
    {
        Settings s = plain(); s.mode = Matrix; s.space = sp; s.dwell = 1; s.spread = .6f; const V x = chord(64, 1); e.prepare(SR); Out o = run(e, s, x, x);
        auto at = [&](double t) { return db(rms(o.l, size_t(t * SR), size_t((t + 2) * SR))); };
        double lo = 1e9, hi = -1e9; for (double t = 3; t < 62; t += 2) { lo = std::min(lo, at(t)); hi = std::max(hi, at(t)); }
        std::printf("  Space %2.0f: %.2f dB at 3 s, %.2f at 30 s, %.2f at 60 s; range %.2f dB\n", sp * 100, at(3), at(30), at(60), hi - lo);
        check(std::fabs(at(60) - at(3)) < 1 && at(60) > -40, "holds within 1 dB over 60 s");
    }

    std::printf("runaway: a loud loop of noise bursts, Dwell 100, every mode, 30 s\n");
    for (int m = 0; m < 4; m++)
    {
        V x = zeros(30); for (size_t i = 0; i < x.size(); i++) x[i] = (i / 12000) % 3 == 0 ? .9f * noise() : .8f * float(std::sin(6.2831853 * 55 * i / SR));
        Settings s = plain(); s.mode = m; s.space = .3f; s.dwell = 1; s.preamp = 1; s.spread = 1; e.prepare(SR); Out o = run(e, s, x, x);
        double pk = 0; bool fin = true; for (float v : o.l) { pk = std::max(pk, double(std::fabs(v))); fin = fin && std::isfinite(v); }
        std::printf("  %s: peak %.2f\n", MODE[m], pk); check(fin && pk < 1.0, "bounded");
    }

    std::printf("echo density: peaks over -30 dB of a click, per second of the first 0.5 s (Space 40, Dwell 60)\n");
    for (int m = 0; m < 4; m++)
    {
        Settings s = plain(); s.mode = m; s.space = .4f; s.dwell = .6f; const V x = click(1.6); e.prepare(SR); Out o = run(e, s, x, x);
        V a(o.l.begin(), o.l.begin() + int(.5 * SR)), b(o.l.begin() + int(.5 * SR), o.l.begin() + int(1.0 * SR));
        std::printf("  %-6s %4.0f then %4.0f\n", MODE[m], arrivals(a, .032, .45).size() * 2.0, arrivals(b, .1, .45).size() * 2.0);
    }

    std::printf("Nonlinear: level in eight slices of the swell (dB), Dwell 0, Space 40\n");
    {
        Settings s = plain(); s.mode = Nonlinear; s.space = .4f; const double len = 9473 / spaceClock(.4f); const V x = click(len + .3); e.prepare(SR); Out o = run(e, s, x, x);
        double prev = -200; int rising = 0; std::printf(" ");
        for (int k = 0; k < 8; k++) { const double l = db(rms(o.l, size_t(len * k / 8 * SR) + 212, size_t(len * (k + 1) / 8 * SR) + 300)); std::printf(" %.1f", l); if (l > prev - 1) rising++; prev = l; }
        const double after = db(rms(o.l, size_t((len + .05) * SR), x.size())); std::printf(" | after: %.1f\n", after);
        check(rising >= 7 && after < -80, "swells, then stops");
    }

    double mono0 = 1;
    std::printf("Spread: a click at the left input only, then a mono source\n");
    for (float sp : {0.f, .5f, 1.f})
    {
        Settings s = plain(); s.space = .5f; s.spread = sp; const V x = click(.6), z = zeros(.6); e.prepare(SR); Out o = run(e, s, x, z);
        const double l = rms(o.l, 0, x.size()), r = rms(o.r, 0, x.size());
        std::printf("  Spread %3.0f: left in -> R/L %.1f dB;", sp * 100, db(r / l));
        V mix(x.size()); for (size_t i = 0; i < x.size(); i++) mix[i] = .5f * (o.l[i] + o.r[i]);
        const V n = drums(3, 2.5); e.prepare(SR); Out q = run(e, s, n, n);
        double lr = 0, ll = 0, rr = 0, mm = 0; for (size_t i = 0; i < n.size(); i++) { lr += double(q.l[i]) * q.r[i]; ll += double(q.l[i]) * q.l[i]; rr += double(q.r[i]) * q.r[i]; mm += .25 * (double(q.l[i]) + q.r[i]) * (double(q.l[i]) + q.r[i]); }
        std::printf(" mono source: L/R correlation %.2f, mono sum %.1f dB\n", lr / std::sqrt(ll * rr), 10 * std::log10(mm / (.5 * (ll + rr))));
        if (sp == 0) check(r < l * .001, "no spread: dual mono");
        double pw = 0; for (size_t i = 0; i < n.size(); i++) pw += .25 * (double(q.l[i]) + q.r[i]) * (double(q.l[i]) + q.r[i]);
        if (sp == 0) mono0 = pw;
        if (sp == 1) { std::printf("  mono sum at Spread 100 against Spread 0: %.2f dB\n", 10 * std::log10(pw / mono0)); check(std::fabs(10 * std::log10(pw / mono0)) < 1, "mono safe"); }
    }

    std::printf("levels: wet at Mix 100, Space 34, Dwell 48 (Nonlin 20), Spread 60: drums / chord, dB against the dry\n");
    {
        double lo[2] = {99, 99}, hi[2] = {-99, -99};
        for (int m = 0; m < 4; m++)
        {
            Settings s = plain(); s.mode = m; s.space = .34f; s.dwell = .48f; s.spread = .6f; s.filter = .8f; s.grit = .24f;
            std::printf("  %-6s", MODE[m]);
            for (int k = 0; k < 2; k++) { const V x = k ? chord(6, 5) : drums(6, 5); e.prepare(SR); Out o = run(e, s, x, x); const double l = db(std::sqrt((std::pow(rms(o.l, SR, x.size()), 2) + std::pow(rms(o.r, SR, x.size()), 2)) / 2) / rms(x, SR, x.size())); std::printf(" %6.1f", l); lo[k] = std::min(lo[k], l); hi[k] = std::max(hi[k], l); }
            std::printf("\n");
        }
        check(hi[0] - lo[0] < 3 && hi[1] - lo[1] < 3, "modes within 3 dB, drums and chord");
    }

    std::printf("Space sweep: pitch of a held 1 kHz tone while Space moves from 30 to 40 and back\n");
    {
        Settings s = plain(); s.space = .3f; const V x = tone(1000, .1, 5.9, 6); e.prepare(SR);
        Out o = run(e, s, x, x, 128, [](size_t at, Settings& z) { z.space = at < size_t(2 * SR) || at > size_t(4 * SR) ? .3f : .4f; });
        // the law: while the clock falls, what was written faster is read slower
        auto rough = [&](double a, double b) { double m = 0; for (size_t i = size_t(a * SR); i < size_t(b * SR); i++) m = std::max(m, double(std::fabs(o.l[i] - 2 * o.l[i - 1] + o.l[i - 2]))); return m / std::max(1e-9, rms(o.l, size_t(a * SR), size_t(b * SR))); };
        const double still = rough(1.0, 1.9), moving = rough(2.0, 2.6);
        std::printf("  roughness still %.4f, moving %.4f (a click would be ten times)\n", still, moving);
        check(moving < 2.5 * still, "no zipper");
    }

    std::printf("LFO: clock range in octaves by Amount (Rate 2 Hz), FM extremes, Lorenz\n");
    for (float am : {.14f, .5f, 1.f})
    {
        Settings s = plain(); s.amount = am; s.rate = 2; const V x = zeros(2); e.prepare(SR); float lo = 1e9f, hi = 0; V a(128), b(128);
        for (size_t at = 0; at + 128 <= x.size(); at += 128) { e.process(s, &x[at], &x[at], a.data(), b.data(), 128); if (at > 24000) { lo = std::min(lo, e.clockNow()); hi = std::max(hi, e.clockNow()); } }
        std::printf("  Amount %3.0f: %.2f octaves peak to peak\n", am * 100, std::log2(hi / lo));
    }
    {
        bool fin = true; double pk = 0; const V x = chord(6, 6);
        for (int w = 0; w < 2; w++) for (float fr : {.5f, 30.f, 600.f}) { Settings s = plain(); s.wave = w; s.amount = 1; s.rate = 12; s.fmAmt = 1; s.fmRate = fr; s.dwell = .7f; e.prepare(SR); Out o = run(e, s, x, x); for (float v : o.l) { fin = fin && std::isfinite(v); pk = std::max(pk, double(std::fabs(v))); } }
        std::printf("  FM full, both waves: peak %.2f\n", pk); check(fin && pk < 1, "FM extremes bounded");
        Settings s = plain(); s.wave = Random; s.rate = 1; s.amount = .5f; e.prepare(SR); V a(128), b(128), z(128, 0.f);
        float lo = 2, hi = -2, lastv = 9; int still = 0, worstStill = 0, turns = 0; bool up = true;
        for (int k = 0; k < int(120 * SR / 128); k++) { e.process(s, z.data(), z.data(), a.data(), b.data(), 128); const float v = e.lfoValue(); lo = std::min(lo, v); hi = std::max(hi, v); if (std::fabs(v - lastv) < 1e-6f) still++; else still = 0; worstStill = std::max(worstStill, still); if ((v > lastv) != up) { up = !up; turns++; } lastv = v; }
        std::printf("  Random, 120 s at 1 Hz: %.2f .. %.2f, %.2f turns a second, longest standstill %.0f ms\n", lo, hi, turns / 240.0, worstStill * 128 / 48.0);
        check(lo < -.5f && hi > .5f && worstStill < 40, "never stuck");
    }

    std::printf("tempo lock: the sixth tap (longest line in Matrix) on the note\n");
    for (int m = 0; m < 4; m++) for (double t : {.125, .25, .5, 1.0})
    {
        Settings s = plain(); s.mode = m; s.syncSec = float(t); const V x = click(t * (m == Nonlinear ? 3 : 1) + .2); e.prepare(SR); Out o = run(e, s, x, x);
        const double fc = e.clockNow(), want = beatStages(m) / fc;
        size_t c = size_t(want * SR) + 212, k = c; const size_t span = size_t(.008 * SR + 3 * SR / fc);
        for (size_t i = c > span ? c - span : 0; i < c + span && i < o.l.size(); i++) if (std::fabs(o.l[i]) > std::fabs(o.l[k])) k = i;
        const double got = (double(k) - 212) / SR, conv = got - want;
        std::printf("  %-6s %4.0f ms: clock %5.0f Hz, line %.1f ms, heard %.1f ms\n", MODE[m], t * 1000, fc, want * 1000, got * 1000);
        check(std::fabs(want / t - 1) < .002 && conv > -.001 && conv < 6 / fc + .0015, "on the beat");
    }

    std::printf("clicks: things switched while a soft sine plays (largest second difference against standing still)\n");
    {
        const V x = tone(200, .2, 3.9, 4);
        auto rough = [&](std::function<void(size_t, Settings&)> mv) { Settings s = plain(); s.mix = .5f; s.dwell = .4f; s.space = .3f; s.spread = .5f; e.prepare(SR); Out o = run(e, s, x, x, 128, mv); double m = 0; for (size_t i = size_t(SR); i < size_t(3.8 * SR); i++) m = std::max(m, double(std::fabs(o.l[i] - 2 * o.l[i - 1] + o.l[i - 2]))); return m; };
        const double base = rough(nullptr);
        auto step = [&](const char* n, std::function<void(Settings&, int)> f) { const double m = rough([&](size_t at, Settings& s) { f(s, int(at / 12000)); }); std::printf("  %-8s x%.1f\n", n, m / base); check(m < 8 * base, n); };
        step("mode", [](Settings& s, int k) { s.mode = k % 4; }); step("engage", [](Settings& s, int k) { s.engage = k & 1; }); step("trails0", [](Settings& s, int k) { s.engage = k & 1; s.trails = false; });
        step("freeze", [](Settings& s, int k) { s.freeze = k & 1; }); step("morph", [](Settings& s, int k) { s.morph = k & 1; s.toDwell = .5f; s.toMix = .3f; s.rise = .01f; s.fall = .01f; });
        step("mix", [](Settings& s, int k) { s.mix = k & 1; }); step("filter", [](Settings& s, int k) { s.filter = k & 1 ? .3f : 1.f; }); step("spread", [](Settings& s, int k) { s.spread = k & 1; }); step("drykill", [](Settings& s, int k) { s.dryKill = k & 1; }); step("space", [](Settings& s, int k) { s.space = k & 1 ? .25f : .45f; });
        { int last = 0; step("preset", [&e, &last](Settings& s, int k) { if (k == last) return; last = k; e.snap(); s.space = k & 1 ? .1f : .5f; s.mode = k % 4; s.mix = k & 1 ? .3f : .7f; s.dwell = k & 1 ? .2f : .7f; }); }
    }

    std::printf("a preset pick does not bring the old tail: loud chord, then silence, then snap\n");
    { Settings s = plain(); s.mode = Matrix; s.dwell = .95f; const V x = chord(5, 1); e.prepare(SR); Out o = run(e, s, x, x, 128, [&e](size_t at, Settings&) { if (at == size_t(2 * SR) / 128 * 128) e.snap(); }); const double a = db(rms(o.l, size_t(1.5 * SR), size_t(1.9 * SR))), b = db(rms(o.l, size_t(2.1 * SR), size_t(3 * SR))); std::printf("  before %.0f dB, after %.0f dB\n", a, b); check(b < -100, "cleared"); }

    std::printf("bypass, blocks, silence\n");
    { const V x = chord(2, 1), y = drums(2, 1); Settings s = plain(); s.engage = false; s.trails = false; e.prepare(SR); Out o = run(e, s, x, y); double m = 0; for (size_t i = 4800; i < x.size(); i++) m = std::max({m, double(std::fabs(o.l[i] - x[i])), double(std::fabs(o.r[i] - y[i]))}); check(m == 0, "switched off without trails: the input, bit for bit"); }
    { const V x = drums(3, 2.5); Settings s; s.dwell = .7f; s.amount = .5f; s.grit = .5f; s.mode = Nonlinear; e.prepare(SR); Out a = run(e, s, x, x, 512); e.prepare(SR); Out b = run(e, s, x, x, 37); double m = 0; for (size_t i = 0; i < x.size(); i++) m = std::max(m, double(std::fabs(a.l[i] - b.l[i]))); check(m < 1e-6, "block size does not change the sound"); }
    for (int m = 0; m < 4; m++) { Settings s; s.mode = m; s.dwell = .7f; s.grit = 1; s.space = .7f; const V x = drums(40, 2); e.prepare(SR); Out o = run(e, s, x, x); const double t = db(rms(o.l, size_t(38 * SR), x.size())); std::printf("  %-6s Dwell 70, 36 s after the input: %.0f dB\n", MODE[m], t); check(t < -90, "silent when it should be"); }

    std::printf("anything at all, at four sample rates\n");
    { uint32_t q = 7; auto rnd = [&] { q = q * 1664525u + 1013904223u; return (q >> 8) / 16777216.f; }; double worst = 0; bool fine = true;
      for (float rate : {22050.f, 44100.f, 48000.f, 96000.f}) { Engine z; z.prepare(rate); Settings s; V l(256), r(256), a(256), b(256); int wasRaw = 0;
        for (int k = 0; k < 2500; k++) { if (k % 9 == 0) { s = Settings(); s.space = rnd(); s.mix = rnd(); s.preamp = rnd(); s.filter = rnd(); s.dwell = rnd(); s.rate = .05f + 12 * rnd(); s.amount = rnd(); s.spread = rnd(); s.grit = rnd(); s.fmAmt = rnd(); s.fmRate = .5f + 600 * rnd(); s.smear = rnd(); s.duck = rnd(); s.lowcut = 20 + 1200 * rnd(); s.mode = int(rnd() * 4); s.wave = int(rnd() * 2); s.engage = rnd() > .2f; s.trails = rnd() > .5f; s.freeze = rnd() > .85f; s.morph = rnd() > .5f; s.toSpace = rnd() * 2 - 1; s.toDwell = rnd(); s.modDwell = rnd() * 2 - 1; s.modFilter = rnd() * 2 - 1; s.syncSec = rnd() > .7f ? .05f + rnd() * 3 : 0; s.stick = rnd(); s.slip = rnd(); s.wires = rnd(); s.drop = rnd(); s.back = rnd(); s.starve = rnd(); s.cross = rnd(); if (rnd() > .8f) z.snap(); }
          for (int i = 0; i < 256; i++) { l[i] = (rnd() * 2 - 1) * (k % 50 == 0 ? 8.f : .7f); r[i] = k % 91 == 0 && i == 3 ? NAN : l[i] * .5f; }
          const int n = 1 + int(rnd() * 255); z.process(s, l.data(), r.data(), a.data(), b.data(), n); const bool raw = !s.engage && !s.trails; if (raw) wasRaw = 60; else if (wasRaw) --wasRaw;
          for (int i = 0; i < n; i++) { if (!raw && !wasRaw && k % 9 > 3) { fine = fine && std::isfinite(a[i]) && std::isfinite(b[i]); worst = std::max(worst, double(std::fabs(a[i]))); } } } }
      std::printf("  loudest %.2f\n", worst); check(fine && worst < 1.2, "always finite and bounded"); }

    std::printf("bends: how much each changes the sound (difference against stock, dB under the stock)\n");
    {
        const V x = drums(6, 5); const char* nm[7] = {"Stick", "Slip", "Wires", "Drop", "Back", "Starve", "Cross"};
        for (int m = 0; m < 4; m++)
        {
            Settings s; s.mode = m; s.spread = .6f; if (m == Nonlinear) s.dwell = .5f; e.prepare(SR); Out a = run(e, s, x, x); std::printf("  %-6s", MODE[m]);
            for (int b = 0; b < 7; b++)
            {
                Settings t = s; float* f[7] = {&t.stick, &t.slip, &t.wires, &t.drop, &t.back, &t.starve, &t.cross}; *f[b] = .8f;
                V r = x; if (b == 6) r = zeros(6);                       // Cross shows with the two sides unequal
                e.prepare(SR); Out u = run(e, s, x, r); Out o = run(e, t, x, r); if (b == 6) { e.prepare(SR); u = run(e, s, x, r); e.prepare(SR); o = run(e, t, x, r); }
                else { e.prepare(SR); u = run(e, s, x, x); e.prepare(SR); o = run(e, t, x, x); }
                V d(x.size()); double pk = 0; for (size_t i = 0; i < x.size(); i++) { d[i] = std::hypot(o.l[i] - u.l[i], o.r[i] - u.r[i]); pk = std::max(pk, double(std::fabs(o.l[i]))); }
                const double df = db(rms(d, 0, x.size()) / rms(u.l, 0, x.size())); std::printf("  %s %.0f", nm[b], df);
                check(pk < 1.0 && df > -26, nm[b]);
            }
            std::printf("\n");
        }
    }

    std::printf("speed (this computer, one core, %% of real time)\n");
    for (int m = 0; m < 4; m++) { V x = drums(20, 20); Settings s; s.mode = m; s.space = 0; s.amount = .6f; s.fmAmt = .5f; s.smear = 1; s.grit = 1; s.spread = 1; s.stick = .5f; s.back = .5f; s.drop = .5f; e.prepare(SR); const auto t = std::chrono::steady_clock::now(); run(e, s, x, x); const double d = std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count() / 20 * 100; std::printf("  %-6s shortest Space, everything on: %.2f %%\n", MODE[m], d); check(d < 4, "under 4 %"); }
    std::printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}
