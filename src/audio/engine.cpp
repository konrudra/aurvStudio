// AURVSTUDIO v3 audio engine: sequencer, voices, sampler, audio clips, recording
// (original implementations; drums/melodic voices evolved from the v1 engine)
// v3: 808 / electric piano / multi-sampler / percussion voices, arpeggiator,
// per-step CC (1=cutoff scale, 7=volume, 10=pan), frozen tracks muted here
// (bounce/stem rendering of a frozen track is handled in io/UI).
//
// Conventions worth knowing:
//  * 16 steps per bar, a pattern is 64 steps (4 bars). In song mode the
//    playlist picks a pattern per channel per bar; notes/drum steps fire when
//    their pattern matches the channel's pattern for that bar and their start
//    equals (global step % 64).
//  * Pattern mode has no dedicated field for the selected pattern, so by
//    convention the UI stores it in playlist[9][BARS-1] (sampler, last bar),
//    clamped to 0..3, with -1 meaning pattern 0. patternAt() implements this.
//  * AudioClip audio lives in proj->takes[channel-10][clip.take].audio and
//    plays in song mode at its bar (mute/solo still apply). Comp takes play
//    when the audio lane's playlist cell for the bar is on (>= 0): the take
//    segment for that bar is aligned to the bar start. Clip positions are
//    derived from songSample minus an estimated bar-start sample (summed from
//    the tempo map), so live tempo changes can shift clip alignment slightly.
//  * Automation is sampled once per render block at the current bar and
//    applied to a temporary copy of the affected FxParams fields (restored
//    after the block). Master volume automation scales the dry+send mix
//    before the FX chain so the limiter ceiling still holds.
#include "engine.h"
#include <cmath>
#include <cstring>
#include <chrono>
#include <algorithm>

