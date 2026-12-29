// sz_engine.h - Scatterz's sound.
//
//   in -> preamp (both paths) -+------------------------------------------------ dry ------------------------> mix -> out
//                              +-> treble up -> send limiter -> anti-alias -> CORE at its own clock fc
//                                  -> reconstruction -> treble down -> low cut -> 2-pole low-pass -> wet ------^
//
// The core holds fixed numbers of samples ("stages"). Space moves the core's CLOCK, so every delay stretches together,
// the bandwidth falls and the pitch of whatever is inside bends, as on tape. Four octaves: 48 kHz down to 3 kHz.
// Tap positions in stages: 396 662 1194 1726 2790 3328.
//   X1         six taps at equal level, the sixth fed back          X2   the same, twice as long
//   Matrix     8 lines (4 a side), 4x4 Hadamard feedback, lossless at Dwell 100
//   Nonlinear  16 taps that get louder towards the end, fed back from the sixth
//
// All buffers are allocated in prepare(). No allocation, locks or calls out of process().
// MIT, (c) 2026 GreasyCratez.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace sz {

enum Mode { X1, X2, Matrix, Nonlinear };
enum Wave { Sine, Random };

constexpr int kTaps = 16;
constexpr int kStage[kTaps] = {396, 662, 1194, 1726, 2790, 3328,          // the published six
                               3911, 4513, 5087, 5749, 6353, 6977, 7561, 8219, 8837, 9473};   // ours, further out (odd, uneven)
constexpr int kMat[4] = {1193, 1723, 2789, 3323};                          // the four longest, nudged to primes
constexpr float kClockTop = 48000.f, kClockMin = 2000.f, kClockMax = 64000.f;

// stages to the "sixth tap" of a mode: what Sync puts on the beat
inline int beatStages(int mode) { return mode == X2 ? 6656 : mode == Matrix ? kMat[3] : 3328; }
inline float spaceClock(float space) { return kClockTop * std::exp2(-4.f * space); }

struct Settings
{
    float level = 1;                     // output gain
    float space = .35f, mix = .5f, preamp = .333f, filter = .8f, dwell = .45f, rate = .5f /*Hz*/, amount = .1f;
    float spread = .5f, grit = .3f, fmAmt = 0, fmRate = 20 /*Hz*/;
    float modSpace = 1, modDwell = 0, modFilter = 0, modMix = 0, modPreamp = 0;     // -1..1
    float rise = .8f, fall = 1.2f;       // seconds
    float toSpace = 0, toDwell = 0, toFilter = 0, toMix = 0;                      // -1..1, added when the morph is up
    float smear = 0, duck = 0, lowcut = 20 /*Hz*/;
    float syncSec = 0;                   // > 0: the sixth tap lands on this time and Space is ignored
    int mode = X1, wave = Sine;
    bool engage = true, trails = true, freeze = false, morph = false, dryKill = false, monoIn = false;
    // the bends, all 0 = the stock pedal
    float stick = 0, slip = 0, wires = 0, drop = 0, back = 0, starve = 0, cross = 0;
};

inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
inline float flush(float v) { return std::fabs(v) < 1e-15f ? 0.f : v; }
// identity up to a, then a smooth knee that never passes a + b
inline float knee(float x, float a, float b)
{
    const float m = std::fabs(x);
    if (m <= a) return x;
    const float u = (m - a) / b;
    return std::copysign(a + b * u / (1 + u), x);
}

struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void lowpass(float f, float q, float sr)
    {
        const float k = std::tan(3.14159265f * clampf(f / sr, .0002f, .48f)), n = 1 / (1 + k / q + k * k);
        b0 = k * k * n; b1 = 2 * b0; b2 = b0; a1 = 2 * (k * k - 1) * n; a2 = (1 - k / q + k * k) * n;
    }
    float run(float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void clear() { z1 = z2 = 0; }
    void tidy() { z1 = flush(z1); z2 = flush(z2); }
};

struct Line
{
    std::vector<float> b;
    int mask = 0;
    void size(int n) { int s = 1; while (s < n) s <<= 1; b.assign(size_t(s), 0.f); mask = s - 1; }
    void clear() { std::fill(b.begin(), b.end(), 0.f); }
    float at(int w, int d) const { return b[size_t((w - d) & mask)]; }
    void put(int w, float v) { b[size_t(w & mask)] = v; }
};

