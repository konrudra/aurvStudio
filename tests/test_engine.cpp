// AURVSTUDIO v3 engine/DSP tests. Prints PASS/FAIL per check, exits nonzero
// if any check fails. Build:
//   g++ -O2 -std=c++17 -I src tests/test_engine.cpp src/audio/engine.cpp
//       src/dsp/effects.cpp -o /tmp/test_engine
#include "core/model.h"
#include "audio/engine.h"
#include "dsp/effects.h"
#include <cmath>
#include <cstdio>
#include <functional>
#include <vector>

using namespace aurv;

static int g_pass = 0, g_fail = 0;
static void check(bool ok, const char* name) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    if (ok) g_pass++; else g_fail++;
}

struct Rendered {
    std::vector<float> buf;
    double rms = 0, peak = 0;
};

static Rendered renderProj(Project& p, double seconds, bool songMode = true,
                           int seekBar = -1) {
    Engine e;
    e.proj = &p;
    e.songMode = songMode;
    if (seekBar >= 0) e.seekBar(seekBar);
    e.playing = true;
    Rendered r;
    int frames = (int)(seconds * SR);
    r.buf.assign(frames * 2, 0.0f);
    const int block = 1024;
    for (int done = 0; done < frames;) {
        int n = std::min(block, frames - done);
        e.render(r.buf.data() + done * 2, n);
        done += n;
    }
    double sum = 0;
    for (float s : r.buf) {
        sum += (double)s * s;
        r.peak = std::max(r.peak, (double)fabsf(s));
    }
    r.rms = sqrt(sum / std::max<size_t>(1, r.buf.size()));
    return r;
}

static double rmsRange(const Rendered& r, double fromSec, double toSec) {
    size_t a = (size_t)(fromSec * SR) * 2, b = (size_t)(toSec * SR) * 2;
    b = std::min(b, r.buf.size());
    if (b <= a) return 0;
    double sum = 0;
    for (size_t i = a; i < b; i++) sum += (double)r.buf[i] * r.buf[i];
    return sqrt(sum / (b - a));
}

static double maxDiff(const Rendered& a, const Rendered& b) {
    double d = 0;
    size_t n = std::min(a.buf.size(), b.buf.size());
    for (size_t i = 0; i < n; i++)
        d = std::max(d, (double)fabsf(a.buf[i] - b.buf[i]));
    return d;
}

// Neutral FX: everything off / zero so a single varied param is isolated.
static void fxBypass(Project& p) {
    FxParams& f = p.fx;
    f.eqLow = f.eqMid = f.eqHigh = 0;
    f.compOn = 0; f.limiterOn = 0;
    f.reverbMix = 0; f.delayMix = 0;
    f.chorusMix = f.flangerMix = f.phaserMix = 0;
    f.distortion = 0; f.saturation = 0; f.widener = 0;
    f.gateOn = 0; f.filterOn = 0; f.pitchMix = 0; f.pitchSemis = 0;
    f.deessOn = 0;
    p.automation.clear();
    p.masterVol = 1.0f;
}

// Minimal sustained stereo-ish lead (saw, panned) with generous sends,
// so every FX (incl. widener/reverb/delay) has something to act on.
static Project fxProject() {
    Project p;
    p.clearAll();
    p.bpm = 120;
    p.tempoMap.clear();
    fxBypass(p);
    p.ch[5].wave = 1;                 // saw: harmonics for EQ/filter
    p.ch[5].pan = 0.6f;               // stereo difference for widener
    p.ch[5].vol = 0.9f;
    p.ch[5].sendRev = 0.9f;
    p.ch[5].sendDelay = 0.9f;
    for (int b = 0; b < BARS; b++) p.playlist[5][b] = 0;
    p.notes.push_back({5, 0, 0, 16, 57, 115});
    p.notes.push_back({5, 0, 16, 16, 60, 115});
    p.notes.push_back({5, 0, 32, 16, 64, 115});
    p.notes.push_back({5, 0, 48, 16, 57, 115});
    return p;
}