namespace aurv {
namespace {
constexpr int K_METRO = 99;  // internal metronome voice kind

float clampf(float x, float lo, float hi) { return std::max(lo, std::min(hi, x)); }

// Estimated sample position of a bar start, summed over the tempo map
// (4 quarter-note beats per bar; 16 steps per bar is fixed by the model).
double barStartEst(const Project* p, int bar) {
    if (!p || bar <= 0) return 0;
    double s = 0;
    for (int b = 0; b < bar; b++) {
        int bpm = std::max(20, std::min(400, p->bpmAtBar(b)));
        s += SR * 240.0 / bpm;
    }
    return s;
}

Voice* allocVoice(Engine& e) {
    for (auto& v : e.voices) if (!v.active) return &v;
    Voice* oldest = &e.voices[0];
    for (auto& v : e.voices) if (v.age > oldest->age) oldest = &v;
    return oldest;
}

float osc(const Voice& v, double ph) {
    double p = ph - floor(ph);
    switch (v.wave) {
        case 1: return (float)(2 * p - 1);                    // saw
        case 2: return p < 0.5 ? 0.7f : -0.7f;                // square
        case 3: return (float)(p < 0.5 ? 4 * p - 1 : 3 - 4 * p); // triangle
        default: return (float)sin(2 * PI * p);               // sine
    }
}

// One sample of a voice; mono kinds write the same value to both sides,
// the sampler writes true stereo. Output includes velocity and channel vol.
void voiceSample(Engine& e, Voice& v, float& outL, float& outR) {
    outL = outR = 0;
    if (!v.active) return;
    double t = v.age / (double)SR;
    bool gateDone = v.released || v.age > v.gate;
    float env = 1.0f, out = 0.0f;
    bool stereo = false;

    switch (v.kind) {
    case K_KICK: {
        double f = 150 * exp(-t * 28) + 42;
        v.phase += f / SR;
        env = (float)exp(-t * 9);
        out = (float)sin(2 * PI * v.phase) * env * 1.2f;
        break; }
    case K_SNARE:
        env = (float)exp(-t * 22);
        v.phase += 190.0 / SR;
        out = (v.rnd() * 0.75f + (float)sin(2 * PI * v.phase) * 0.35f) * env;
        break;
    case K_HAT: {
        env = (float)exp(-t * 55);
        float n = v.rnd();
        out = (n - v.hpPrev) * env * 0.6f;   // crude highpass, per-voice state
        v.hpPrev = n;
        break; }
    case K_CLAP: {
        float burst = 0;
        for (int i = 0; i < 3; i++) {
            double bt = t - i * 0.012;
            if (bt >= 0) burst += (float)exp(-bt * 90);
        }
        env = burst * 0.5f + (float)exp(-t * 18) * 0.6f;
        out = v.rnd() * env * 0.7f;
        break; }
    case K_METRO:
        v.phase += v.freq / SR;
        env = (float)exp(-t * 45);
        out = (float)sin(2 * PI * v.phase) * env * 0.9f;
        break;
    case K_PIANO: {
        // Harmonic decay: higher partials are quieter (velocity-dependent
        // brightness) and die faster; lower notes ring longer.
        v.phase += v.freq / SR;
        double rate = clampf((float)(3.2 * pow(261.6 / std::max(20.0, v.freq), 0.3)),
                             0.8f, 6.0f) * (1.25 - 0.45 * v.vel);
        double atk = t < 0.002 ? t / 0.002 : 1.0;
        env = (float)(atk * (0.85 * exp(-t * rate) + 0.15 * exp(-t * rate * 0.25)));
        if (gateDone)
            env *= (float)exp(-std::max(0L, v.age - v.gate) / (double)SR * 8.0);
        double bright = 0.3 + 0.7 * v.vel;
        double sum = 0;
        const double amps[4] = {1.0, 0.5 * bright, 0.25 * bright * bright,
                                0.12 * bright * bright * bright};
        for (int k = 1; k <= 4; k++)
            sum += amps[k - 1] * exp(-t * rate * k * 0.7) * sin(2 * PI * k * v.phase);
        out = (float)(sum * 0.55) * env;
        break; }
    case K_SAMPLER:
    case K_MULTI: {
        // Multi-sampler plays the same loaded sample as the sampler, polyphonic
        // like it, with a simple velocity layer: soft hits are darker (one-pole
        // lowpass) and quieter, hard hits bright and full level.
        stereo = true;
        const AudioData& d = e.proj->sampler;
        long frames = (long)(d.lr.size() / 2);
        if (frames < 2 || v.samplePos >= frames - 1) { v.active = false; return; }
        double rate = pow(2.0, (v.pitch - e.proj->samplerRoot) / 12.0) *
                      (d.sr > 0 ? (double)d.sr / SR : 1.0);
        long i0 = (long)v.samplePos;
        double frac = v.samplePos - i0;
        float l0 = d.lr[i0 * 2], r0 = d.lr[i0 * 2 + 1];
        float l1 = d.lr[(i0 + 1) * 2], r1 = d.lr[(i0 + 1) * 2 + 1];
        env = t < 0.003 ? (float)(t / 0.003) : 1.0f;
        if (gateDone)
            env *= (float)exp(-std::max(0L, v.age - v.gate) / (double)SR * 12.0);
        float sL = (float)(l0 + (l1 - l0) * frac);
        float sR = (float)(r0 + (r1 - r0) * frac);
        if (v.kind == K_MULTI) {
            float a = 0.12f + 0.88f * v.vel * v.vel;   // velocity layer brightness
            v.lpL += a * (sL - v.lpL);
            v.lpR += a * (sR - v.lpR);
            sL = v.lpL; sR = v.lpR;
            env *= 0.55f + 0.45f * v.vel;              // layer gain on top of vel
        }
        outL = sL * env * 0.9f;
        outR = sR * env * 0.9f;
        v.samplePos += rate;   // loop off: voice ends at sample end
        break; }
    case K_808: {
        // Pitched sine sub: fast pitch drop into the note, long decay,
        // a little saturation so it reads on small speakers.
        double f = v.freq * (1.0 + 2.5 * exp(-t * 30.0));
        v.phase += f / SR;
        double atk = t < 0.002 ? t / 0.002 : 1.0;
        env = (float)(atk * (0.85 * exp(-t * 2.2) + 0.15 * exp(-t * 0.8)));
        if (gateDone)
            env *= (float)exp(-std::max(0L, v.age - v.gate) / (double)SR * 6.0);
        double s = sin(2 * PI * v.phase) +
                   0.18 * sin(4 * PI * v.phase) * exp(-t * 25.0);  // click harmonic
        out = v.filt.process((float)tanh(1.35 * s) * 0.85f) * env * 1.15f;
        if (!std::isfinite(out)) out = 0;
        break; }
    case K_EPIANO: {
        // Electric piano: sine fundamental + harmonics, fast-decaying tine
        // partial, gentle tremolo, long bell-like tail.
        v.phase += v.freq / SR;
        double atk = t < 0.003 ? t / 0.003 : 1.0;
        env = (float)(atk * (0.7 * exp(-t * 1.9) + 0.3 * exp(-t * 0.65)));
        if (gateDone)
            env *= (float)exp(-std::max(0L, v.age - v.gate) / (double)SR * 8.0);
        double trem = 0.86 + 0.14 * sin(2 * PI * 4.5 * t);
        double bright = 0.35 + 0.65 * v.vel;
        double s = sin(2 * PI * v.phase) +
                   0.38 * bright * sin(4 * PI * v.phase) * exp(-t * 3.0) +
                   0.14 * bright * sin(6 * PI * v.phase) * exp(-t * 5.0) +
                   0.22 * bright * sin(2 * PI * 3.98 * v.phase) * exp(-t * 16.0);
        out = v.filt.process((float)(s * 0.55 * trem)) * env;
        if (!std::isfinite(out)) out = 0;
        break; }
    case K_PERC: {
        // Synthesized percussion hit; step velocity picks the character:
        // loud = bright, longer tambourine/shaker; soft = short dark tick.
        float bright = v.vel;
        double rate = 95.0 - 55.0 * bright;             // decay: loud rings longer
        env = (float)exp(-t * rate);
        float n = v.rnd();
        float hp = n - v.hpPrev;                        // crude highpass
        v.hpPrev = n;
        float a = 0.25f + 0.75f * bright;               // one-pole brightness
        v.lpL += a * (hp - v.lpL);
        v.phase += (5600.0 + 3200.0 * bright) / SR;     // metallic partials
        double metal = (sin(2 * PI * v.phase) +
                        0.6 * sin(2 * PI * 1.34 * v.phase)) * exp(-t * 70.0);
        out = (v.lpL * 0.75f + (float)metal * 0.16f * bright) * env *
              (0.45f + 0.65f * bright);
        break; }
    default: {  // bass / lead / pad / pluck: oscillator + ADSR + channel filter
        double det = v.kind == K_PAD ? 0.004 : 0.0;
        v.phase += v.freq / SR;
        v.phase2 += v.freq * (1 + det) / SR;
        float raw = osc(v, v.phase) + (v.kind == K_PAD ? osc(v, v.phase2) * 0.7f : 0.0f);
        double atk = v.kind == K_PAD ? 0.25 : 0.004;
        double dec = v.kind == K_PLUCK ? 0.28 : 0.12;
        double sus = v.kind == K_PLUCK ? 0.15 : (v.kind == K_PAD ? 0.8 : 0.65);
        if (t < atk) env = (float)(t / atk);
        else if (t < atk + dec) env = (float)(1 - (1 - sus) * (t - atk) / dec);
        else env = (float)sus;
        if (gateDone)
            env *= (float)exp(-std::max(0L, v.age - v.gate) / (double)SR *
                              (v.kind == K_PAD ? 6.0 : 14.0));
        float amp = v.kind == K_BASS ? 0.95f : 0.6f;
        out = v.filt.process(raw) * env * amp;
        if (!std::isfinite(out)) out = 0;
        break; }
    }

    v.age++;
    if (v.kind < 4 || v.kind == K_PERC) {   // drums + percussion: one-shot
        if (v.age > SR / 2 || (env < 0.001f && v.age > SR / 20)) v.active = false;
    } else if (v.kind == K_METRO) {
        if (v.age > SR / 8) v.active = false;
    } else if (v.kind == K_SAMPLER || v.kind == K_MULTI) {
        if (gateDone && env < 0.001f && v.age > SR / 20) v.active = false;
    } else {
        if (v.age > v.gate + 2L * SR ||
            (gateDone && env < 0.001f && v.age > SR / 20)) v.active = false;
    }

    if (!stereo) outL = outR = out;
    outL *= v.vel * v.vol;
    outR *= v.vel * v.vol;
}

struct Mix {
    float dryL = 0, dryR = 0;
    float busL[2] = {0, 0}, busR[2] = {0, 0};
    float revL = 0, revR = 0, delL = 0, delR = 0;
};

// Pan + route one stereo source. channel < 0 = direct to master (metronome).
void addToMix(Engine& e, int channel, float pan, float sL, float sR, Mix& m) {
    float gl = cosf((pan + 1) * 0.785398f);
    float gr = sinf((pan + 1) * 0.785398f);
    float L = sL * gl, R = sR * gr;
    if (channel < 0 || channel >= NCH) { m.dryL += L; m.dryR += R; return; }
    float a = std::max(fabsf(sL), fabsf(sR));
    if (a > e.chanPeak[channel]) e.chanPeak[channel] = a;
    const Channel& c = e.proj->ch[channel];
    if (c.bus == 1 || c.bus == 2) {
        m.busL[c.bus - 1] += L; m.busR[c.bus - 1] += R;
    } else {
        m.dryL += L; m.dryR += R;
    }
    m.revL += L * c.sendRev;   m.revR += R * c.sendRev;
    m.delL += L * c.sendDelay; m.delR += R * c.sendDelay;
}

// Linear-interpolated stereo read from AudioData at a fractional frame.
bool readAudio(const AudioData& d, double posFrames, float& L, float& R) {
    long frames = (long)(d.lr.size() / 2);
    if (frames < 1 || posFrames < 0 || posFrames >= frames) return false;
    long i0 = (long)posFrames;
    long i1 = std::min(frames - 1, i0 + 1);
    double frac = posFrames - i0;
    L = (float)(d.lr[i0 * 2] + (d.lr[i1 * 2] - d.lr[i0 * 2]) * frac);
    R = (float)(d.lr[i0 * 2 + 1] + (d.lr[i1 * 2 + 1] - d.lr[i0 * 2 + 1]) * frac);
    return true;
}

void fireStep(Engine& e, long step) {
    Project* p = e.proj;
    int patStep = (int)(((step % STEPS) + STEPS) % STEPS);
    int bar = e.songMode ? (int)(((step / 16) % BARS + BARS) % BARS)
                         : (int)(((step / 16) % 4 + 4) % 4);

    if (p->metronome && patStep % 4 == 0) {
        bool accent = patStep % 16 == 0;    // bar accent
        Voice* v = allocVoice(e);
        *v = Voice();
        v->active = true; v->kind = K_METRO; v->channel = -1;
        v->freq = accent ? 2000.0 : 1200.0;
        v->vel = accent ? 1.0f : 0.6f;
        v->vol = 0.5f; v->pan = 0;
        v->gate = SR / 8;
    }

    // ---- v3 CC events at this step (before anything triggers) -------------
    for (const CcEvent& ev : p->cc) {
        if (ev.start != patStep) continue;
        if (ev.channel < 0 || ev.channel >= NCH) continue;
        if (ev.pattern >= 0 && ev.pattern != e.patternAt(ev.channel, bar)) continue;
        int val = std::max(0, std::min(127, ev.value));
        if (ev.cc == 1)        // mod wheel -> filter cutoff scale (64 = unity)
            e.ccCutScale[ev.channel] = powf(2.0f, (val - 64) / 48.0f);
        else if (ev.cc == 7)   // volume
            e.ccVolScale[ev.channel] = val / 127.0f;
        else if (ev.cc == 10)  // pan, absolute -1..1
            e.ccPanVal[ev.channel] = val / 63.5f - 1.0f;
        // other CC numbers are stored in the project but not rendered
    }

    for (int c = 0; c < NCH; c++) {         // drum + percussion steps
        if (!isDrum(c) || !e.audible(c)) continue;
        int pat = e.patternAt(c, bar);
        if (pat < 0 || pat >= NPAT) continue;
        if (p->ch[c].steps[pat][patStep])
            e.trigger(c, 60, p->ch[c].stepVel[pat][patStep], 2);
    }

    bool arpOn = p->arpOn != 0;
    if (!arpOn) {
        for (const Note& n : p->notes) {    // melodic + sampler notes
            if (n.start != patStep) continue;
            if (n.channel < 0 || n.channel >= NCH || isAudio(n.channel)) continue;
            if (!e.audible(n.channel)) continue;
            if (n.pattern != e.patternAt(n.channel, bar)) continue;
            e.trigger(n.channel, n.pitch, n.vel, std::max(1, n.len));
        }
        return;
    }

    // Notes written on drum channels still fire as written under the arp.
    for (const Note& n : p->notes) {
        if (n.start != patStep || !isDrum(n.channel)) continue;
        if (!e.audible(n.channel)) continue;
        if (n.pattern != e.patternAt(n.channel, bar)) continue;
        e.trigger(n.channel, n.pitch, n.vel, std::max(1, n.len));
    }

    // ---- v3 arpeggiator -----------------------------------------------------
    // Melodic notes are not triggered as written; instead, every arpRate
    // steps each melodic channel retriggers one pitch from the chord active
    // at this step, cycling up / down / up-down / seeded-random through the
    // chord (expanded over arpOct octaves). Fixed-size stack arrays only:
    // no allocation in the render path.
    int rate = std::max(1, std::min(16, p->arpRate));
    if (patStep % rate != 0) return;
    int oct = std::max(1, std::min(4, p->arpOct));
    int cycle = patStep / rate;
    for (int c = 0; c < NCH; c++) {
        if (!isMelodic(c) || !e.audible(c)) continue;
        int pat = e.patternAt(c, bar);
        if (pat < 0 || pat >= NPAT) continue;
        int pitches[64]; int vels[64]; int count = 0;
        for (const Note& n : p->notes) {
            if (n.channel != c || n.pattern != pat) continue;
            if (patStep < n.start || patStep >= n.start + std::max(1, n.len)) continue;
            bool dup = false;
            for (int i = 0; i < count; i++) if (pitches[i] == n.pitch) dup = true;
            if (!dup && count < 64) { pitches[count] = n.pitch; vels[count] = n.vel; count++; }
        }
        if (count == 0) continue;
        // sort ascending (insertion sort; count is chord-sized)
        for (int i = 1; i < count; i++) {
            int pp = pitches[i], vv = vels[i], j = i - 1;
            while (j >= 0 && pitches[j] > pp) { pitches[j + 1] = pitches[j]; vels[j + 1] = vels[j]; j--; }
            pitches[j + 1] = pp; vels[j + 1] = vv;
        }
        int total = count * oct;
        int idx;
        switch (p->arpMode & 3) {
            case 1: idx = (total - 1) - (cycle % total); break;              // down
            case 2: {                                                        // up-down
                if (total <= 1) { idx = 0; break; }
                int period = 2 * total - 2, m = cycle % period;
                idx = m < total ? m : period - m;
                break; }
            case 3: {                                                        // seeded random
                uint32_t h = 2166136261u ^ (uint32_t)(cycle * 16777619) ^
                             (uint32_t)(c * 2654435761u) ^ (uint32_t)(pat * 97);
                h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
                idx = (int)(h % (uint32_t)total);
                break; }
            default: idx = cycle % total; break;                             // up
        }
        int pitch = pitches[idx % count] + 12 * (idx / count);
        pitch = std::max(0, std::min(127, pitch));
        e.trigger(c, pitch, vels[idx % count], rate);
    }
}
} // namespace

double Engine::samplesPerStep() const {
    int bpm = proj ? (songMode ? proj->bpmAtBar(currentBar()) : proj->bpmAtBar(0))
                   : 128;
    bpm = std::max(20, std::min(400, bpm));
    return SR * 60.0 / bpm / 4.0;
}

int Engine::currentBar() const {
    if (stepPos < 0) return 0;
    long bar = (long)floor(stepPos) / 16;
    return (int)(songMode ? bar % BARS : bar % 4);
}

int Engine::patternAt(int channel, int bar) const {
    if (!proj) return -1;
    channel = std::max(0, std::min(NCH - 1, channel));
    if (!songMode) {
        // Pattern-mode convention: chosen pattern in playlist[9][BARS-1].
        int pat = proj->playlist[9][BARS - 1];
        return pat < 0 ? 0 : std::min(pat, NPAT - 1);
    }
    bar = ((bar % BARS) + BARS) % BARS;
    return proj->playlist[channel][bar];
}

bool Engine::audible(int c) const {
    if (!proj || c < 0 || c >= NCH) return false;
    if (proj->frozen[c]) return false;   // v3: frozen = muted in engine render
    bool anySolo = false;
    for (auto& k : proj->ch) if (k.solo) anySolo = true;
    return !proj->ch[c].mute && (!anySolo || proj->ch[c].solo);
}

void Engine::resetCc() {
    for (int c = 0; c < NCH; c++) {
        ccCutScale[c] = 1.0f;
        ccVolScale[c] = 1.0f;
        ccPanVal[c] = -2.0f;   // unset: use channel pan
    }
}

void Engine::trigger(int channel, int pitch, int vel, int gateSteps) {
    if (!proj || channel < 0 || channel >= NCH || isAudio(channel)) return;
    if (proj->frozen[channel]) return;   // v3: frozen tracks skip live synth
    Channel& c = proj->ch[channel];
    Voice* v = allocVoice(*this);
    *v = Voice();
    v->active = true;
    v->kind = c.kind; v->channel = channel; v->wave = c.wave; v->pitch = pitch;
    v->freq = 440.0 * pow(2.0, (pitch - 69) / 12.0);
    v->vel = clampf(vel / 127.0f, 0.0f, 1.0f);
    // v3 CC state: cc10 overrides pan, cc7 scales volume, cc1 scales cutoff
    v->pan = ccPanVal[channel] > -1.5f ? clampf(ccPanVal[channel], -1.0f, 1.0f)
                                       : clampf(c.pan, -1.0f, 1.0f);
    v->vol = c.vol * ccVolScale[channel];
    v->cutoff = clampf(c.cutoff * ccCutScale[channel], 40.0f, 18000.0f);
    v->gate = (long)(std::max(1, gateSteps) * samplesPerStep());
    v->noise = 12345u + (uint32_t)channel * 999u + (uint32_t)(pitch & 0x7f) * 77u +
               triggerSeq++ * 2654435761u;
    lowpass(v->filt, v->cutoff, 0.9);
}

void Engine::liveNoteOff(int channel, int pitch) {
    for (auto& v : voices) {
        if (v.active && v.channel == channel && v.pitch == pitch) {
            v.released = true;
            if (v.gate > v.age) v.gate = v.age;  // release starts now
        }
    }
}

void Engine::stop() {
    playing = false;
    stepPos = 0; nextStep = 0; songSample = 0;
    resetCc(); triggerSeq = 0;
    for (auto& v : voices) v.active = false;
    fx.reset();
    peakL = peakR = 0;
    for (int c = 0; c < NCH; c++) chanPeak[c] = 0;
}

void Engine::seekBar(int bar) {
    if (songMode) {
        bar = std::max(0, std::min(BARS - 1, bar));
        songSample = barStartEst(proj, bar);
    } else {
        bar = std::max(0, std::min(3, bar));
        songSample = bar * 16 * samplesPerStep();
    }
    stepPos = bar * 16.0;
    nextStep = bar * 16L;
    // CC state restarts from defaults at the seek point (earlier CC events
    // are not replayed); noise seeds restart too, so seeks render repeatably.
    resetCc(); triggerSeq = 0;
    for (auto& v : voices) v.active = false;
}

void Engine::feedInput(const float* lr, int frames) {
    if (!recArmedCapture || !lr || frames <= 0) return;
    const size_t cap = (size_t)SR * 600 * 2;   // 10 minutes safety cap
    size_t want = std::min(cap > recBuf.size() ? cap - recBuf.size() : 0,
                           (size_t)frames * 2);
    recBuf.insert(recBuf.end(), lr, lr + want);
}

bool Engine::finishCaptureToTake(int audioLane) {
    recArmedCapture = false;
    recording = false;
    if (!proj || audioLane < 0 || audioLane > 1 || recBuf.empty()) return false;
    Take t;
    t.audio.lr = recBuf;
    t.audio.sr = SR;
    t.audio.name = "Take " + std::to_string(proj->takes[audioLane].size() + 1);
    t.startBar = std::max(0, std::min(BARS - 1, recStartBar));
    proj->takes[audioLane].push_back(std::move(t));
    int idx = (int)proj->takes[audioLane].size() - 1;
    // Comp the new take into every bar it covers and switch the lane on there.
    int bpm = std::max(20, std::min(400, proj->bpmAtBar(t.startBar)));
    double secPerBar = 240.0 / bpm;
    double durSec = (recBuf.size() / 2) / (double)SR;
    int nbars = std::max(1, (int)ceil(durSec / secPerBar - 1e-6));
    for (int b = t.startBar; b < std::min(BARS, t.startBar + nbars); b++) {
        proj->compTake[audioLane][b] = idx;
        proj->playlist[10 + audioLane][b] = 0;
    }
    recBuf.clear();
    return true;
}

void Engine::render(float* out, int frames) {
    if (!out || frames <= 0) return;
    if (!proj) { memset(out, 0, sizeof(float) * frames * 2); return; }
    auto t0 = std::chrono::steady_clock::now();
    Project* p = proj;
    fx.p = &p->fx;

    // Bar-start sample estimates for clip/comp alignment and loop wraps.
    double barStart[BARS + 1];
    for (int b = 0; b <= BARS; b++) barStart[b] = barStartEst(p, b);

    // ---- automation, sampled once per block --------------------------------
    float barFloat = (float)(stepPos / 16.0);
    float masterGain = p->autoValue(0, barFloat, p->masterVol);
    float savedRev = p->fx.reverbMix, savedDel = p->fx.delayMix;
    float savedCut = p->fx.filterCut, savedFilterOn = p->fx.filterOn;
    float savedDist = p->fx.distortion, savedWide = p->fx.widener;
    p->fx.reverbMix = p->autoValue(1, barFloat, savedRev);
    p->fx.delayMix = p->autoValue(2, barFloat, savedDel);
    p->fx.distortion = p->autoValue(4, barFloat, savedDist);
    p->fx.widener = p->autoValue(5, barFloat, savedWide);
    bool hasFilterAuto = false;
    for (auto& a : p->automation) if (a.target == 3) hasFilterAuto = true;
    if (hasFilterAuto) {
        // target 3 is normalized 0..1 -> 200..16000 Hz (log), filter engaged
        float normFallback = (float)(log(std::max(200.0f, savedCut) / 200.0) / log(80.0));
        float norm = clampf(p->autoValue(3, barFloat, normFallback), 0.0f, 1.0f);
        p->fx.filterCut = 200.0f * powf(80.0f, norm);
        p->fx.filterOn = 1.0f;
    }
    int bpmNow = std::max(20, std::min(400,
        songMode ? p->bpmAtBar(currentBar()) : p->bpmAtBar(0)));

    // Loop / wrap region in steps.
    double startStep = 0, endStep;
    if (songMode) {
        int ls = std::max(0, std::min(BARS, p->loopStart));
        int le = std::max(0, std::min(BARS, p->loopEnd));
        if (p->loopOn && le > ls) { startStep = ls * 16.0; endStep = le * 16.0; }
        else endStep = BARS * 16.0;
    } else {
        int ls = std::max(0, std::min(4, p->loopStart));
        int le = std::max(0, std::min(4, p->loopEnd));
        if (p->loopOn && le > ls) { startStep = ls * 16.0; endStep = le * 16.0; }
        else endStep = STEPS;
    }
    float swing = clampf(p->swing, 0.0f, 0.6f);

    for (int i = 0; i < frames; i++) {
        if (playing) {
            double prev = stepPos;
            double sps = samplesPerStep();      // tempo map, per current bar
            stepPos += 1.0 / sps;
            songSample += 1.0;
            if (prev < endStep && stepPos >= endStep) {
                double span = endStep - startStep;
                stepPos -= span;
                nextStep -= (long)span;
                if (songMode) {
                    int sb = (int)(startStep / 16), eb = (int)(endStep / 16);
                    songSample -= barStart[eb] - barStart[sb];
                } else {
                    songSample -= span * sps;
                }
            }
            // Fire due steps; odd 16ths are delayed by swing * one step.
            for (int guard = 0; guard < 1024; guard++) {
                double fireAt = (double)nextStep + ((nextStep & 1L) ? swing : 0.0);
                if (fireAt > stepPos) break;
                fireStep(*this, nextStep);
                nextStep++;
                totalStepsPlayed++;
            }
        }

        Mix m;
        for (auto& v : voices) {
            if (!v.active) continue;
            float sL, sR;
            voiceSample(*this, v, sL, sR);
            addToMix(*this, v.channel, v.pan, sL, sR, m);
        }

        if (playing && songMode) {
            int bar = currentBar();
            // Audio clips (audio from takes[lane][clip.take]).
            for (const AudioClip& clip : p->clips) {
                int lane = clip.channel - 10;
                if (lane < 0 || lane > 1 || !audible(clip.channel)) continue;
                if (clip.take < 0 || clip.take >= (int)p->takes[lane].size()) continue;
                const AudioData& d = p->takes[lane][clip.take].audio;
                int cb = std::max(0, std::min(BARS, clip.bar));
                double pos = songSample - (barStart[cb] + clip.offsetSec * SR);
                if (pos < 0) continue;
                if (clip.lenBars > 0) {
                    int cbpm = std::max(20, std::min(400, p->bpmAtBar(cb)));
                    if (pos >= clip.lenBars * SR * 240.0 / cbpm) continue;
                }
                float sL, sR;
                double posFrames = pos * (d.sr > 0 ? (double)d.sr / SR : 1.0);
                if (readAudio(d, posFrames, sL, sR)) {
                    float g = clip.gain * p->ch[clip.channel].vol;
                    addToMix(*this, clip.channel, p->ch[clip.channel].pan,
                             sL * g, sR * g, m);
                }
            }
            // Comp takes: lane on in playlist, segment aligned to bar start.
            for (int lane = 0; lane < 2; lane++) {
                int ch = 10 + lane;
                if (!audible(ch) || p->playlist[ch][bar] < 0) continue;
                int idx = p->compTake[lane][bar];
                if (idx < 0 || idx >= (int)p->takes[lane].size()) continue;
                const Take& take = p->takes[lane][idx];
                if (bar < take.startBar) continue;
                double spBar = barStart[bar + 1] - barStart[bar];
                double pos = (bar - take.startBar) * spBar +
                             (songSample - barStart[bar]);
                float sL, sR;
                double posFrames = pos * (take.audio.sr > 0
                                              ? (double)take.audio.sr / SR : 1.0);
                if (readAudio(take.audio, posFrames, sL, sR)) {
                    float g = p->ch[ch].vol;
                    addToMix(*this, ch, p->ch[ch].pan, sL * g, sR * g, m);
                }
            }
        }

        float L = m.dryL + m.busL[0] * p->busVol[0] + m.busL[1] * p->busVol[1];
        float R = m.dryR + m.busR[0] * p->busVol[0] + m.busR[1] * p->busVol[1];
        L *= masterGain; R *= masterGain;
        float revL = m.revL * masterGain, revR = m.revR * masterGain;
        float delL = m.delL * masterGain, delR = m.delR * masterGain;
        fx.process(L, R, revL, revR, delL, delR, bpmNow);
        if (!std::isfinite(L)) L = 0;
        if (!std::isfinite(R)) R = 0;
        out[i * 2] = L;
        out[i * 2 + 1] = R;
        if (fabsf(L) > peakL) peakL = fabsf(L);
        if (fabsf(R) > peakR) peakR = fabsf(R);
    }

    // Restore automated fields so the project/UI values are untouched.
    p->fx.reverbMix = savedRev; p->fx.delayMix = savedDel;
    p->fx.filterCut = savedCut; p->fx.filterOn = savedFilterOn;
    p->fx.distortion = savedDist; p->fx.widener = savedWide;

    float decay = powf(0.92f, frames / 512.0f);
    peakL *= decay; peakR *= decay;
    float chanDecay = powf(0.90f, frames / 512.0f);
    for (int c = 0; c < NCH; c++) chanPeak[c] *= chanDecay;

    auto t1 = std::chrono::steady_clock::now();
    double elapsedUs = std::chrono::duration<double, std::micro>(t1 - t0).count();
    double realtimeUs = frames * 1e6 / SR;
    int measured = (int)std::min(999.0, elapsedUs * 1000.0 / std::max(1.0, realtimeUs));
    cpuPermille = cpuPermille == 0 ? measured
                                   : (int)(cpuPermille * 0.8 + measured * 0.2);
}
} // namespace aurv
