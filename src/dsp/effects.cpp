// AURVSTUDIO v3 DSP effects chain (original implementations)
// Order: gate -> resonant filter -> distortion/saturation ->
//        chorus/flanger/phaser -> pitch shifter -> stereo widener ->
//        + reverb/delay sends (wet) -> 3-band EQ -> de-esser ->
//        compressor -> limiter.
// All buffers are preallocated in the constructor; process() never allocates.
#include "effects.h"
#include <cmath>
#include <algorithm>

namespace aurv {
namespace {
float clampf(float x, float lo, float hi) { return std::max(lo, std::min(hi, x)); }
float sane(float x) { return std::isfinite(x) ? x : 0.0f; }

// Fractional-delay read from a circular buffer, `delay` samples behind `idx`
// (idx is the next write position, so delay>=1 reads already-written data).
float readDelay(const std::vector<float>& buf, size_t idx, double delay) {
    const double n = (double)buf.size();
    if (n < 2) return 0.0f;
    delay = std::max(1.0, std::min(n - 2.0, delay));
    double pos = (double)idx - delay;
    while (pos < 0) pos += n;
    size_t i0 = (size_t)pos;
    size_t i1 = (i0 + 1) % buf.size();
    double frac = pos - (double)i0;
    return (float)(buf[i0] * (1.0 - frac) + buf[i1] * frac);
}
} // namespace

// ---- RBJ biquad coefficient helpers -------------------------------------
void peaking(Biquad& q, double f, double db, double Q) {
    f = std::max(30.0, std::min(18000.0, f));
    Q = std::max(0.2, Q);
    double A = pow(10.0, db / 40.0), w = 2 * PI * f / SR;
    double al = sin(w) / (2 * Q), cw = cos(w), a0 = 1 + al / A;
    q.set((1 + al * A) / a0, (-2 * cw) / a0, (1 - al * A) / a0,
          (-2 * cw) / a0, (1 - al / A) / a0);
}
void lowpass(Biquad& q, double f, double Q) {
    f = std::max(30.0, std::min(18000.0, f));
    Q = std::max(0.2, Q);
    double w = 2 * PI * f / SR, al = sin(w) / (2 * Q), cw = cos(w), a0 = 1 + al;
    q.set(((1 - cw) / 2) / a0, (1 - cw) / a0, ((1 - cw) / 2) / a0,
          (-2 * cw) / a0, (1 - al) / a0);
}
void highpass(Biquad& q, double f, double Q) {
    f = std::max(30.0, std::min(18000.0, f));
    Q = std::max(0.2, Q);
    double w = 2 * PI * f / SR, al = sin(w) / (2 * Q), cw = cos(w), a0 = 1 + al;
    q.set(((1 + cw) / 2) / a0, (-(1 + cw)) / a0, ((1 + cw) / 2) / a0,
          (-2 * cw) / a0, (1 - al) / a0);
}

// ---- FxChain -------------------------------------------------------------
FxChain::FxChain() {
    delayBufL.assign(SR * 2, 0.0f);           // up to 2 s delay
    delayBufR.assign(SR * 2, 0.0f);
    modBufL.assign(8192, 0.0f);               // chorus/flanger (~185 ms)
    modBufR.assign(8192, 0.0f);
    pitchBufL.assign(8192, 0.0f);             // pitch shifter window source
    pitchBufR.assign(8192, 0.0f);
    // Schroeder reverb: 4 damped combs + 2 series allpasses per side,
    // mutually prime-ish lengths, L/R slightly detuned for width.
    const int cl[4] = {1557, 1617, 1491, 1422};
    const int cr[4] = {1617, 1557, 1422, 1491};
    for (int i = 0; i < 4; i++) { combsL[i].init(cl[i]); combsR[i].init(cr[i]); }
    apL[0].init(556); apL[1].init(441);
    apR[0].init(441); apR[1].init(556);
    compEnv = 1.0f;   // smoothed compressor gain (see process)
    gateGain = 0.0f;  // gate starts closed; opens within ~2 ms on loud signal
}

void FxChain::reset() {
    for (int i = 0; i < 3; i++) { eqL[i].reset(); eqR[i].reset(); lastEq[i] = 99.0f; }
    filtL.reset(); filtR.reset(); lastCut = -1; lastRes = -1;
    std::fill(delayBufL.begin(), delayBufL.end(), 0.0f);
    std::fill(delayBufR.begin(), delayBufR.end(), 0.0f);
    std::fill(modBufL.begin(), modBufL.end(), 0.0f);
    std::fill(modBufR.begin(), modBufR.end(), 0.0f);
    std::fill(pitchBufL.begin(), pitchBufL.end(), 0.0f);
    std::fill(pitchBufR.begin(), pitchBufR.end(), 0.0f);
    delayIdx = modIdx = pitchIdx = 0;
    modPhase = phasPhase = pitchPhase = 0;
    for (int i = 0; i < 4; i++) {
        std::fill(combsL[i].buf.begin(), combsL[i].buf.end(), 0.0f);
        std::fill(combsR[i].buf.begin(), combsR[i].buf.end(), 0.0f);
        combsL[i].idx = combsR[i].idx = 0;
        combsL[i].damp = combsR[i].damp = 0;
        phasL[i] = PhasStage(); phasR[i] = PhasStage();
    }
    for (int i = 0; i < 2; i++) {
        std::fill(apL[i].buf.begin(), apL[i].buf.end(), 0.0f);
        std::fill(apR[i].buf.begin(), apR[i].buf.end(), 0.0f);
        apL[i].idx = apR[i].idx = 0;
    }
    compEnv = 1.0f; gateEnv = 0.0f; gateGain = 0.0f;
    for (int i = 0; i < 2; i++) {
        deessHpL[i].reset(); deessHpR[i].reset();
        deessLpL[i].reset(); deessLpR[i].reset();
    }
    deessEnv = 0.0f; deessGain = 1.0f; lastDeessFreq = -1.0f;
}

void FxChain::process(float& L, float& R, float sendRevL, float sendRevR,
                      float sendDelL, float sendDelR, int bpm) {
    L = sane(L); R = sane(R);
    sendRevL = sane(sendRevL); sendRevR = sane(sendRevR);
    sendDelL = sane(sendDelL); sendDelR = sane(sendDelR);
    if (!p) return;
    FxParams& f = *p;
    bpm = std::max(20, std::min(400, bpm));

    // ---- noise gate -------------------------------------------------------
    {
        float peak = std::max(fabsf(L), fabsf(R));
        float a = peak > gateEnv ? 0.05f : 0.0002f;   // fast attack, slow release
        gateEnv += (peak - gateEnv) * a;
        if (f.gateOn > 0.5f) {
            float thresh = powf(10.0f, clampf(f.gateThresh, -90.0f, 0.0f) / 20.0f);
            float target = gateEnv >= thresh ? 1.0f : 0.0f;
            // ~1 ms opening, ~45 ms closing (click-free enough, still tight)
            float coeff = target > gateGain ? 0.02f : 0.0005f;
            gateGain += (target - gateGain) * coeff;
            L *= gateGain; R *= gateGain;
        } else {
            gateGain = 1.0f;
        }
    }

    // ---- resonant lowpass filter ------------------------------------------
    if (f.filterOn > 0.5f) {
        float cut = clampf(f.filterCut, 40.0f, 18000.0f);
        float res = clampf(f.filterRes, 0.0f, 1.0f);
        if (fabsf(cut - lastCut) > 1.0f || fabsf(res - lastRes) > 0.001f) {
            lastCut = cut; lastRes = res;
            double Q = 0.707 + res * 7.0;              // res 0..1 -> Q .7..7.7
            lowpass(filtL, cut, Q);
            lowpass(filtR, cut, Q);
        }
        L = sane(filtL.process(L));
        R = sane(filtR.process(R));
    }

    // ---- distortion (tanh drive) + saturation (soft cubic) -----------------
    if (f.distortion > 0.001f) {
        float d = clampf(f.distortion, 0.0f, 1.0f);
        float drive = 1.0f + d * 24.0f;
        float norm = 1.0f + d * 2.0f;                 // tame level jump
        L = tanhf(drive * L) / norm;
        R = tanhf(drive * R) / norm;
    }
    if (f.saturation > 0.001f) {
        float s = clampf(f.saturation, 0.0f, 1.0f);
        // soft-knee cubic blended in; adds odd harmonics gently
        L = L - s * 0.30f * L * L * L + s * 0.10f * tanhf(2.0f * L);
        R = R - s * 0.30f * R * R * R + s * 0.10f * tanhf(2.0f * R);
    }

    // ---- chorus / flanger (shared modulated delay line) --------------------
    // modPhase is elapsed seconds; each effect derives its own LFO from it,
    // so chorus and flanger rates stay independent with one phase member.
    {
        bool chorusOn = f.chorusMix > 0.001f;
        bool flangerOn = f.flangerMix > 0.001f;
        float inL = L, inR = R;
        if (flangerOn) {  // feedback from the current flanger tap
            double ph = 2 * PI * clampf(f.flangerRate, 0.01f, 10.0f) * modPhase;
            double tapL = (2.5 + 2.0 * sin(ph)) * SR / 1000.0;
            double tapR = (2.5 + 2.0 * sin(ph + PI * 0.5)) * SR / 1000.0;
            float fb = clampf(f.flangerFb, -0.9f, 0.9f);
            inL += fb * readDelay(modBufL, modIdx, tapL);
            inR += fb * readDelay(modBufR, modIdx, tapR);
        }
        modBufL[modIdx] = sane(inL);
        modBufR[modIdx] = sane(inR);
        size_t writeIdx = modIdx;
        modIdx = (modIdx + 1) % modBufL.size();
        // reads are relative to the next write position
        if (chorusOn) {
            double ph = 2 * PI * clampf(f.chorusRate, 0.01f, 10.0f) * modPhase;
            double depthMs = clampf(f.chorusDepth, 0.0f, 1.0f) * 10.0;
            double tapL = (15.0 + depthMs * sin(ph)) * SR / 1000.0;
            double tapR = (15.0 + depthMs * sin(ph + PI * 0.5)) * SR / 1000.0;
            float m = clampf(f.chorusMix, 0.0f, 1.0f);
            L = L * (1.0f - 0.5f * m) + readDelay(modBufL, modIdx, tapL) * m;
            R = R * (1.0f - 0.5f * m) + readDelay(modBufR, modIdx, tapR) * m;
        }
        if (flangerOn) {
            double ph = 2 * PI * clampf(f.flangerRate, 0.01f, 10.0f) * modPhase;
            double tapL = (2.5 + 2.0 * sin(ph)) * SR / 1000.0;
            double tapR = (2.5 + 2.0 * sin(ph + PI * 0.5)) * SR / 1000.0;
            float m = clampf(f.flangerMix, 0.0f, 1.0f);
            L = L * (1.0f - 0.5f * m) + readDelay(modBufL, modIdx, tapL) * m;
            R = R * (1.0f - 0.5f * m) + readDelay(modBufR, modIdx, tapR) * m;
        }
        (void)writeIdx;
        modPhase += 1.0 / SR;
        if (modPhase > 3600.0) modPhase -= 3600.0;
    }

    // ---- phaser (4 allpass stages, swept) ----------------------------------
    if (f.phaserMix > 0.001f) {
        double ph = 2 * PI * clampf(f.phaserRate, 0.01f, 10.0f) * phasPhase;
        // exponential sweep 200 Hz .. 2 kHz, L/R offset by a quarter cycle
        double fcL = 200.0 * pow(10.0, 0.5 + 0.5 * sin(ph));
        double fcR = 200.0 * pow(10.0, 0.5 + 0.5 * sin(ph + PI * 0.5));
        auto coeff = [](double fc) {
            double t = tan(PI * std::max(40.0, std::min(12000.0, fc)) / SR);
            return (float)((1.0 - t) / (1.0 + t));
        };
        float aL = coeff(fcL), aR = coeff(fcR);
        float yL = L, yR = R;
        for (int i = 0; i < 4; i++) {
            yL = phasL[i].process(yL, aL);
            yR = phasR[i].process(yR, aR);
        }
        float m = clampf(f.phaserMix, 0.0f, 1.0f);
        L = L * (1.0f - 0.5f * m) + sane(yL) * m;
        R = R * (1.0f - 0.5f * m) + sane(yR) * m;
    }
    phasPhase += 1.0 / SR;
    if (phasPhase > 3600.0) phasPhase -= 3600.0;

    // ---- pitch shifter (dual delay-line crossfade) -------------------------
    {
        pitchBufL[pitchIdx] = sane(L);
        pitchBufR[pitchIdx] = sane(R);
        pitchIdx = (pitchIdx + 1) % pitchBufL.size();
        if (f.pitchMix > 0.001f) {
            const double W = 2048.0;                    // crossfade window
            double ratio = pow(2.0, clampf(f.pitchSemis, -24.0f, 24.0f) / 12.0);
            double ph = pitchPhase;                     // 0..1
            double phB = ph + 0.5; if (phB >= 1.0) phB -= 1.0;
            double wA = sin(PI * ph); wA *= wA;         // 0 at wrap, 1 mid-window
            double wB = sin(PI * phB); wB *= wB;        // wA + wB == 1
            float sL = (float)(readDelay(pitchBufL, pitchIdx, 1.0 + ph * W) * wA +
                               readDelay(pitchBufL, pitchIdx, 1.0 + phB * W) * wB);
            float sR = (float)(readDelay(pitchBufR, pitchIdx, 1.0 + ph * W) * wA +
                               readDelay(pitchBufR, pitchIdx, 1.0 + phB * W) * wB);
            float m = clampf(f.pitchMix, 0.0f, 1.0f);
            L = L * (1.0f - m) + sL * m;
            R = R * (1.0f - m) + sR * m;
            pitchPhase += (1.0 - ratio) / W;
            pitchPhase -= floor(pitchPhase);            // wrap to 0..1
        }
    }

    // ---- stereo widener (mid/side) ------------------------------------------
    if (f.widener > 0.001f) {
        float w = clampf(f.widener, 0.0f, 1.0f);
        float mid = 0.5f * (L + R), side = 0.5f * (L - R) * (1.0f + w * 1.5f);
        L = mid + side;
        R = mid - side;
    }

    // ---- sends: stereo feedback delay (ping-pong) ---------------------------
    {
        double delaySamples = clampf(f.delayBeats, 0.01f, 8.0f) * 60.0 / bpm * SR;
        float dL = readDelay(delayBufL, delayIdx, delaySamples);
        float dR = readDelay(delayBufR, delayIdx, delaySamples);
        float fb = clampf(f.delayFb, -0.92f, 0.92f);
        delayBufL[delayIdx] = sane(sendDelL + dR * fb);   // cross-feedback
        delayBufR[delayIdx] = sane(sendDelR + dL * fb);
        delayIdx = (delayIdx + 1) % delayBufL.size();
        float m = clampf(f.delayMix, 0.0f, 1.0f);
        L += dL * m;
        R += dR * m;
    }

    // ---- sends: Schroeder reverb (size -> comb feedback) --------------------
    {
        float size = clampf(f.reverbSize, 0.0f, 1.0f);
        float fb = 0.70f + 0.28f * size;               // longer tail when bigger
        float wetL = 0, wetR = 0;
        for (int i = 0; i < 4; i++) {
            wetL += combsL[i].process(sendRevL * 0.25f, fb);
            wetR += combsR[i].process(sendRevR * 0.25f, fb);
        }
        wetL = apL[1].process(apL[0].process(wetL * 0.25f));
        wetR = apR[1].process(apR[0].process(wetR * 0.25f));
        float m = clampf(f.reverbMix, 0.0f, 1.0f);
        L += sane(wetL) * m;
        R += sane(wetR) * m;
    }

    // ---- 3-band EQ ------------------------------------------------------------
    {
        float e[3] = {clampf(f.eqLow, -24.0f, 24.0f),
                      clampf(f.eqMid, -24.0f, 24.0f),
                      clampf(f.eqHigh, -24.0f, 24.0f)};
        if (e[0] != lastEq[0] || e[1] != lastEq[1] || e[2] != lastEq[2]) {
            const double freq[3] = {120.0, 1000.0, 7000.0};
            for (int i = 0; i < 3; i++) {
                lastEq[i] = e[i];
                peaking(eqL[i], freq[i], e[i], 0.9);
                peaking(eqR[i], freq[i], e[i], 0.9);
            }
        }
        for (int i = 0; i < 3; i++) {
            L = sane(eqL[i].process(L));
            R = sane(eqR[i].process(R));
        }
    }

    // ---- de-esser (v3): dynamic high-frequency gain reduction ----------------
    // Linkwitz-Riley-style crossover at deessFreq (two cascaded Butterworth
    // biquads per band, so LP+HP sums flat). When the HF envelope exceeds
    // deessThresh (dB) only the HF band is pulled down toward the threshold
    // (max ~-22 dB); the LF band is untouched. Filters run even when
    // bypassed so toggling on has no state transient.
    {
        float freq = clampf(f.deessFreq, 1000.0f, 12000.0f);
        if (fabsf(freq - lastDeessFreq) > 1.0f) {
            lastDeessFreq = freq;
            for (int i = 0; i < 2; i++) {
                highpass(deessHpL[i], freq, 0.707);
                highpass(deessHpR[i], freq, 0.707);
                lowpass(deessLpL[i], freq, 0.707);
                lowpass(deessLpR[i], freq, 0.707);
            }
        }
        float hfL = sane(deessHpL[1].process(deessHpL[0].process(L)));
        float hfR = sane(deessHpR[1].process(deessHpR[0].process(R)));
        float lfL = sane(deessLpL[1].process(deessLpL[0].process(L)));
        float lfR = sane(deessLpR[1].process(deessLpR[0].process(R)));
        if (f.deessOn > 0.5f) {
            float peak = std::max(fabsf(hfL), fabsf(hfR));
            float a = peak > deessEnv ? 0.045f : 0.0008f;  // ~0.5 ms / ~28 ms
            deessEnv += (peak - deessEnv) * a;
            float thresh = powf(10.0f, clampf(f.deessThresh, -60.0f, 0.0f) / 20.0f);
            float target = 1.0f;
            if (deessEnv > thresh && deessEnv > 1e-9f)
                target = std::max(0.08f, thresh / deessEnv);
            float coeff = target < deessGain ? 0.03f : 0.001f;
            deessGain += (target - deessGain) * coeff;
            L = lfL + hfL * deessGain;
            R = lfR + hfR * deessGain;
        } else {
            deessEnv = 0.0f;
            deessGain = 1.0f;
        }
    }

    // ---- compressor (feedforward, gain-smoothed, with makeup) -----------------
    if (f.compOn > 0.5f) {
        float threshDb = clampf(f.compThresh, -60.0f, 0.0f);
        float ratio = clampf(f.compRatio, 1.0f, 20.0f);
        float peak = std::max(fabsf(L), fabsf(R));
        float target = 1.0f;
        if (peak > 1e-6f) {
            float inDb = 20.0f * log10f(peak);
            if (inDb > threshDb) {
                float outDb = threshDb + (inDb - threshDb) / ratio;
                target = powf(10.0f, (outDb - inDb) / 20.0f);
            }
        }
        // compEnv holds the smoothed gain: ~0.5 ms attack, ~150 ms release
        float coeff = target < compEnv ? 0.05f : 0.00015f;
        compEnv += (target - compEnv) * coeff;
        float makeupDb = std::min(6.0f, (-threshDb) * (1.0f - 1.0f / ratio) * 0.15f);
        float g = compEnv * powf(10.0f, makeupDb / 20.0f);
        L *= g; R *= g;
    } else {
        compEnv = 1.0f;
    }

    // ---- limiter (soft knee into a hard ceiling) -------------------------------
    if (f.limiterOn > 0.5f) {
        float ceil_ = clampf(f.limiterCeil, 0.01f, 1.0f);
        float knee = 0.8f * ceil_;
        auto limit = [&](float x) {
            float a = fabsf(x);
            if (a <= knee) return x;
            float y = knee + (ceil_ - knee) * tanhf((a - knee) / (ceil_ - knee));
            return x < 0 ? -std::min(y, ceil_) : std::min(y, ceil_);
        };
        L = limit(L);
        R = limit(R);
    }

    // final safety: finite and within [-1, 1]
    L = clampf(sane(L), -1.0f, 1.0f);
    R = clampf(sane(R), -1.0f, 1.0f);
}
} // namespace aurv
