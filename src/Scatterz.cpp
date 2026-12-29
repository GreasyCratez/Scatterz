// Scatterz - a stereo reverb built from tapped delay lines: one sound thrown against a wall, six pieces come back.
// The sound is made in sz_engine.h; this file is the front panel: parameters, programs, the clock.
//
// input -> preamp -> [dry] + [send limiter -> core at a variable clock -> low-pass] -> Mix -> Level
//
// MIT, (c) 2026 GreasyCratez.
#include "mpc_plugin.h"
#include "gc_preset_report.h"
#include "sz_engine.h"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <utility>

namespace {
// Order and ids are permanent once released. Level, the face in panel order, Engage, ours, the bends.
enum P { pLevel, pSpace, pMix, pPreamp, pFilter, pDwell, pRate, pAmount, pAuxMode, pMode, pWave, pSync, pAux, pEngage,
         pSpread, pGrit, pFmAmt, pFmRate, pModSpace, pModDwell, pModFilter, pModMix, pModPreamp, pRise, pFall,
         pToSpace, pToDwell, pToFilter, pToMix, pSmear, pDuck, pLowCut, pDryKill, pMonoIn, pTrails,
         bStick, bSlip, bWires, bDrop, bBack, bStarve, bCross, bBend, kCount };
enum AuxFn { MorphFn, FreezeFn };
enum SyncFn { Off, Straight, Dotted };

// synced: the Space knob picks the note, in four zones
const float kBeats[2][4] = {{.25f, .5f, 1, 2}, {.375f, .75f, 1.5f, 3}};          // in quarter notes
const char* const kNoteName[2][4] = {{"1/16", "1/8", "1/4", "1/2"}, {"1/16.", "1/8.", "1/4.", "1/2."}};
int zone(float space) { return std::max(0, std::min(3, int(space * .04f))); }     // space 0..100
}

class Scatterz : public mpc::Plugin
{
    static mpc::PluginInfo infoForHost()
    {
        mpc::PluginInfo i;
        i.name = "Scatterz"; i.vendor = "GreasyCratez";
        i.uniqueId = MPC_FOURCC('S', 'c', 't', 'z');
        i.version = 1000; i.isInstrument = false;
        i.numInputs = i.numOutputs = 2; i.tailSamples = 44100 * 8;
        return i;
    }