static void rmsLR(const Rendered& r, double& rmsL, double& rmsR) {
    double sl = 0, sr = 0;
    size_t frames = r.buf.size() / 2;
    for (size_t i = 0; i < frames; i++) {
        sl += (double)r.buf[i * 2] * r.buf[i * 2];
        sr += (double)r.buf[i * 2 + 1] * r.buf[i * 2 + 1];
    }
    rmsL = sqrt(sl / std::max<size_t>(1, frames));
    rmsR = sqrt(sr / std::max<size_t>(1, frames));
}

static std::vector<float> sineStereo(double freq, double seconds, float amp) {
    int frames = (int)(seconds * SR);
    std::vector<float> v(frames * 2);
    for (int i = 0; i < frames; i++) {
        float s = amp * (float)sin(2 * PI * freq * i / SR);
        v[i * 2] = s; v[i * 2 + 1] = s;
    }
    return v;
}

int main() {
    // ---- demo render -------------------------------------------------------
    {
        Project p;  // demo
        Rendered r = renderProj(p, 4.0);
        printf("demo rms=%.4f peak=%.4f\n", r.rms, r.peak);
        check(r.rms > 0.01, "demo 4s RMS > 0.01");
        check(r.peak <= 1.0 && r.peak > 0.1, "demo peak in (0.1, 1.0]");
    }

    // ---- swing changes timing ----------------------------------------------
    {
        auto make = [](float swing) {
            Project p; p.clearAll(); p.bpm = 120; p.tempoMap.clear();
            fxBypass(p); p.swing = swing;
            for (int b = 0; b < BARS; b++) p.playlist[2][b] = 0;
            for (int s = 0; s < STEPS; s++) p.ch[2].steps[0][s] = true;
            return p;
        };
        Project a = make(0.0f), b = make(0.55f);
        Rendered ra = renderProj(a, 1.0), rb = renderProj(b, 1.0);
        check(maxDiff(ra, rb) > 0.01, "swing changes timing/output");
    }

    // ---- every FX param changes output vs bypass ----------------------------
    // Each case: modifier A (baseline, may set prerequisites) vs modifier B.
    {
        using Mod = std::function<void(FxParams&)>;
        struct Case { const char* name; Mod a; Mod b; };
        auto none = [](FxParams&) {};
        std::vector<Case> cases = {
            {"eqLow", none, [](FxParams& f){ f.eqLow = 12; }},
            {"eqMid", none, [](FxParams& f){ f.eqMid = 12; }},
            {"eqHigh", none, [](FxParams& f){ f.eqHigh = 12; }},
            {"reverbMix", none, [](FxParams& f){ f.reverbMix = 0.8f; }},
            {"reverbSize",
                [](FxParams& f){ f.reverbMix = 0.8f; f.reverbSize = 0.05f; },
                [](FxParams& f){ f.reverbMix = 0.8f; f.reverbSize = 0.95f; }},
            {"delayMix", none, [](FxParams& f){ f.delayMix = 0.6f; }},
            {"delayBeats",
                [](FxParams& f){ f.delayMix = 0.6f; f.delayBeats = 0.25f; },
                [](FxParams& f){ f.delayMix = 0.6f; f.delayBeats = 1.0f; }},
            {"delayFb",
                [](FxParams& f){ f.delayMix = 0.6f; f.delayFb = 0.0f; },
                [](FxParams& f){ f.delayMix = 0.6f; f.delayFb = 0.85f; }},
            {"chorusMix", none, [](FxParams& f){ f.chorusMix = 0.8f; }},
            {"chorusRate",
                [](FxParams& f){ f.chorusMix = 0.8f; f.chorusRate = 0.2f; },
                [](FxParams& f){ f.chorusMix = 0.8f; f.chorusRate = 5.0f; }},
            {"chorusDepth",
                [](FxParams& f){ f.chorusMix = 0.8f; f.chorusDepth = 0.0f; },
                [](FxParams& f){ f.chorusMix = 0.8f; f.chorusDepth = 1.0f; }},
            {"flangerMix", none, [](FxParams& f){ f.flangerMix = 0.8f; }},
            {"flangerRate",
                [](FxParams& f){ f.flangerMix = 0.8f; f.flangerRate = 0.1f; },
                [](FxParams& f){ f.flangerMix = 0.8f; f.flangerRate = 3.0f; }},
            {"flangerFb",
                [](FxParams& f){ f.flangerMix = 0.8f; f.flangerFb = 0.0f; },
                [](FxParams& f){ f.flangerMix = 0.8f; f.flangerFb = 0.85f; }},
            {"phaserMix", none, [](FxParams& f){ f.phaserMix = 0.8f; }},
            {"phaserRate",
                [](FxParams& f){ f.phaserMix = 0.8f; f.phaserRate = 0.1f; },
                [](FxParams& f){ f.phaserMix = 0.8f; f.phaserRate = 3.0f; }},
            {"distortion", none, [](FxParams& f){ f.distortion = 0.8f; }},
            {"saturation", none, [](FxParams& f){ f.saturation = 0.9f; }},
            {"widener", none, [](FxParams& f){ f.widener = 1.0f; }},
            {"gateOn+thresh", none,
                [](FxParams& f){ f.gateOn = 1; f.gateThresh = -6; }},
            {"gateThresh",
                [](FxParams& f){ f.gateOn = 1; f.gateThresh = -60; },
                [](FxParams& f){ f.gateOn = 1; f.gateThresh = -6; }},
            {"filterOn+cut", none,
                [](FxParams& f){ f.filterOn = 1; f.filterCut = 500; }},
            {"filterCut",
                [](FxParams& f){ f.filterOn = 1; f.filterCut = 8000; },
                [](FxParams& f){ f.filterOn = 1; f.filterCut = 400; }},
            {"filterRes",
                [](FxParams& f){ f.filterOn = 1; f.filterCut = 1000; f.filterRes = 0; },
                [](FxParams& f){ f.filterOn = 1; f.filterCut = 1000; f.filterRes = 1; }},
            {"pitchMix",
                [](FxParams& f){ f.pitchSemis = 12; f.pitchMix = 0; },
                [](FxParams& f){ f.pitchSemis = 12; f.pitchMix = 0.8f; }},
            {"pitchSemis",
                [](FxParams& f){ f.pitchMix = 0.8f; f.pitchSemis = -12; },
                [](FxParams& f){ f.pitchMix = 0.8f; f.pitchSemis = 12; }},
            {"compOn", none,
                [](FxParams& f){ f.compOn = 1; f.compThresh = -24; f.compRatio = 8; }},
            {"compThresh",
                [](FxParams& f){ f.compOn = 1; f.compThresh = -6; f.compRatio = 4; },
                [](FxParams& f){ f.compOn = 1; f.compThresh = -36; f.compRatio = 4; }},
            {"compRatio",
                [](FxParams& f){ f.compOn = 1; f.compThresh = -24; f.compRatio = 1.5f; },
                [](FxParams& f){ f.compOn = 1; f.compThresh = -24; f.compRatio = 12; }},
            {"limiterOn", none,
                [](FxParams& f){ f.limiterOn = 1; f.limiterCeil = 0.2f; }},
            {"limiterCeil",
                [](FxParams& f){ f.limiterOn = 1; f.limiterCeil = 0.8f; },
                [](FxParams& f){ f.limiterOn = 1; f.limiterCeil = 0.2f; }},
        };
        for (auto& c : cases) {
            Project pa = fxProject(), pb = fxProject();
            c.a(pa.fx); c.b(pb.fx);
            Rendered ra = renderProj(pa, 1.25), rb = renderProj(pb, 1.25);
            double d = maxDiff(ra, rb);
            char label[96];
            snprintf(label, sizeof label, "FX param changes output: %s (maxdiff %.4f)",
                     c.name, d);
            check(d > 0.002, label);
        }
    }

    // ---- compressor reduces peak of loud signal -----------------------------
    {
        Project pa = fxProject(), pb = fxProject();
        pa.ch[5].vol = pb.ch[5].vol = 1.0f;
        pb.fx.compOn = 1; pb.fx.compThresh = -24; pb.fx.compRatio = 10;
        Rendered ra = renderProj(pa, 2.0), rb = renderProj(pb, 2.0);
        printf("comp peak off=%.4f on=%.4f\n", ra.peak, rb.peak);
        check(rb.peak < 0.6 * ra.peak, "compressor reduces loud peak");
    }

    // ---- gate silences quiet signal ------------------------------------------
    {
        auto make = [](bool gate) {
            Project p = fxProject();
            p.notes.clear();
            p.notes.push_back({5, 0, 0, 32, 57, 18});   // quiet
            p.ch[5].vol = 0.4f;
            if (gate) { p.fx.gateOn = 1; p.fx.gateThresh = -20; }
            return p;
        };
        Project pa = make(false), pb = make(true);
        Rendered ra = renderProj(pa, 2.0), rb = renderProj(pb, 2.0);
        double qa = rmsRange(ra, 0.5, 2.0), qb = rmsRange(rb, 0.5, 2.0);
        printf("gate rms open=%.5f gated=%.5f\n", qa, qb);
        check(qa > 0.002 && qb < 0.2 * qa, "gate silences quiet signal");
    }

    // ---- limiter ceiling holds ------------------------------------------------
    {
        Project p = fxProject();
        p.fx.limiterOn = 1; p.fx.limiterCeil = 0.3f;
        Rendered r = renderProj(p, 2.0);
        check(r.peak <= 0.3001 && r.peak > 0.15, "limiter ceiling holds");
    }

    // ---- sampler voice plays loaded sine ---------------------------------------
    {
        Project p; p.clearAll(); p.bpm = 120; p.tempoMap.clear(); fxBypass(p);
        p.sampler.lr = sineStereo(440, 0.5, 0.8f);
        p.sampler.sr = SR; p.samplerRoot = 60;
        for (int b = 0; b < BARS; b++) p.playlist[9][b] = 0;
        p.notes.push_back({9, 0, 0, 8, 60, 120});
        Rendered r = renderProj(p, 1.0);
        printf("sampler rms=%.4f\n", r.rms);
        check(r.rms > 0.03, "sampler voice plays loaded sine");
    }

    // ---- audio clip plays -------------------------------------------------------
    {
        Project p; p.clearAll(); p.bpm = 120; p.tempoMap.clear(); fxBypass(p);
        Take t; t.audio.lr = sineStereo(330, 1.0, 0.8f); t.audio.sr = SR;
        t.startBar = 0;
        p.takes[0].push_back(t);
        p.clips.push_back({10, 0, 2, 0, 1.0f, 0.0f});
        Rendered r = renderProj(p, 1.0);
        printf("clip rms=%.4f\n", r.rms);
        check(r.rms > 0.03, "audio clip plays");
    }

    // ---- comp take plays when lane playlist on ----------------------------------
    {
        Project p; p.clearAll(); p.bpm = 120; p.tempoMap.clear(); fxBypass(p);
        Take t; t.audio.lr = sineStereo(262, 2.0, 0.8f); t.audio.sr = SR;
        t.startBar = 0;
        p.takes[1].push_back(t);
        p.compTake[1][0] = 0;
        p.playlist[11][0] = 0;
        Rendered r = renderProj(p, 1.0);
        check(r.rms > 0.03, "comp take plays (playlist on)");
        Project q = p; q.playlist[11][0] = -1;
        Rendered rq = renderProj(q, 1.0);
        check(rq.rms < 0.001, "comp take silent (playlist off)");
    }

    // ---- recording capture -> take -> playback ----------------------------------
    {
        Project p; p.clearAll(); p.bpm = 120; p.tempoMap.clear(); fxBypass(p);
        Engine e; e.proj = &p;
        e.startCapture(2);
        std::vector<float> in = sineStereo(392, 0.5, 0.7f);
        e.feedInput(in.data(), (int)(in.size() / 2));
        bool ok = e.finishCaptureToTake(1);
        check(ok && p.takes[1].size() == 1 && p.takes[1][0].startBar == 2 &&
              p.takes[1][0].audio.lr.size() == in.size() &&
              p.compTake[1][2] == 0 && p.playlist[11][2] == 0,
              "recording capture -> take");
        Rendered r = renderProj(p, 1.0, true, 2);
        check(r.rms > 0.03, "recorded take plays back at its bar");
    }

    // ---- tempo map ---------------------------------------------------------------
    {
        Project p; p.clearAll();
        p.bpm = 128;
        p.tempoMap = {{0, 120}, {4, 90}, {8, 140}};
        check(p.bpmAtBar(0) == 120 && p.bpmAtBar(3) == 120 &&
              p.bpmAtBar(4) == 90 && p.bpmAtBar(7) == 90 &&
              p.bpmAtBar(8) == 140 && p.bpmAtBar(20) == 140,
              "tempo map bpmAtBar");
        Engine e; e.proj = &p; e.songMode = true;
        e.seekBar(8);
        double expect = SR * 60.0 / 140 / 4.0;
        check(fabs(e.samplesPerStep() - expect) < 0.01,
              "samplesPerStep follows tempo map");
    }

    // ---- automation interpolation + applied in render ------------------------------
    {
        Project p; p.clearAll();
        p.automation = {{0, 0, 0.0f}, {0, 4, 1.0f}};
        check(fabsf(p.autoValue(0, 2, -1) - 0.5f) < 1e-6 &&
              fabsf(p.autoValue(0, 0, -1) - 0.0f) < 1e-6 &&
              fabsf(p.autoValue(0, 8, -1) - 1.0f) < 1e-6,
              "automation value interpolation");

        Project pa = fxProject(), pb = fxProject();
        pb.automation.push_back({0, 0, 0.0f});   // masterVol -> 0
        Rendered ra = renderProj(pa, 1.0), rb = renderProj(pb, 1.0);
        check(ra.rms > 0.01 && rb.rms < 0.001,
              "masterVol automation applied in render");

        Project pc = fxProject(), pd = fxProject();
        pd.automation.push_back({3, 0, 0.0f});   // filterCut norm 0 -> 200 Hz
        Rendered rc = renderProj(pc, 1.0), rd = renderProj(pd, 1.0);
        check(maxDiff(rc, rd) > 0.01, "filterCut automation applied in render");
    }

    // ---- metronome adds energy -------------------------------------------------------
    {
        auto make = [](bool metro) {
            Project p; p.clearAll(); p.bpm = 120; p.tempoMap.clear();
            fxBypass(p); p.metronome = metro;
            return p;
        };
        Project pa = make(false), pb = make(true);
        Rendered ra = renderProj(pa, 2.0), rb = renderProj(pb, 2.0);
        printf("metronome rms off=%.5f on=%.5f\n", ra.rms, rb.rms);
        check(ra.rms < 0.001 && rb.rms > 0.005, "metronome adds energy");
    }

    // ---- pattern B drums fire in song bar 8 ---------------------------------------------
    {
        Project p;  // demo: bar 8 playlist drums = pattern 1 (B)
        check(p.playlist[0][8] == 1, "demo bar8 kick pattern is B");
        Engine e; e.proj = &p; e.songMode = true;
        check(e.patternAt(0, 8) == 1, "patternAt bar8 = 1");
        Rendered r = renderProj(p, 1.8, true, 8);
        Project q = p;
        q.playlist[0][8] = q.playlist[1][8] = q.playlist[2][8] = -1;
        Rendered rq = renderProj(q, 1.8, true, 8);
        printf("bar8 rms with drums=%.4f without=%.4f\n", r.rms, rq.rms);
        check(maxDiff(r, rq) > 0.05 && r.rms > rq.rms,
              "pattern B drums fire in song bar 8");
    }

    // ---- pattern mode uses playlist[9][BARS-1] convention ---------------------------------
    {
        auto make = [](int pat) {
            Project p; p.clearAll(); p.bpm = 120; p.tempoMap.clear();
            fxBypass(p);
            for (int s = 0; s < STEPS; s += 2) p.ch[2].steps[2][s] = true;
            p.playlist[9][BARS - 1] = pat;
            return p;
        };
        Project pa = make(2), pb = make(0);
        Rendered ra = renderProj(pa, 1.0, false), rb = renderProj(pb, 1.0, false);
        check(ra.rms > 0.005 && rb.rms < 0.001,
              "pattern mode pattern from playlist[9][31]");
    }

    // ---- loop region ---------------------------------------------------------------------
    {
        Project p; p.clearAll(); p.bpm = 120; p.tempoMap.clear(); fxBypass(p);
        p.loopOn = true; p.loopStart = 2; p.loopEnd = 4;
        Engine e; e.proj = &p; e.songMode = true;
        e.seekBar(2);
        e.playing = true;
        std::vector<float> buf(SR * 2);
        for (int i = 0; i < 5; i++) e.render(buf.data(), SR);  // 5 s, loop is 4 s
        int bar = e.currentBar();
        printf("loop currentBar after 5s=%d\n", bar);
        check(bar >= 2 && bar < 4, "loop region wraps");
        e.stop();
        check(!e.playing && e.stepPos == 0, "stop resets transport");
    }

    // ---- buses + sends routing sanity ------------------------------------------------------
    {
        Project pa = fxProject(), pb = fxProject();
        pb.ch[5].bus = 1;
        pb.busVol[0] = 0.0f;    // routed to a silent bus
        Rendered ra = renderProj(pa, 1.0), rb = renderProj(pb, 1.0);
        check(ra.rms > 0.01 && rb.rms < 0.2 * ra.rms,
              "bus routing scaled by busVol");
    }

    // ---- NaN guard ----------------------------------------------------------------------------
    {
        FxParams f;
        FxChain fx; fx.p = &f;
        float L = NAN, R = INFINITY;
        fx.process(L, R, NAN, 0, 0, NAN, 120);
        bool ok = std::isfinite(L) && std::isfinite(R);
        for (int i = 0; i < 1000; i++) {
            L = 0.5f; R = -0.5f;
            fx.process(L, R, 0.5f, 0.5f, 0.5f, 0.5f, 120);
            ok = ok && std::isfinite(L) && std::isfinite(R);
        }
        check(ok, "NaN/Inf guard in FxChain");
    }

    // ---- v3: 16 channels, demo content --------------------------------------
    {
        Project p;  // demo
        check(NCH == 16, "v3 NCH == 16");
        check(p.ch[12].kind == K_808 && p.ch[13].kind == K_EPIANO &&
              p.ch[14].kind == K_MULTI && p.ch[15].kind == K_PERC,
              "v3 appended channel kinds 12-15");
        check(std::string(p.ch[12].name) == "808" &&
              std::string(p.ch[13].name) == "Electric Piano" &&
              std::string(p.ch[14].name) == "Multi-Sampler" &&
              std::string(p.ch[15].name) == "Percussion",
              "v3 appended channel names");
        check(isDrum(0) && isDrum(3) && isDrum(15) && !isDrum(12) &&
              isMelodic(4) && isMelodic(9) && isMelodic(12) && isMelodic(13) &&
              isMelodic(14) && !isMelodic(15) && !isMelodic(10) &&
              isAudio(10) && isAudio(11) && !isAudio(12) && !isAudio(-1),
              "v3 isDrum/isMelodic/isAudio");
        int notes808 = 0, percSteps = 0;
        for (auto& n : p.notes) if (n.channel == 12) notes808++;
        for (int s = 0; s < STEPS; s++) if (p.ch[15].steps[0][s]) percSteps++;
        check(notes808 >= 4 && percSteps >= 8, "demo has 808 notes + perc steps");
        check(p.playlist[12][8] == 0 && p.playlist[15][0] == 0 &&
              p.playlist[15][8] == 1 && p.playlist[13][0] == -1 &&
              p.playlist[14][0] == -1,
              "demo playlist entries for new channels");
        Rendered r = renderProj(p, 8.0);   // through bar 4 (808 in from bar 2)
        printf("demo 8s rms=%.4f peak=%.4f\n", r.rms, r.peak);
        check(r.rms > 0.01 && r.peak <= 1.0, "16ch demo render audible, peak ok");
        // muting the new channels must change the demo render
        Project q = p; q.ch[12].mute = true; q.ch[15].mute = true;
        Rendered rq = renderProj(q, 8.0);
        check(maxDiff(r, rq) > 0.02, "demo 808+perc contribute to render");
    }

    // ---- v3: clearAll resets new fields ---------------------------------------
    {
        Project p;
        p.markers.push_back({4, "Drop"});
        p.cc.push_back({5, 0, 0, 1, 90});
        p.arpOn = 1; p.arpMode = 3; p.arpRate = 4; p.arpOct = 2;
        p.frozen[12] = true; p.trackColor[5] = 12345; p.timeSigDen = 8;
        p.clearAll();
        check(p.markers.empty() && p.cc.empty() && p.arpOn == 0 &&
              p.arpMode == 0 && p.arpRate == 2 && p.arpOct == 1 &&
              !p.frozen[12] && p.trackColor[5] == -1 && p.timeSigDen == 4,
              "clearAll resets v3 fields");
    }

    // ---- v3: each new voice is audible -----------------------------------------
    {
        auto single = [](int channel) {
            Project p; p.clearAll(); p.bpm = 120; p.tempoMap.clear(); fxBypass(p);
            for (int b = 0; b < BARS; b++) p.playlist[channel][b] = 0;
            return p;
        };
        Project p808 = single(12);
        p808.notes.push_back({12, 0, 0, 16, 33, 120});
        Rendered r808 = renderProj(p808, 2.0);
        printf("808 rms=%.4f\n", r808.rms);
        check(r808.rms > 0.05, "808 voice audible (pitched sub)");
        // 808 is pitched: a higher note must render differently
        Project p808b = single(12);
        p808b.notes.push_back({12, 0, 0, 16, 45, 120});
        check(maxDiff(r808, renderProj(p808b, 2.0)) > 0.05, "808 pitch follows note");

        Project pep = single(13);
        pep.notes.push_back({13, 0, 0, 16, 60, 110});
        pep.notes.push_back({13, 0, 0, 16, 64, 110});
        Rendered rep = renderProj(pep, 2.0);
        printf("epiano rms=%.4f\n", rep.rms);
        check(rep.rms > 0.02, "electric piano voice audible");

        auto multi = [&](int vel) {
            Project p = single(14);
            p.sampler.lr = sineStereo(440, 1.0, 0.8f);
            p.sampler.sr = SR; p.samplerRoot = 60;
            p.notes.push_back({14, 0, 0, 8, 60, vel});
            p.notes.push_back({14, 0, 0, 8, 67, vel});   // poly
            return p;
        };
        Project pmHi = multi(120), pmLo = multi(35);
        Rendered rmHi = renderProj(pmHi, 1.0), rmLo = renderProj(pmLo, 1.0);
        printf("multi rms hi=%.4f lo=%.4f\n", rmHi.rms, rmLo.rms);
        check(rmHi.rms > 0.03 && rmLo.rms > 0.002 && rmLo.rms < rmHi.rms,
              "multi-sampler audible, velocity layer scales level");

        Project pperc = single(15);
        for (int s = 0; s < STEPS; s += 2) {
            pperc.ch[15].steps[0][s] = true;
            pperc.ch[15].stepVel[0][s] = (s % 4 == 2) ? 120 : 60;
        }
        Rendered rperc = renderProj(pperc, 2.0);
        printf("perc rms=%.4f\n", rperc.rms);
        check(rperc.rms > 0.005, "percussion voice audible from steps");
    }

    // ---- v3: de-esser reduces HF energy, leaves LF alone ------------------------
    {
        auto runFx = [](double freq, bool deessOn) {
            FxParams f;
            f.compOn = 0; f.limiterOn = 0; f.reverbMix = 0; f.delayMix = 0;
            f.saturation = 0; f.widener = 0;
            f.deessOn = deessOn ? 1 : 0; f.deessFreq = 6500; f.deessThresh = -24;
            FxChain fx; fx.p = &f;
            double sum = 0; int count = 0;
            for (int i = 0; i < SR; i++) {
                float s = 0.8f * (float)sin(2 * PI * freq * i / SR);
                float L = s, R = s;
                fx.process(L, R, 0, 0, 0, 0, 120);
                if (i >= SR / 2) { sum += (double)L * L; count++; }
            }
            return sqrt(sum / count);
        };
        double hfOff = runFx(9000, false), hfOn = runFx(9000, true);
        double lfOff = runFx(220, false), lfOn = runFx(220, true);
        printf("deess HF rms off=%.4f on=%.4f | LF off=%.4f on=%.4f\n",
               hfOff, hfOn, lfOff, lfOn);
        check(hfOn < 0.45 * hfOff, "de-esser reduces HF energy");
        check(lfOn > 0.9 * lfOff, "de-esser leaves LF energy alone");
    }

    // ---- v3: arpeggiator ----------------------------------------------------------
    {
        auto chord = [](int arpOn, int mode, int rate, int oct) {
            Project p; p.clearAll(); p.bpm = 120; p.tempoMap.clear(); fxBypass(p);
            for (int b = 0; b < BARS; b++) p.playlist[6][b] = 0;
            p.notes.push_back({6, 0, 0, 64, 57, 100});
            p.notes.push_back({6, 0, 0, 64, 60, 100});
            p.notes.push_back({6, 0, 0, 64, 64, 100});
            p.arpOn = arpOn; p.arpMode = mode; p.arpRate = rate; p.arpOct = oct;
            return p;
        };
        Project pOff = chord(0, 0, 2, 1), pUp = chord(1, 0, 2, 1);
        Rendered rOff = renderProj(pOff, 2.0), rUp = renderProj(pUp, 2.0);
        printf("arp rms off=%.4f up=%.4f\n", rOff.rms, rUp.rms);
        check(rUp.rms > 0.01, "arp render audible");
        check(maxDiff(rOff, rUp) > 0.02, "arp render differs from chord");
        for (int mode = 1; mode <= 3; mode++) {
            Project pm = chord(1, mode, 2, 2);
            Rendered rm = renderProj(pm, 2.0);
            char label[64];
            snprintf(label, sizeof label, "arp mode %d audible + differs from up", mode);
            check(rm.rms > 0.01 && maxDiff(rm, rUp) > 0.01, label);
        }
        Project pRand1 = chord(1, 3, 2, 1), pRand2 = chord(1, 3, 2, 1);
        check(maxDiff(renderProj(pRand1, 2.0), renderProj(pRand2, 2.0)) == 0.0,
              "arp random mode is seeded/deterministic");
        Project pRate = chord(1, 0, 4, 1);
        check(maxDiff(renderProj(pRate, 2.0), rUp) > 0.01, "arp rate changes render");
    }

    // ---- v3: CC events (volume / pan / cutoff) -------------------------------------
    {
        auto lead = []() {
            Project p; p.clearAll(); p.bpm = 120; p.tempoMap.clear(); fxBypass(p);
            p.ch[5].wave = 1; p.ch[5].vol = 0.9f;
            for (int b = 0; b < BARS; b++) p.playlist[5][b] = 0;
            p.notes.push_back({5, 0, 0, 32, 57, 115});
            return p;
        };
        Project pBase = lead();
        Rendered rBase = renderProj(pBase, 1.0);
        Project pVol = lead(); pVol.cc.push_back({5, 0, 0, 7, 0});
        Rendered rVol = renderProj(pVol, 1.0);
        check(rBase.rms > 0.01 && rVol.rms < 0.05 * rBase.rms,
              "CC7 volume 0 silences channel");
        Project pPan = lead(); pPan.cc.push_back({5, -1, 0, 10, 0});  // hard left
        Rendered rPan = renderProj(pPan, 1.0);
        double l = 0, r = 0; rmsLR(rPan, l, r);
        printf("cc10 pan L=%.4f R=%.4f\n", l, r);
        check(l > 0.01 && r < 0.1 * l, "CC10 pan hard left");
        Project pCutLo = lead(); pCutLo.cc.push_back({5, 0, 0, 1, 0});
        Project pCutHi = lead(); pCutHi.cc.push_back({5, 0, 0, 1, 127});
        check(maxDiff(renderProj(pCutLo, 1.0), renderProj(pCutHi, 1.0)) > 0.01,
              "CC1 mod changes filter cutoff");
    }

    // ---- v3: frozen track is muted in engine render ---------------------------------
    {
        Project p; p.clearAll(); p.bpm = 120; p.tempoMap.clear(); fxBypass(p);
        for (int b = 0; b < BARS; b++) p.playlist[5][b] = 0;
        p.notes.push_back({5, 0, 0, 32, 57, 115});
        Rendered rLive = renderProj(p, 1.0);
        p.frozen[5] = true;
        Rendered rFrozen = renderProj(p, 1.0);
        printf("frozen rms live=%.4f frozen=%.5f\n", rLive.rms, rFrozen.rms);
        check(rLive.rms > 0.01 && rFrozen.rms < 0.001,
              "frozen channel muted in engine render");
        Engine e; e.proj = &p;
        check(!e.audible(5), "frozen channel not audible()");
    }

    printf("TOTAL pass=%d fail=%d\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
