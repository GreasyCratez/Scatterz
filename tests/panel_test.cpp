// The front panel: tempo sync, Aux (morph / freeze), value texts, programs. Drives the plugin class itself (host_sim has no tempo).
#include "../src/Scatterz.cpp"
#include <cstdio>
#include <memory>
static int fails = 0;
static void check(bool ok, const char* what) { std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++fails; }
struct Rig
{
    Scatterz g; std::vector<float> l, r; double bpm = 0;
    Rig() { g.prepare(48000, 128); set(pAmount, 0); set(pMix, 100); set(pDwell, 0); set(pSpread, 0); set(pGrit, 0); set(pFilter, 100); }
    void set(int i, float v) { g.set(i, v); }
    std::string text(int i) { std::string s; g.formatValue(i, g.get(i), s); return s; }
    void play(float sec, float click = 0, float hz = 0)
    {
        for (int n = int(sec * 48000 / 128), k = 0; k < n; k++)
        {
            float a[128]{}, b[128]{};
            if (click > 0 && k == 0) for (int i = 0; i < 24; i++) a[i] = b[i] = click * float(.5 - .5 * std::cos(6.2831853 * i / 24));
            if (hz > 0) for (int i = 0; i < 128; i++) a[i] = b[i] = .2f * float(std::sin(6.2831853 * hz * (k * 128 + i) / 48000));
            const float* in[] = {a, b}; float* out[] = {a, b};
            mpc::ProcessContext c; c.inputs = in; c.outputs = out; c.numInputs = c.numOutputs = 2; c.numFrames = 128; c.sampleRate = 48000;
            if (bpm > 0) { c.transport.valid = c.transport.tempoValid = true; c.transport.bpm = bpm; }
            g.process(c); l.insert(l.end(), a, a + 128); r.insert(r.end(), b, b + 128);
        }
    }
    double rms(float sec) { l.clear(); play(sec); double e = 0; for (float v : l) e += double(v) * v; return std::sqrt(e / double(l.size())); }
    // ms of the sixth (latest) echo
    float sixth()
    {
        play(2.5f); l.clear(); play(2.5f, .5f); float top = 0; for (float v : l) top = std::max(top, std::fabs(v)); size_t k = 0; for (size_t i = 0; i < l.size(); i++) if (std::fabs(l[i]) > .25f * top) k = i;
        size_t p = k > 200 ? k - 200 : 0; for (size_t i = p; i <= k; i++) if (std::fabs(l[i]) > std::fabs(l[p])) p = i; return (float(p) - 12) / 48;
    }
};
int main()
{
    std::printf("tempo\n");
    { Rig q; q.bpm = 120; q.set(pSync, Straight);
      const float spaces[4] = {10, 35, 60, 90};
      for (int z = 0; z < 4; z++) { q.set(pSpace, spaces[z]); const float ms = q.sixth(), want = 500 * kBeats[0][z]; std::printf("  %s: %.1f ms (want %.0f), screen says %s\n", kNoteName[0][z], ms, want, q.text(pSpace).c_str()); check(std::fabs(ms - want) < 2.5f && q.text(pSpace) == kNoteName[0][z], kNoteName[0][z]); }
      q.set(pSync, Dotted); q.set(pSpace, 35); const float d = q.sixth(); check(std::fabs(d - 375) < 2.5f && q.text(pSpace) == "1/8.", "dotted eighth");
      q.bpm = 90; q.set(pSync, Straight); const float m = q.sixth(); std::printf("  1/8 at 90 BPM: %.1f ms\n", m); check(std::fabs(m - 333.3f) < 2.5f, "follows the tempo");
      q.bpm = 0; const float n = q.sixth(); check(std::fabs(n - 250) < 2.5f, "no tempo from the host: 120");
      q.set(pSync, Off); q.set(pSpace, 0); std::printf("  free: Space 0 '%s'", q.text(pSpace).c_str()); q.set(pSpace, 100); std::printf(", Space 100 '%s'\n", q.text(pSpace).c_str()); }
    std::printf("aux\n");
    { Rig q; q.set(pSync, Off); q.set(pSpace, 30); q.set(pDwell, 20); q.set(pToDwell, 80); q.set(pToMix, 0); q.set(pRise, .3f); q.set(pFall, .3f); q.play(.5f, 0, 330); q.play(1.5f);
      const double a = q.rms(1); q.set(pAux, 1); q.play(.5f, 0, 330); q.play(1.5f); const double b = q.rms(1); std::printf("  tail 1.5 s later: plain %.1f dB, morph up %.1f dB\n", 20 * std::log10(a + 1e-12), 20 * std::log10(b + 1e-12)); check(b > 3 * a, "the morph swells Dwell"); }
    { Rig q; q.set(pAuxMode, FreezeFn); q.set(pMode, sz::Matrix); q.set(pSpace, 30); q.set(pDwell, 40); q.play(1, 0, 330); q.set(pAux, 1); q.play(2);
      const double a = q.rms(2); q.play(20); const double b = q.rms(2); std::printf("  frozen: %.2f dB then %.2f dB (20 s on)\n", 20 * std::log10(a), 20 * std::log10(b)); check(a > .005 && std::fabs(20 * std::log10(b / a)) < 1, "freeze holds");
      q.set(pAux, 0); q.play(6); check(q.rms(1) < .1 * a, "and lets go"); }
    { Rig q; q.set(pAuxMode, FreezeFn); q.set(pMode, sz::X1); q.set(pSpace, 40); q.set(pDwell, 30); q.play(1, 0, 330); q.set(pAux, 1); q.play(2); const double a = q.rms(2); q.play(10); const double b = q.rms(2); std::printf("  X1 loop closed: %.2f dB then %.2f\n", 20 * std::log10(a), 20 * std::log10(b)); check(a > .005 && std::fabs(20 * std::log10(b / a)) < 1.5, "X1 loop holds"); }
    std::printf("bend off\n");
    { Rig a, b; for (Rig* q : {&a, &b}) { q->set(pDwell, 50); q->set(pSpread, 60); } for (int i = bStick; i <= bCross; i++) b.set(i, 100); a.play(2, .5f, 0); b.play(2, .5f, 0); check(a.l == b.l, "Bend off: bit identical whatever the knobs say"); }
    std::printf("programs\n");
    { auto q = std::make_unique<Rig>(); check(q->g.numParams() == kCount && kCount == 43, "43 parameters"); }
    std::printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}