    sz::Engine engine;
    float sr = 44100;
    float last[kCount]{};
    bool first = true;

public:
    Scatterz() : mpc::Plugin(infoForHost())
    {
        addParam(mpc::floatParam("level", "Level", -24, 12, 0, "", 1));             // the whole pedal; harmless when the host nudges it
        addParam(mpc::floatParam("space", "Space", 0, 100, 34, "", 0));              // the core's clock
        addParam(mpc::intParam("mix", "Mix", 0, 100, 46, ""));
        addParam(mpc::intParam("preamp", "Preamp", 0, 100, 33, ""));                 // unity a third of the way up
        addParam(mpc::intParam("filter", "Filter", 0, 100, 80, ""));
        addParam(mpc::intParam("dwell", "Dwell", 0, 100, 48, ""));
        addParam(mpc::logParam("rate", "Rate", .05f, 12, .6f, "", 2));
        addParam(mpc::intParam("amount", "Amount", 0, 100, 14, ""));
        addParam(mpc::choiceParam("aux_mode", "Aux Mode", {"Morph", "Freeze"}, 0));
        addParam(mpc::choiceParam("mode", "Mode", {"X1", "X2", "Matrix", "Nonlinear"}, 0));
        addParam(mpc::choiceParam("wave", "Wave", {"Sine", "Random"}, 0));
        addParam(mpc::choiceParam("sync", "Sync", {"Off", "Straight", "Dotted"}, 0));
        addParam(mpc::boolParam("aux", "Aux", false));                                // left footswitch
        addParam(mpc::boolParam("engage", "Engage", true));
        addParam(mpc::intParam("spread", "Spread", 0, 100, 60, ""));
        addParam(mpc::intParam("grit", "Grit", 0, 100, 24, ""));
        addParam(mpc::intParam("fm_amount", "FM Amount", 0, 100, 0, ""));
        addParam(mpc::logParam("fm_rate", "FM Rate", .5f, 600, 9, "", 1));
        addParam(mpc::intParam("mod_space", "Mod Space", -100, 100, 100, ""));
        addParam(mpc::intParam("mod_dwell", "Mod Dwell", -100, 100, 0, ""));
        addParam(mpc::intParam("mod_filter", "Mod Filter", -100, 100, 0, ""));
        addParam(mpc::intParam("mod_mix", "Mod Mix", -100, 100, 0, ""));
        addParam(mpc::intParam("mod_preamp", "Mod Preamp", -100, 100, 0, ""));
        addParam(mpc::logParam("rise", "Rise", .01f, 10, .7f, "", 2));
        addParam(mpc::logParam("fall", "Fall", .01f, 10, 1.4f, "", 2));
        addParam(mpc::intParam("to_space", "Morph Space", -100, 100, 0, ""));        // added to the knob while the morph is up
        addParam(mpc::intParam("to_dwell", "Morph Dwell", -100, 100, 45, ""));
        addParam(mpc::intParam("to_filter", "Morph Filter", -100, 100, 0, ""));
        addParam(mpc::intParam("to_mix", "Morph Mix", -100, 100, 15, ""));
        addParam(mpc::intParam("smear", "Smear", 0, 100, 0, ""));                    // 0 = the pedal: no all-passes
        addParam(mpc::intParam("duck", "Duck", 0, 100, 0, ""));
        addParam(mpc::logParam("low_cut", "Low Cut", 20, 1200, 20, "", 0));
        addParam(mpc::boolParam("dry_kill", "Dry Kill", false));
        addParam(mpc::boolParam("mono_in", "Mono In", false));
        addParam(mpc::boolParam("trails", "Trails", true));
        addParam(mpc::intParam("b_stick", "Stick", 0, 100, 0, ""));
        addParam(mpc::intParam("b_slip", "Slip", 0, 100, 0, ""));
        addParam(mpc::intParam("b_wires", "Wires", 0, 100, 0, ""));
        addParam(mpc::intParam("b_drop", "Drop", 0, 100, 0, ""));
        addParam(mpc::intParam("b_back", "Back", 0, 100, 0, ""));
        addParam(mpc::intParam("b_starve", "Starve", 0, 100, 0, ""));
        addParam(mpc::intParam("b_cross", "Cross", 0, 100, 0, ""));
        addParam(mpc::boolParam("b_bend", "Bend", false));
        programs();
    }

    void prepare(double rate, int) override
    {
        sr = float(rate > 0 ? rate : 44100);
        engine.prepare(sr);
        first = true;
    }
    void reset() override { engine.reset(); first = true; }

    bool formatValue(int i, float v, std::string& out) override
    {
        char s[32];
        const int sync = getInt(pSync);
        switch (i)
        {
        case pSpace:
            if (sync != Off) { out = kNoteName[sync - 1][zone(v)]; return true; }
            {   // the time of the sixth tap (the longest line in Matrix)
                const float ms = 1000.f * sz::beatStages(getInt(pMode)) / sz::spaceClock(v * .01f);
                if (ms < 999.5f) std::snprintf(s, sizeof s, "%d ms", int(ms + .5f)); else std::snprintf(s, sizeof s, "%.2f s", double(ms * .001f));
            }
            break;
        case pLevel: std::snprintf(s, sizeof s, v > .04f ? "+%.1f dB" : v < -.04f ? "%.1f dB" : "0.0 dB", double(v)); break;
        case pPreamp: { const int db = int(std::floor(-12 + .36f * v + .5f)); std::snprintf(s, sizeof s, db > 0 ? "+%d dB" : "%d dB", db); break; }
        case pRate: std::snprintf(s, sizeof s, v < 10 ? "%.2f Hz" : "%.1f Hz", double(v)); break;
        case pFmRate: std::snprintf(s, sizeof s, v < 10 ? "%.1f Hz" : "%.0f Hz", double(v)); break;
        case pRise: case pFall: if (v < .995f) std::snprintf(s, sizeof s, "%d ms", int(v * 1000 + .5f)); else std::snprintf(s, sizeof s, "%.1f s", double(v)); break;
        case pLowCut: if (v <= 21) std::snprintf(s, sizeof s, "Off"); else std::snprintf(s, sizeof s, "%d Hz", int(v + .5f)); break;
        case pDwell: if (v >= 99.5f && getInt(pMode) == sz::Matrix) { out = "Hold"; return true; } std::snprintf(s, sizeof s, "%d %%", int(v + .5f)); break;
        case pModSpace: case pModDwell: case pModFilter: case pModMix: case pModPreamp: case pToSpace: case pToDwell: case pToFilter: case pToMix:
        { const int n = int(std::floor(v + .5f)); std::snprintf(s, sizeof s, n > 0 ? "+%d" : "%d", n); break; }
        case pAuxMode: case pMode: case pWave: case pSync: case pAux: case pEngage: case pDryKill: case pMonoIn: case pTrails: case bBend: return false;
        default: std::snprintf(s, sizeof s, "%d %%", int(v + .5f)); break;
        }
        out = s; return true;
    }