// preamp: exactly linear below the knee, a soft bend above; the bend alone is antialiased (first-order ADAA)
struct PreSat
{
    float x1 = 0, f1 = 0;
    static constexpr float A = .55f, B = 1.15f;                    // bend starts at A, never passes A + B
    static float bend(float x)                                    // what the clipper takes away (odd)
    {
        const float m = std::fabs(x);
        if (m <= A) return 0;
        const float u = m - A, c = u < 2 * B ? A + u - u * u / (4 * B) : A + B;
        return std::copysign(c, x) - x;
    }
    static float prim(float x)                                    // its integral (even)
    {
        const float m = std::fabs(x);
        if (m <= A) return 0;
        const float u = m - A;
        if (u < 2 * B) return -u * u * u / (12 * B);
        const float e = 2 * B, v = u - e;                          // beyond: bend = B - u
        return -e * e * e / (12 * B) - B * v - v * v / 2;
    }
    float run(float x)
    {
        const float f = prim(x), d = x - x1;
        const float g = std::fabs(d) > 1e-4f ? (f - f1) / d : bend(.5f * (x + x1));
        x1 = x; f1 = f;
        return x + g;
    }
    void clear() { x1 = f1 = 0; }
};

class Engine
{
public:
    static constexpr int kBlock = 8;

    void prepare(float rate)
    {
        sr = rate > 8000 ? rate : 44100;
        for (auto& l : line) l.size(16384);
        for (auto& side : mat) for (auto& l : side) l.size(4096);
        for (auto& side : ap) for (int i = 0; i < 4; i++) side[i].size(512);
        reset();
    }

    void reset()
    {
        clearCore();
        for (int c = 0; c < 2; c++) { sat[c].clear(); dc[c] = dcx[c] = 0; emph[c] = deemph[c] = 0; for (auto& q : aa[c]) q.clear(); rec[c].clear(); lc[c] = lp1[c] = lp2[c] = 0; std::memset(hin[c], 0, sizeof hin[c]); std::memset(hout[c], 0, sizeof hout[c]); }
        phase = 0; lfoPhase = fmPhase = 0; lx = .1f; ly = 0; lz = 20; morphPos = 0; env = duckEnv = noiseEnv = 0; rng = 0x2545f491u;
        snapped = true; gFade.to(1, true); dirty = false; blockLeft = 0; mode = -1; stickAt = 0; slipLeft = 0;
    }

    // a program was picked: fade the old tail away, clear it, jump to the new values
    void snap() { pendingSnap = true; }

    float lfoValue() const { return lfoOut; }
    float clockNow() const { return fcNow; }
    float morphNow() const { return morphPos; }

    void process(const Settings& s, const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        for (int i = 0; i < n;)
        {
            if (blockLeft <= 0) { control(s); blockLeft = kBlock; }
            const int m = std::min(blockLeft, n - i);
            run(s, inL + i, inR + i, outL + i, outR + i, m);
            i += m; blockLeft -= m;
        }
    }

private:
    float sr = 44100;
    Line line[2], mat[2][4], ap[2][4];
    int w = 0;                                             // the core's write position (core samples)
    PreSat sat[2];
    float dc[2]{}, dcx[2]{}, emph[2]{}, deemph[2]{}, lc[2]{}, lp1[2]{}, lp2[2]{}, loopLp[2][4]{}, loopHp[2][4]{};
    Biquad aa[2][2], rec[2];
    float hin[2][4]{}, hout[2][4]{};
    float phase = 0, inc = 1, incStep = 0;
    int blockLeft = 0, mode = -1;
    bool snapped = true, pendingSnap = false, dirty = false;
    float log2fc = 14, fcNow = 16000;
    float lfoPhase = 0, fmPhase = 0, lx = .1f, ly = 0, lz = 20, lfoOut = 0;
    float morphPos = 0, env = 0, duckEnv = 0, noiseEnv = 0;
    uint32_t rng = 1;
    // smoothed block values and their per-sample steps
    struct Smooth { float t = 0, u = 0, v = 0; void to(float x, bool jump) { t = x; if (jump) u = v = x; } float next(float a) { u += a * (t - u); v += a * (u - v); return v; } };
    Smooth gPre, gDry, gWet, gSend, gCut, gLevel, gRaw, gFade;
    float smA = .01f, smSend = .002f;
    // core settings, per block
    float fbGain = .5f, fbA = .5f, fbT = .5f, dampT = 1, spreadA = 0, spreadT = 0, smearT = 0, damp = 1, spread = 0, smear = 0, lpK = .5f, hpK = .01f, grit = 0;
    float emphK = .3f, lcK = .002f, lcMix = 0;
    float bStick = 0, bSlip = 0, bWires = 0, bDrop = 0, bBack = 0, bStarve = 0, bCross = 0;
    int stickAt = 0, stickLeft = 0, slipLeft = 0, dropBit = 8;
    float dropAmt = 0;
    bool frozen = false, jumpCore = true;

