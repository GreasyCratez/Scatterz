// Renders demos through the plugin itself to build/demos/*.wav (our own drum loop, 808, chord stabs and bass line).
#include "../src/Scatterz.cpp"
#include <cstdio>
#include <memory>
#include <string>
using V = std::vector<float>;
static const float SR = 48000;
static uint32_t Q = 99;
static float noise() { Q = Q * 1664525u + 1013904223u; return float(Q >> 8) / 8388608.f - 1.f; }
static V drums(double sec, double total)
{
    V x(size_t(total * SR), 0.f); float hp = 0;
    for (size_t i = 0; i < size_t(sec * SR); i++)
    {
        const double beat = i / SR / (60.0 / 92), bar = std::fmod(beat, 4.0);
        double y = 0;
        for (double k : {0.0, 1.75, 2.5}) { const double t = (bar - k) * 60 / 92; if (t >= 0) y += .7 * std::sin(6.2831853 * (48 * t + 3.5 * (1 - std::exp(-t * 28)))) * std::exp(-t * 11); }
        for (double k : {1.0, 3.0}) { const double t = (bar - k) * 60 / 92; if (t >= 0) y += (.42 * noise() * std::exp(-t * 24) + .25 * std::sin(6.2831853 * 185 * t) * std::exp(-t * 28)); }
        const double h = std::fmod(beat, .5) * 60 / 92; const float n = noise(); hp += .5f * (n - hp); y += .16 * (n - hp) * std::exp(-h * 80);
        x[i] = float(y * .8);
    }
    return x;
}
static V bass808(double sec, double total)
{
    V x(size_t(total * SR), 0.f); const double notes[4] = {43.65, 43.65, 51.91, 38.89};
    for (size_t i = 0; i < size_t(sec * SR); i++) { const double t = std::fmod(i / SR, 1.3), f = notes[int(i / SR / 1.3) % 4]; const double ph = f * t + 1.8 * (1 - std::exp(-t * 30)); x[i] = float(.6 * std::sin(6.2831853 * ph) * std::exp(-t * 2.2) * std::min(1.0, t / .002)); }
    return x;
}
static V stabs(double sec, double total)
{
    V x(size_t(total * SR), 0.f); const double ch[2][4] = {{220, 261.63, 329.63, 392}, {174.61, 220, 261.63, 329.63}};
    for (size_t i = 0; i < size_t(sec * SR); i++) { const double t = std::fmod(i / SR, 1.6); const int c = int(i / SR / 1.6) & 1; double y = 0; for (double f : ch[c]) for (int h = 1; h < 12; h++) y += std::sin(6.2831853 * f * h * t) / h * std::exp(-t * (3 + .8 * h)); x[i] = float(.14 * y * std::min(1.0, t / .003)); }
    return x;
}
static V bassline(double sec, double total)
{
    V x(size_t(total * SR), 0.f); const double n[8] = {55, 55, 65.41, 82.41, 73.42, 55, 98, 82.41};
    for (size_t i = 0; i < size_t(sec * SR); i++) { const double t = std::fmod(i / SR, .326), f = n[int(i / SR / .326) % 8]; double y = 0; for (int h = 1; h < 16; h++) y += std::sin(6.2831853 * f * h * t) / h * std::exp(-t * (2 + 1.6 * h)); x[i] = float(.34 * y * std::min(1.0, t / .003)); }
    return x;
}
static void wav(const std::string& path, const V& l, const V& r)
{
    FILE* f = std::fopen(path.c_str(), "wb"); if (!f) return;
    auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); }; auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    const uint32_t bytes = uint32_t(l.size() * 4);
    std::fwrite("RIFF", 1, 4, f); u32(36 + bytes); std::fwrite("WAVEfmt ", 1, 8, f); u32(16); u16(1); u16(2); u32(48000); u32(48000 * 4); u16(4); u16(16); std::fwrite("data", 1, 4, f); u32(bytes);
    for (size_t i = 0; i < l.size(); i++) { u16(uint16_t(int16_t(std::max(-1.f, std::min(1.f, l[i])) * 32767))); u16(uint16_t(int16_t(std::max(-1.f, std::min(1.f, r[i])) * 32767))); }
    std::fclose(f);
}
int main(int argc, char** argv)
{
    const std::string dir = argc > 1 ? argv[1] : "build/demos";
    const V src[4] = {drums(5.22, 8), bass808(5.2, 8), stabs(4.8, 8), bassline(5.2, 8)};
    const char* sn[4] = {"drums", "808", "chord", "bass"};
    struct D { const char* prog; int s; };
    const D list[] = {{"Init", 0}, {"Init", 1}, {"Init", 2}, {"Init", 3}, {"Snare Alley", 0}, {"Tapped Out", 0}, {"Glass Cloud", 2}, {"Pad Cathedral", 2}, {"Undersampled", 2}, {"Backwards Curtain", 0}, {"Nonlinear FM", 2},
                      {"Seasick Tape", 2}, {"Boom Bap Back Room", 0}, {"Small Hours Room", 3}, {"Endless Drone", 2}, {"Bent: Rewound", 2}};
    for (const D& d : list)
    {
        auto g = std::make_unique<Scatterz>(); g->prepare(SR, 128);
        int p = -1; for (int i = 0; i < g->numPrograms(); i++) if (std::string(g->programName(i)) == d.prog) p = i;
        if (p < 0) { std::printf("no program %s\n", d.prog); return 1; }
        g->setProgram(p);
        V l = src[d.s], r = src[d.s];
        for (size_t at = 0; at + 128 <= l.size(); at += 128)
        {
            const float* in[] = {&l[at], &r[at]}; float* out[] = {&l[at], &r[at]};
            mpc::ProcessContext c; c.inputs = in; c.outputs = out; c.numInputs = c.numOutputs = 2; c.numFrames = 128; c.sampleRate = 48000;
            c.transport.valid = c.transport.tempoValid = true; c.transport.bpm = 92;
            g->process(c);
        }
        std::string n = d.prog; for (char& ch : n) if (ch == ' ' || ch == ':') ch = '_';
        wav(dir + "/" + n + "-" + sn[d.s] + ".wav", l, r);
        wav(dir + "/dry-" + sn[d.s] + ".wav", src[d.s], src[d.s]);
    }
    std::printf("demos written\n");
}