    sz::Settings settings(double bpm) const
    {
        float t[kCount];
        for (int i = 0; i < kCount; i++) t[i] = get(i);
        sz::Settings s;
        s.level = std::pow(10.f, t[pLevel] * .05f);
        s.space = t[pSpace] * .01f; s.mix = t[pMix] * .01f; s.preamp = t[pPreamp] * .01f; s.filter = t[pFilter] * .01f; s.dwell = t[pDwell] * .01f;
        s.rate = t[pRate]; s.amount = t[pAmount] * .01f; s.mode = int(t[pMode] + .5f); s.wave = int(t[pWave] + .5f);
        const bool aux = t[pAux] > .5f;
        const int fn = int(t[pAuxMode] + .5f);
        s.morph = aux && fn == MorphFn; s.freeze = aux && fn == FreezeFn;
        s.engage = t[pEngage] > .5f; s.trails = t[pTrails] > .5f;
        s.spread = t[pSpread] * .01f; s.grit = t[pGrit] * .01f; s.fmAmt = t[pFmAmt] * .01f; s.fmRate = t[pFmRate];
        s.modSpace = t[pModSpace] * .01f; s.modDwell = t[pModDwell] * .01f; s.modFilter = t[pModFilter] * .01f; s.modMix = t[pModMix] * .01f; s.modPreamp = t[pModPreamp] * .01f;
        s.rise = t[pRise]; s.fall = t[pFall];
        s.toSpace = t[pToSpace] * .01f; s.toDwell = t[pToDwell] * .01f; s.toFilter = t[pToFilter] * .01f; s.toMix = t[pToMix] * .01f;
        s.smear = t[pSmear] * .01f; s.duck = t[pDuck] * .01f; s.lowcut = t[pLowCut];
        s.dryKill = t[pDryKill] > .5f; s.monoIn = t[pMonoIn] > .5f;
        const int sync = int(t[pSync] + .5f);
        // no tempo from the host: 120
        if (sync != Off) s.syncSec = float(60 / (bpm > 0 ? bpm : 120.0)) * kBeats[sync - 1][zone(t[pSpace] + (s.morph ? engine.morphNow() * t[pToSpace] : 0.f))];
        if (t[bBend] > .5f)
        {
            s.stick = t[bStick] * .01f; s.slip = t[bSlip] * .01f; s.wires = t[bWires] * .01f; s.drop = t[bDrop] * .01f;
            s.back = t[bBack] * .01f; s.starve = t[bStarve] * .01f; s.cross = t[bCross] * .01f;
        }
        return s;
    }