    float rnd() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return float(rng >> 8) * (1.f / 16777216.f); }

    void clearCore()
    {
        for (auto& l : line) l.clear();
        for (auto& side : mat) for (auto& l : side) l.clear();
        for (auto& side : ap) for (auto& l : side) l.clear();
        std::memset(loopLp, 0, sizeof loopLp); std::memset(loopHp, 0, sizeof loopHp);
        w = 0;
    }

    void stepLfo(const Settings& s, float dt)
    {
        fmPhase += s.fmRate * dt; fmPhase -= std::floor(fmPhase);
        float speed = 1;
        if (s.fmAmt > 0) speed = 1 + s.fmAmt * s.fmAmt * 14 * std::sin(6.2831853f * fmPhase);
        if (s.wave == Sine)
        {
            lfoPhase += s.rate * speed * dt; lfoPhase -= std::floor(lfoPhase);
            // FM also reaches the output a little, so that at depth it rings like two operators
            lfoOut = std::sin(6.2831853f * (lfoPhase + (s.fmAmt > 0 ? .12f * s.fmAmt * std::sin(6.2831853f * fmPhase) : 0.f)));
        }
        else
        {
            // Lorenz: one swing of x is about .75 of its time unit
            float h = std::min(.2f, s.rate * .75f * std::fabs(speed) * dt);
            const int steps = 1 + int(h / .008f);
            h /= float(steps);
            for (int i = 0; i < steps; i++)
            {
                const float dx = 10 * (ly - lx), dy = lx * (28 - lz) - ly, dz = lx * ly - 2.6666667f * lz;
                lx += h * dx; ly += h * dy; lz += h * dz;
            }
            if (!(std::fabs(lx) < 100 && std::fabs(ly) < 100 && std::fabs(lz) < 200) || (std::fabs(lx) < 1e-3f && std::fabs(ly) < 1e-3f)) { lx = 1; ly = 1; lz = 20; }
            lfoOut = clampf(lx / 20.f, -1.f, 1.f);
        }
    }

    void control(const Settings& s)
    {
        const float dt = kBlock / sr;
        const bool jump = snapped;
        // mode or program change: 6 ms down, clear, 12 ms up
        bool switching = s.mode != mode || pendingSnap;
        smA = 1 - std::exp(-1 / (.0025f * sr)); smSend = 1 - std::exp(-1 / (.006f * sr));
        if (mode < 0) { mode = s.mode; pendingSnap = false; switching = false; }
        bool newClock = jump;
        if (switching)
        {
            gFade.to(0, false);
            if (gFade.v < .002f)
            {
                clearCore();
                for (int c = 0; c < 2; c++) { for (auto& q : aa[c]) q.clear(); rec[c].clear(); lc[c] = lp1[c] = lp2[c] = 0; emph[c] = deemph[c] = 0; std::memset(hin[c], 0, sizeof hin[c]); std::memset(hout[c], 0, sizeof hout[c]); }
                mode = s.mode;
                if (pendingSnap) { newClock = true; morphPos = 0; lfoPhase = 0; }
                pendingSnap = false;
                jumpCore = true;
                gSend.u = gSend.v = 0;                              // what goes into the empty lines starts softly
                gFade.to(1, false);
            }
        }
        else gFade.to(1, jump);

        // the morph: a straight ramp, smoothed at both ends where it is used
        const float want = s.morph ? 1.f : 0.f, secs = s.morph ? s.rise : s.fall;
        morphPos += clampf(want - morphPos, -dt / secs, dt / secs);
        const float m = morphPos * morphPos * (3 - 2 * morphPos);
        stepLfo(s, dt);
        const float mod = lfoOut * s.amount;

        const float space = clampf(s.space + m * s.toSpace, 0, 1);
        const float dwell = clampf(s.dwell + m * s.toDwell + mod * s.modDwell * .5f, 0, 1);
        const float filt = clampf(s.filter + m * s.toFilter + mod * s.modFilter * .5f, 0, 1);
        const float mix = clampf(s.mix + m * s.toMix + mod * s.modMix * .5f, 0, 1);
        const float pre = clampf(s.preamp + mod * s.modPreamp * .4f, 0, 1);

        // ---- the clock ----
        float base;
        if (s.syncSec > 0)
        {
            float t = s.syncSec;
            const float st = float(beatStages(mode));
            while (st / t > kClockMax) t *= 2;
            while (st / t < kClockMin) t *= .5f;
            base = std::log2(st / t);
        }
        else base = std::log2(spaceClock(space));
        if (newClock) log2fc = base; else log2fc += (base - log2fc) * (1 - std::exp(-dt / .07f));
        // turned up, the wiggle is about two octaves either way; low on the knob it is a few cents
        const float depth = s.amount * s.amount * s.amount * 1.6f + s.amount * s.amount * .15f;
        float l = log2fc + lfoOut * depth * s.modSpace;
        bSlip = s.slip;
        if (slipLeft > 0) { slipLeft--; l -= 1; }
        else if (bSlip > 0 && rnd() < bSlip * bSlip * dt * 14) slipLeft = int((.01f + .09f * rnd()) / dt);
        l = clampf(l, std::log2(kClockMin * .7f), std::log2(kClockMax * 1.05f));
        const float fc = std::exp2(l);
        fcNow = fc;
        const float ni = fc / sr;
        if (newClock) { inc = ni; incStep = 0; } else incStep = (ni - inc) / kBlock;

        // ---- the converters' filters ----
        grit = s.grit;
        const float fmin = std::min(fc, sr);
        const float fa = fmin * (.44f + grit * grit * .9f);
        const float fr = std::min(fc * (.47f + grit * .9f), sr * .47f);
        for (int c = 0; c < 2; c++) { aa[c][0].lowpass(std::min(fa, sr * .47f), .541f, sr); aa[c][1].lowpass(std::min(fa, sr * .47f), 1.307f, sr); rec[c].lowpass(fr, .707f, sr); aa[c][0].tidy(); aa[c][1].tidy(); rec[c].tidy(); lp1[c] = flush(lp1[c]); lp2[c] = flush(lp2[c]); lc[c] = flush(lc[c]); emph[c] = flush(emph[c]); deemph[c] = flush(deemph[c]); }
        emphK = 1 - std::exp(-6.2831853f * 2600 / sr);
        lcMix = s.lowcut > 21 ? 1.f : 0.f;
        lcK = 1 - std::exp(-6.2831853f * s.lowcut / sr);

        // ---- the core ----
        frozen = s.freeze;
        spreadT = s.spread;
        smearT = s.smear;
        float g;
        if (mode == Matrix) g = 1 - (1 - dwell) * (1 - dwell);
        else if (mode == Nonlinear) g = dwell * .98f;
        else g = std::pow(dwell, 1.2f) * 1.16f;                                  // the top of the knob runs away into the clipper
        if (frozen) g = 1;
        fbT = g;
        dampT = frozen ? 0 : clampf((1 - g) * 7, 0, 1);                           // the loop filters leave as the loop closes
        if (mode == X1 || mode == X2) dampT = frozen ? 0 : clampf(1.f - std::max(0.f, g - 1.f) * 2, .6f, 1);
        if (jump || jumpCore) { fbGain = fbA = fbT; damp = dampT; spread = spreadA = spreadT; smear = smearT; jumpCore = false; }
        lpK = 1 - std::exp(-6.2831853f * .24f);                                   // in the core's own time: they move with Space
        hpK = 1 - std::exp(-6.2831853f * .006f);
        bStick = s.stick; bWires = s.wires; bDrop = s.drop; bBack = s.back; bStarve = s.starve; bCross = s.cross;
        if (bStick > 0)
        {
            if (stickLeft <= 0 && rnd() < bStick * dt * 6) { stickLeft = int(fc * (.12f + .5f * bStick * rnd())); stickAt = w; }
        }
        else stickLeft = 0;
        if (bDrop > 0 && rnd() < dt * 5) dropBit = 5 + int(rnd() * 6);
        dropAmt = bDrop;

        // ---- gains ----
                const float preDb = -12 + 36 * pre;
        const float starveG = 1 + bStarve * 2.5f;
        gPre.to(std::pow(10.f, preDb / 20) * starveG, jump);
        const float a = mix * 1.5707963f;
        float dry = std::cos(a), wet = std::sin(a);
        if (mix > .999f) dry = 0;
        if (mix < .001f) wet = 0;
        if (s.dryKill) dry = 0;
        const float eng = s.engage ? 1.f : 0.f;
        // fully bypassed without trails: empty the core once, so nothing old comes back later
        if (!s.engage && !s.trails && gRaw.v > .999f) { if (dirty) { clearCore(); dirty = false; } }
        else dirty = true;
        float raw = 0;
        if (!s.engage && !s.trails) raw = 1;
        if (!s.engage && s.trails) dry = 1;                                      // bypassed with trails: the dry at unity, the tail on top
        gRaw.to(raw, jump);
        gDry.to(dry, jump);
        // loudness: more feedback and the matrix's many echoes are taken back out
        const float gg = std::min(g, 1.f);
        float cmp;
        if (mode == X1) cmp = 1.11f * std::sqrt(1 - .72f * gg * gg);
        else if (mode == X2) cmp = .93f * std::sqrt(1 - .72f * gg * gg);
        else if (mode == Matrix) cmp = 1.41f * std::sqrt(1.02f - .86f * gg * gg);
        else cmp = 1.05f * std::sqrt(1 - .6f * gg * gg);
        if (frozen) cmp = .55f;
        gWet.to(wet * cmp * clampf(filt / .08f, 0, 1), jump);
        gSend.to(frozen ? 0.f : eng, jump);
        // the filter: 10 Hz .. past hearing
        const float cf = 4.f * std::exp2(filt * 12.7f);
        gCut.to(cf >= sr * .45f ? 1.f : 1 - std::exp(-6.2831853f * cf / sr), jump);
        gLevel.to(s.level, jump);
        snapped = false;
    }

    static float hermite(const float* h, float t)
    {
        const float c1 = .5f * (h[2] - h[0]), c2 = h[0] - 2.5f * h[1] + 2 * h[2] - .5f * h[3], c3 = .5f * (h[3] - h[0]) + 1.5f * (h[1] - h[2]);
        return ((c3 * t + c2) * t + c1) * t + h[1];
    }

    // one tap of a mode's line, with what the bends do to reading it
    float tap(const Line& l, int d)
    {
        int at = w;
        if (stickLeft > 0 && (mode == Matrix ? d >= kMat[2] : mode == Nonlinear ? d >= kStage[12] : d == kStage[2] || d == kStage[2] * 2 || d == kStage[4] || d == kStage[4] * 2)) at = stickAt + (w - stickAt) % 700;
        float v = l.at(at, d);
        if (dropAmt > 0)
        {
            const int dd = d & ~(1 << dropBit);
            v += (l.at(at, std::max(1, dd)) - v) * dropAmt;
        }
        if (bBack > 0)
        {
            // two readers run towards the write head, half a turn apart: the sound comes out backwards
            constexpr int G = 2048;
            const int p = w & (G - 1), q = (p + G / 2) & (G - 1);
            const float wp = 1 - std::fabs(p - G / 2) / float(G / 2);
            const float r = wp * l.at(w, d / 2 + 2 * p) + (1 - wp) * l.at(w, d / 2 + 2 * q);
            v += (r - v) * bBack;
        }
        return v;
    }

    float diffuse(int c, float x)
    {
        static const int len[2][4] = {{89, 131, 197, 283}, {97, 139, 211, 269}};
        float y = x;
        for (int i = 0; i < 4; i++)
        {
            Line& a = ap[c][i];
            const float d = a.at(w, len[c][i]), v = y + .66f * d;
            a.put(w, flush(v));
            y = d - .66f * v;
        }
        return x + (y - x) * smear;
    }

    // the loop's mild low-pass and high-pass; damp 0 = straight through
    float loop(int c, int i, float x)
    {
        loopLp[c][i] = flush(loopLp[c][i] + lpK * (x - loopLp[c][i]));
        loopHp[c][i] = flush(loopHp[c][i] + hpK * (loopLp[c][i] - loopHp[c][i]));
        return x + (loopLp[c][i] - loopHp[c][i] - x) * damp;
    }

    void core(const float* in, float* out)
    {
        fbA += (fbT - fbA) * .004f; fbGain += (fbA - fbGain) * .004f;
        if (std::fabs(fbT - fbGain) < 1e-4f && std::fabs(fbT - fbA) < 1e-4f) fbGain = fbA = fbT;   // lossless means exactly 1
        damp += (dampT - damp) * .004f;
        spreadA += (spreadT - spreadA) * .003f; spread += (spreadA - spread) * .003f;
        smear += (smearT - smear) * .003f;
        const float x[2] = {diffuse(0, in[0]), diffuse(1, in[1])};
        const float s = spread;
        if (mode == X1 || mode == X2)
        {
            const int mult = mode == X2 ? 2 : 1;
            float odd[2], even[2], fb[2];
            for (int c = 0; c < 2; c++)
            {
                float t[6];
                for (int i = 0; i < 6; i++) t[i] = tap(line[c], kStage[i] * mult);
                odd[c] = t[0] + t[2] + t[4]; even[c] = t[1] + t[3] + t[5];
                float f = t[5];
                if (bWires > 0) f += (t[1] - f) * bWires;
                fb[c] = loop(c, 0, f);
            }
            for (int c = 0; c < 2; c++)
            {
                const float f = fb[c] + (fb[c ^ 1] - fb[c]) * bCross;
                line[c].put(w, flush(knee(x[c] + fbGain * f, .9f, .35f)));
            }
            // Spread hands the even taps of the left and the odd taps of the right across: mono sum unchanged
            out[0] = (odd[0] + even[0] * (1 - s) + odd[1] * s) * .34f;
            out[1] = (even[1] + odd[1] * (1 - s) + even[0] * s) * .34f;
        }
        else if (mode == Matrix)
        {
            float d[2][4], y[2][4];
            for (int c = 0; c < 2; c++)
            {
                for (int i = 0; i < 4; i++) d[c][i] = tap(mat[c][i], kMat[i]);
                const float a = d[c][0] + d[c][1], b = d[c][0] - d[c][1], e = d[c][2] + d[c][3], f = d[c][2] - d[c][3];
                y[c][0] = .5f * (a + e); y[c][1] = .5f * (b + f); y[c][2] = .5f * (a - e); y[c][3] = .5f * (b - f);
                if (bWires > 0) { const float p = y[c][1], q = y[c][3]; y[c][1] += (q - p) * bWires; y[c][3] += (-p - q) * bWires; }
            }
            for (int c = 0; c < 2; c++)
                for (int i = 0; i < 4; i++)
                {
                    float f = loop(c, i, y[c][i]);
                    if (bCross > 0) f += (y[c ^ 1][i] - f) * bCross;
                    mat[c][i].put(w, flush(knee(x[c] * (i & 1 ? -.5f : .5f) + fbGain * f, .9f, .35f)));
                }
            const float o0 = d[0][0] + d[0][2], e0 = d[0][1] + d[0][3], o1 = d[1][0] + d[1][2], e1 = d[1][1] + d[1][3];
            out[0] = (o0 + e0 * (1 - s) + o1 * s) * .55f;
            out[1] = (e1 + o1 * (1 - s) + e0 * s) * .55f;
        }
        else
        {
            // the swell: each tap louder than the one before
            static const float gain[kTaps] = {.020f, .037f, .086f, .141f, .265f, .333f, .411f, .492f, .572f, .663f, .750f, .842f, .932f, 1.03f, 1.13f, 1.23f};
            float odd[2], even[2], fb[2];
            for (int c = 0; c < 2; c++)
            {
                float o = 0, e = 0;
                for (int i = 0; i < kTaps; i++) { const float t = tap(line[c], kStage[i]) * gain[i]; if (i & 1) e += t; else o += t; }
                odd[c] = o; even[c] = e;
                float f = tap(line[c], kStage[5]);
                if (bWires > 0) f += (tap(line[c], kStage[1]) - f) * bWires;
                fb[c] = loop(c, 0, f);
            }
            for (int c = 0; c < 2; c++)
            {
                const float f = fb[c] + (fb[c ^ 1] - fb[c]) * bCross;
                line[c].put(w, flush(knee(x[c] + fbGain * f, .9f, .35f)));
            }
            out[0] = (odd[0] + even[0] * (1 - s) + odd[1] * s) * .25f;
            out[1] = (even[1] + odd[1] * (1 - s) + even[0] * s) * .25f;
        }
        w = (w + 1) & 0xffffff;
        if (stickLeft > 0) stickLeft--;
    }

    void run(const Settings& s, const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        for (int i = 0; i < n; i++)
        {
            float raw[2] = {inL[i], inR[i]};
            float safe[2];
            for (int c = 0; c < 2; c++) safe[c] = std::fabs(raw[c]) < 64.f ? raw[c] : 0.f;   // NaN and nonsense stay out
            if (s.monoIn) safe[1] = safe[0];
            const float g = gPre.next(smA), send = gSend.next(smSend);
            float dry[2], x[2];
            for (int c = 0; c < 2; c++)
            {
                float p = sat[c].run(safe[c] * g);
                if (bStarve > 0)
                {
                    // a dying supply: it gates and leans to one side
                    env += (std::fabs(p) - env) * (std::fabs(p) > env ? .05f : .001f);
                    const float th = bStarve * .12f, gate = clampf((env - th) * 14, 0, 1);
                    p += (knee(p + .25f * bStarve, .2f, .3f) - .2f * bStarve - p) * bStarve;
                    p *= 1 - bStarve * (1 - gate);
                    p /= 1 + bStarve * 1.5f;
                }
                dry[c] = p;
                // treble up (+8 dB), limit, and down again after the converters
                emph[c] += emphK * (p - emph[c]);
                float e = (p + 1.5f * (p - emph[c])) * send;
                e = knee(e, .55f, .4f);
                const float h = e - dcx[c] + .998f * dc[c];
                dcx[c] = e; dc[c] = flush(h);
                x[c] = aa[c][1].run(aa[c][0].run(h));
                hin[c][0] = hin[c][1]; hin[c][1] = hin[c][2]; hin[c][2] = hin[c][3]; hin[c][3] = x[c];
            }
            inc += incStep;
            phase += inc;
            while (phase >= 1.f)
            {
                phase -= 1.f;
                // where the tick fell between the last two host samples
                const float t = clampf(1.f - phase / inc, 0.f, 1.f);
                float cin[2] = {hermite(hin[0], t), hermite(hin[1], t)}, cout[2];
                core(cin, cout);
                for (int c = 0; c < 2; c++) { hout[c][0] = hout[c][1]; hout[c][1] = hout[c][2]; hout[c][2] = hout[c][3]; hout[c][3] = cout[c]; }
            }
            const float cut = gCut.next(smA), wetG = gWet.next(smA) * gFade.next(smA), dryG = gDry.next(smA), level = gLevel.next(smA), rawG = gRaw.next(smSend);
            const float peak = std::max(std::fabs(safe[0]), std::fabs(safe[1]));
            duckEnv += (peak - duckEnv) * (peak > duckEnv ? .02f : .00012f);
            const float duck = 1 - s.duck * clampf(duckEnv * 5, 0, 1);
            float out[2];
            for (int c = 0; c < 2; c++)
            {
                float y = hermite(hout[c], phase);
                if (grit > 0)
                {
                    y += (hout[c][2] - y) * grit;                                        // steps: the images come through
                    noiseEnv += (std::fabs(y) - noiseEnv) * .0006f;
                    const float slow = clampf((24000.f - fcNow) / 20000.f, 0.f, 1.f);
                    y += (rnd() - .5f) * grit * grit * slow * std::min(noiseEnv, .5f) * .12f;  // clock noise, only under the sound
                }
                y = rec[c].run(y);
                {                                                                        // the treble back down, exactly
                    const float a = 1.5f * (1 - emphK), v = (y + a * deemph[c]) / (1 + a);
                    deemph[c] += emphK * (v - deemph[c]);
                    y = v;
                }
                lc[c] += lcK * (y - lc[c]);
                y -= lc[c] * lcMix;
                // two equal poles (Q .5) with a soft OTA input
                lp1[c] += cut * (knee(y - lp1[c], .5f, .6f));
                lp2[c] += cut * (knee(lp1[c] - lp2[c], .5f, .6f));
                y = lp2[c] * wetG * duck;
                float o = knee((dry[c] * dryG + y) * level, .82f, .16f);
                o += ((std::fabs(raw[c]) < 64.f ? raw[c] : 0.f) - o) * rawG;
                out[c] = rawG > .9999f ? raw[c] : o;
            }
            outL[i] = out[0]; outR[i] = out[1];
        }
    }
};

} // namespace sz