    void process(mpc::ProcessContext& ctx) override
    {
        const int n = ctx.numFrames;
        if (n <= 0 || ctx.numOutputs < 1 || !ctx.outputs) return;
        if (!first)
        {
            int moved = 0;
            for (int i = 0; i < kCount; i++) moved += get(i) != last[i];
            if (moved >= 6) engine.snap();                          // a program, not a hand
        }
        for (int i = 0; i < kCount; i++) last[i] = get(i);
        const bool tempo = ctx.transport.valid && ctx.transport.tempoValid && ctx.transport.bpm >= 20 && ctx.transport.bpm <= 400;
        const double bpm = tempo ? ctx.transport.bpm : 0;
        const sz::Settings s = settings(bpm);

        // In-place buffers are fine: every frame is read before it is written.
        const float* in[2] = {nullptr, nullptr};
        for (int c = 0; c < 2; c++) if (ctx.inputs && ctx.numInputs > 0) in[c] = ctx.inputs[std::min(c, ctx.numInputs - 1)];
        float zero[64], spare[64];
        for (int at = 0; at < n;)
        {
            const int m = std::min(n - at, 64);
            if (!in[0] || !in[1]) std::fill(zero, zero + m, 0.f);
            engine.process(s, in[0] ? in[0] + at : zero, in[1] ? in[1] + at : zero, ctx.outputs[0] + at,
                           ctx.numOutputs > 1 && ctx.outputs[1] ? ctx.outputs[1] + at : spare, m);
            at += m;
        }
        first = false;
    }

private:
    using Set = std::initializer_list<std::pair<int, float>>;
    void prog(const char* name, Set set)
    {
        //                  lvl spc mix pre flt dwl rate  amt aux mode wave sync aux on  spr grit fm  fmrate
        std::vector<float> v = {0, 34, 46, 33, 80, 48, .6f, 14, 0, 0, 0, 0, 0, 1, 60, 24, 0, 9,
                                100, 0, 0, 0, 0, .7f, 1.4f, 0, 45, 0, 15, 0, 0, 20, 0, 0, 1,
                                0, 0, 0, 0, 0, 0, 0, 0};
        for (auto& p : set) v[(size_t)p.first] = p.second;
        addProgram(name, v);
    }
    void programs()
    {
        using namespace sz;
        const float D = X2, M = Matrix, N = Nonlinear, St = Straight, Dt = Dotted, R = Random;
        prog("Init", {});
        // rooms and walls (X1)
        prog("Tile Stairwell", {{pSpace, 14}, {pDwell, 62}, {pMix, 40}, {pFilter, 82}, {pAmount, 6}, {pGrit, 12}});
        prog("Tin Ceiling", {{pSpace, 3}, {pDwell, 70}, {pMix, 42}, {pFilter, 90}, {pSpread, 80}, {pAmount, 0}, {pLevel, -1.2}});
        prog("Boom Bap Back Room", {{pSpace, 22}, {pDwell, 34}, {pMix, 34}, {pPreamp, 46}, {pFilter, 68}, {pGrit, 46}, {pSpread, 45}, {pLowCut, 160}, {pLevel, -4.3}});
        prog("Snare Alley", {{pSpace, 30}, {pDwell, 30}, {pMix, 38}, {pFilter, 76}, {pSpread, 100}, {pDuck, 30}, {pLowCut, 220}});
        prog("Rimshot Volley", {{pSync, St}, {pSpace, 30}, {pDwell, 52}, {pSpread, 100}, {pFilter, 72}, {pMix, 42}, {pLevel, -0.6}});
        prog("Flutter Echo", {{pSpace, 46}, {pDwell, 66}, {pFilter, 74}, {pRate, 5.2f}, {pAmount, 24}, {pSpread, 70}});
        prog("Gated Jangle", {{pSpace, 16}, {pDwell, 22}, {pPreamp, 76}, {pLevel, -14}, {pMix, 46}, {pFilter, 78}, {pAmount, 30}, {pRate, 1.8f}, {pDuck, 45}});
        // sparse and far (X2)
        prog("Tapped Out", {{pMode, D}, {pSpace, 56}, {pDwell, 40}, {pSpread, 100}, {pFilter, 74}, {pMix, 44}});
        prog("Dotted Pieces", {{pMode, D}, {pSync, Dt}, {pSpace, 45}, {pDwell, 46}, {pSpread, 100}, {pFilter, 70}, {pLowCut, 140}});
        prog("Quarter Ricochet", {{pMode, D}, {pSync, St}, {pSpace, 62}, {pDwell, 52}, {pSpread, 90}, {pFilter, 68}, {pDuck, 40}, {pMix, 40}});
        prog("Murk Delay", {{pMode, D}, {pSpace, 66}, {pDwell, 66}, {pFilter, 56}, {pGrit, 40}, {pRate, .25f}, {pAmount, 22}, {pWave, R}});
        prog("Runaway Freight", {{pMode, D}, {pSpace, 40}, {pDwell, 96}, {pFilter, 60}, {pPreamp, 40}, {pLevel, -2.4}, {pMix, 38}, {pLowCut, 180}});
        // held and endless (Matrix)
        prog("Glass Cloud", {{pMode, M}, {pSpace, 24}, {pDwell, 72}, {pSpread, 100}, {pSmear, 60}, {pRate, .5f}, {pAmount, 18}, {pFilter, 84}});
        prog("Endless Drone", {{pMode, M}, {pSpace, 48}, {pDwell, 100}, {pFilter, 62}, {pRate, .2f}, {pAmount, 24}, {pWave, R}, {pMix, 44}, {pLowCut, 90}, {pSpread, 90}, {pLevel, -3.2f}});
        prog("Pad Cathedral", {{pMode, M}, {pSpace, 42}, {pDwell, 80}, {pSpread, 100}, {pSmear, 85}, {pFilter, 68}, {pAmount, 16}, {pRate, .4f}, {pMix, 48}});
        prog("Small Hours Room", {{pMode, M}, {pSpace, 10}, {pDwell, 46}, {pFilter, 70}, {pSmear, 50}, {pMix, 30}, {pGrit, 8}});
        prog("Undersampled", {{pMode, M}, {pSpace, 88}, {pDwell, 76}, {pFilter, 74}, {pGrit, 90}, {pAmount, 10}, {pMix, 46}});
        prog("Swell Pedal", {{pMode, M}, {pSpace, 34}, {pDwell, 86}, {pFilter, 30}, {pModFilter, 80}, {pRate, .18f}, {pAmount, 62}, {pModSpace, 0}, {pMix, 56}});
        // swells and reverse (Nonlinear)
        prog("Backwards Curtain", {{pMode, N}, {pSpace, 34}, {pDwell, 20}, {pSmear, 80}, {pMix, 52}, {pFilter, 76}, {pSpread, 90}});
        prog("Eighth Note Swell", {{pMode, N}, {pSync, St}, {pSpace, 40}, {pDwell, 30}, {pMix, 46}, {pDuck, 35}});
        prog("Drum Bloom", {{pMode, N}, {pSpace, 12}, {pDwell, 14}, {pSmear, 35}, {pPreamp, 44}, {pMix, 40}, {pLowCut, 200}, {pFilter, 74}, {pLevel, -3.6}});
        prog("Soft Arrival", {{pMode, N}, {pSpace, 52}, {pDwell, 56}, {pSmear, 100}, {pFilter, 58}, {pAmount, 20}, {pRate, .3f}, {pWave, R}, {pMix, 50}});
        // motion
        prog("Chorus Splinters", {{pSpace, 8}, {pDwell, 18}, {pAmount, 24}, {pRate, .9f}, {pSpread, 100}, {pMix, 48}, {pFilter, 86}, {pGrit, 8}, {pLevel, -2.6}});
        prog("Seasick Tape", {{pMode, D}, {pSpace, 34}, {pDwell, 44}, {pAmount, 42}, {pRate, .45f}, {pWave, R}, {pFilter, 66}});
        prog("Nonlinear FM", {{pMode, N}, {pSpace, 28}, {pDwell, 34}, {pRate, 1.2f}, {pAmount, 30}, {pFmAmt, 72}, {pFmRate, 46}, {pFilter, 100}, {pGrit, 50}});
        prog("Moon Lander", {{pSpace, 40}, {pDwell, 58}, {pWave, R}, {pRate, 2.4f}, {pAmount, 48}, {pFmAmt, 30}, {pFmRate, 7}, {pFilter, 70}});
        prog("Clang Bell", {{pSpace, 0}, {pDwell, 82}, {pRate, 4}, {pAmount, 36}, {pFmAmt, 100}, {pFmRate, 320}, {pMix, 44}, {pLevel, 0}});
        prog("Send: All Pieces", {{pDryKill, 1}, {pMix, 100}, {pSpace, 36}, {pDwell, 50}, {pSpread, 100}, {pLevel, -0.8}});
        // bent
        prog("Bent: Stuck Tooth", {{bBend, 1}, {bStick, 75}, {pDwell, 58}, {pSpace, 40}, {pSpread, 80}, {pLevel, -1.8}});
        prog("Bent: Bad Divider", {{bBend, 1}, {bSlip, 70}, {pMode, D}, {pSpace, 30}, {pDwell, 56}, {pGrit, 55}});
        prog("Bent: Broken Bus", {{bBend, 1}, {bDrop, 80}, {bWires, 60}, {pMode, M}, {pSpace, 30}, {pDwell, 72}, {pGrit, 40}, {pMix, 40}});
        prog("Bent: Rewound", {{bBend, 1}, {bBack, 90}, {pSpace, 38}, {pDwell, 48}, {pMix, 52}, {pFilter, 72}});
        prog("Bent: Flat Battery", {{bBend, 1}, {bStarve, 70}, {bCross, 85}, {pPreamp, 62}, {pDwell, 50}, {pSpace, 44}, {pLevel, -8}});
    }
};
GC_PLUGIN_ENTRY(Scatterz)
