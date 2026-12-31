// AURVSTUDIO v3 IO tests: project round-trip (v3+v2+v1), WAV/AIFF/FLAC,
// MIDI, stems, audio edit operations.
// Links against the real Engine in the full build; render assertions only check
// length/rate/file headers, not specific audio content.
#include "../src/io/io.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>
using namespace aurv;

static int g_fail = 0, g_pass = 0;
#define CHECK(cond, msg) do { if (cond) { g_pass++; } else { g_fail++; \
    printf("FAIL %s:%d %s\n", __FILE__, __LINE__, msg); } } while (0)
static bool near(float a, float b, float eps = 1e-5f) { return fabsf(a - b) <= eps; }
static double rms(const std::vector<float>& v) {
    if (v.empty()) return 0; double s = 0; for (float x : v) s += (double)x * x;
    return sqrt(s / v.size());
}
static long fileSize(const char* p) {
    std::ifstream f(p, std::ios::binary | std::ios::ate);
    return f ? (long)f.tellg() : -1;
}
static std::string fileHead(const char* p, size_t n) {
    std::ifstream f(p, std::ios::binary); std::string s(n, 0);
    f.read(&s[0], n); s.resize((size_t)f.gcount()); return s;
}

static void testProjectRoundTrip() {
    Project p; p.clearAll();
    p.bpm = 97; p.timeSigNum = 3; p.timeSigDen = 8; p.swing = 0.25f; p.scaleRoot = 2; p.scaleMode = 3;
    p.title = "My Song Title 42"; p.masterVol = 0.66f; p.busVol[0] = 0.71f; p.busVol[1] = 0.72f;
    p.metronome = true; p.loopStart = 2; p.loopEnd = 10; p.loopOn = true; p.samplerRoot = 55;
    FxParams& f = p.fx;
    f.eqLow = 1.5f; f.eqMid = -2.5f; f.eqHigh = 3.5f;
    f.compThresh = -24; f.compRatio = 4.5f; f.compOn = 0;
    f.limiterCeil = 0.9f; f.limiterOn = 0;
    f.reverbMix = 0.33f; f.reverbSize = 0.44f;
    f.delayMix = 0.22f; f.delayBeats = 0.5f; f.delayFb = 0.61f;
    f.chorusMix = 0.12f; f.chorusRate = 0.7f; f.chorusDepth = 0.6f;
    f.flangerMix = 0.13f; f.flangerRate = 0.3f; f.flangerFb = 0.45f;
    f.phaserMix = 0.14f; f.phaserRate = 0.9f;
    f.distortion = 0.21f; f.saturation = 0.31f; f.widener = 0.41f;
    f.gateThresh = -45; f.gateOn = 1;
    f.filterCut = 6500; f.filterRes = 1.4f; f.filterOn = 1;
    f.pitchSemis = 2; f.pitchMix = 0.5f;
    f.deessFreq = 7200; f.deessThresh = -30; f.deessOn = 1;
    Channel& k = p.ch[5];
    snprintf(k.name, sizeof k.name, "My Lead X");
    k.kind = K_LEAD; k.wave = 2; k.vol = 0.61f; k.pan = -0.35f; k.cutoff = 4321;
    k.mute = true; k.solo = true; k.arm = true; k.sendRev = 0.77f; k.sendDelay = 0.66f; k.bus = 2;
    for (int pat = 0; pat < NPAT; pat++)
        for (int s = 0; s < STEPS; s++) {
            p.ch[0].steps[pat][s] = (s % (pat + 2) == 0);
            p.ch[0].stepVel[pat][s] = 40 + pat * 10 + (s % 50);
        }
    for (int c = 0; c < NCH; c++)
        for (int b = 0; b < BARS; b++) p.playlist[c][b] = (b % 5 == 4) ? -1 : (b + c) % NPAT;
    p.notes.push_back({5, 3, 17, 6, 72, 111});
    p.notes.push_back({4, 0, 0, 16, 36, 90});
    p.notes.push_back({9, 2, 63, 1, 60, 127});
    p.notes.push_back({12, 0, 0, 14, 33, 115});   // 808
    p.notes.push_back({13, 1, 4, 12, 60, 80});    // electric piano
    p.notes.push_back({14, 2, 8, 4, 67, 99});     // multi-sampler
    for (int s = 0; s < STEPS; s += 4) {          // percussion steps
        p.ch[15].steps[1][s] = true; p.ch[15].stepVel[1][s] = 70 + s;
    }
    p.markers.push_back({0, "Intro"});
    p.markers.push_back({8, "Drop 1"});
    p.cc.push_back({5, 0, 0, 1, 90});
    p.cc.push_back({12, -1, 16, 7, 100});
    p.cc.push_back({15, 2, 32, 10, 20});
    p.arpOn = 1; p.arpMode = 2; p.arpRate = 4; p.arpOct = 2;
    p.frozen[12] = true; p.frozen[3] = true;
    p.trackColor[5] = 0x336699; p.trackColor[15] = 7;
    p.automation.push_back({0, 0.0f, 0.8f});
    p.automation.push_back({3, 7.5f, 0.42f});
    p.automation.push_back({5, 31.0f, 0.9f});
    p.tempoMap.push_back({0, 97}); p.tempoMap.push_back({8, 140}); p.tempoMap.push_back({20, 80});
    p.clips.push_back({10, 4, 8, 1, 0.75f, 1.25f});
    p.clips.push_back({11, 0, 32, 0, 1.5f, 0.0f});
    for (int b = 0; b < BARS; b++) { p.compTake[0][b] = b % 3; p.compTake[1][b] = (b + 1) % 2; }
    p.sampler.name = "my sample.wav"; p.sampler.sr = SR;
    for (int i = 0; i < 441; i++) {
        float s = 0.5f * sinf(2 * (float)PI * 440 * i / SR);
        p.sampler.lr.push_back(s); p.sampler.lr.push_back(-s);
    }
    for (int lane = 0; lane < 2; lane++)
        for (int t = 0; t < 2 - lane; t++) {
            Take tk; tk.startBar = lane * 8 + t * 4;
            tk.audio.name = "take " + std::to_string(lane) + "-" + std::to_string(t) + ".wav";
            tk.audio.sr = SR;
            for (int i = 0; i < 220; i++) {
                float s = 0.3f * sinf(2 * (float)PI * (220 + 110 * t) * i / SR);
                tk.audio.lr.push_back(s); tk.audio.lr.push_back(s * 0.5f);
            }
            p.takes[lane].push_back(tk);
        }

    std::string ser = serializeProject(p);
    CHECK(ser.rfind("AURVSTUDIO3\n", 0) == 0, "v3 header");
    Project q;
    CHECK(deserializeProject(q, ser), "deserialize v3");
    CHECK(q.bpm == 97 && q.timeSigNum == 3 && q.timeSigDen == 8 && near(q.swing, 0.25f),
          "bpm/timesig num+den/swing");
    CHECK(q.scaleRoot == 2 && q.scaleMode == 3, "scale");
    CHECK(q.title == "My Song Title 42", "title with spaces");
    CHECK(near(q.masterVol, 0.66f) && near(q.busVol[0], 0.71f) && near(q.busVol[1], 0.72f), "master/bus");
    CHECK(q.metronome && q.loopStart == 2 && q.loopEnd == 10 && q.loopOn && q.samplerRoot == 55, "metro/loop/root");
    const FxParams& g = q.fx;
    CHECK(near(g.eqLow,1.5f)&&near(g.eqMid,-2.5f)&&near(g.eqHigh,3.5f)&&near(g.compThresh,-24)&&
          near(g.compRatio,4.5f)&&near(g.compOn,0)&&near(g.limiterCeil,0.9f)&&near(g.limiterOn,0)&&
          near(g.reverbMix,0.33f)&&near(g.reverbSize,0.44f)&&near(g.delayMix,0.22f)&&
          near(g.delayBeats,0.5f)&&near(g.delayFb,0.61f)&&near(g.chorusMix,0.12f)&&
          near(g.chorusRate,0.7f)&&near(g.chorusDepth,0.6f)&&near(g.flangerMix,0.13f)&&
          near(g.flangerRate,0.3f)&&near(g.flangerFb,0.45f)&&near(g.phaserMix,0.14f)&&
          near(g.phaserRate,0.9f)&&near(g.distortion,0.21f)&&near(g.saturation,0.31f)&&
          near(g.widener,0.41f)&&near(g.gateThresh,-45)&&near(g.gateOn,1)&&near(g.filterCut,6500)&&
          near(g.filterRes,1.4f)&&near(g.filterOn,1)&&near(g.pitchSemis,2)&&near(g.pitchMix,0.5f)&&
          near(g.deessFreq,7200)&&near(g.deessThresh,-30)&&near(g.deessOn,1), "all fx fields incl de-esser");
    const Channel& kk = q.ch[5];
    CHECK(std::string(kk.name) == "My Lead X" && kk.kind == K_LEAD && kk.wave == 2 &&
          near(kk.vol,0.61f) && near(kk.pan,-0.35f) && near(kk.cutoff,4321) &&
          kk.mute && kk.solo && kk.arm && near(kk.sendRev,0.77f) && near(kk.sendDelay,0.66f) && kk.bus == 2,
          "channel fields");
    bool stepsOk = true;
    for (int pat = 0; pat < NPAT; pat++)
        for (int s = 0; s < STEPS; s++)
            stepsOk &= q.ch[0].steps[pat][s] == (s % (pat + 2) == 0) &&
                       q.ch[0].stepVel[pat][s] == 40 + pat * 10 + (s % 50);
    CHECK(stepsOk, "steps+vels all patterns");
    bool playOk = true;
    for (int c = 0; c < NCH; c++)
        for (int b = 0; b < BARS; b++)
            playOk &= q.playlist[c][b] == ((b % 5 == 4) ? -1 : (b + c) % NPAT);
    CHECK(playOk, "playlist 16x32");
    CHECK(q.ch[12].kind == K_808 && q.ch[13].kind == K_EPIANO &&
          q.ch[14].kind == K_MULTI && q.ch[15].kind == K_PERC &&
          std::string(q.ch[13].name) == "Electric Piano", "v3 channels round trip");
    CHECK(q.ch[15].steps[1][8] && q.ch[15].stepVel[1][8] == 78 &&
          !q.ch[15].steps[1][9], "percussion steps/vels round trip");
    CHECK(q.markers.size() == 2 && q.markers[1].bar == 8 &&
          std::string(q.markers[1].name) == "Drop 1", "markers round trip (name with space)");
    CHECK(q.cc.size() == 3 && q.cc[0].channel == 5 && q.cc[0].cc == 1 &&
          q.cc[0].value == 90 && q.cc[1].pattern == -1 && q.cc[2].cc == 10,
          "cc events round trip");
    CHECK(q.arpOn == 1 && q.arpMode == 2 && q.arpRate == 4 && q.arpOct == 2,
          "arp settings round trip");
    CHECK(q.frozen[12] && q.frozen[3] && !q.frozen[5] &&
          q.trackColor[5] == 0x336699 && q.trackColor[15] == 7 &&
          q.trackColor[0] == -1, "frozen + track colors round trip");
    CHECK(q.notes.size() == 6 && q.notes[0].channel == 5 && q.notes[0].pattern == 3 &&
          q.notes[0].start == 17 && q.notes[0].len == 6 && q.notes[0].pitch == 72 && q.notes[0].vel == 111,
          "notes with pattern");
    CHECK(q.automation.size() == 3 && q.automation[1].target == 3 &&
          near(q.automation[1].bar, 7.5f) && near(q.automation[1].value, 0.42f), "automation");
    CHECK(q.tempoMap.size() == 3 && q.tempoMap[1].bar == 8 && q.tempoMap[1].bpm == 140, "tempo map");
    CHECK(q.clips.size() == 2 && q.clips[0].channel == 10 && q.clips[0].bar == 4 &&
          q.clips[0].lenBars == 8 && q.clips[0].take == 1 && near(q.clips[0].gain, 0.75f) &&
          near(q.clips[0].offsetSec, 1.25f), "clips");
    bool compOk = true;
    for (int b = 0; b < BARS; b++) compOk &= q.compTake[0][b] == b % 3 && q.compTake[1][b] == (b + 1) % 2;
    CHECK(compOk, "compTake");
    CHECK(q.sampler.name == "my sample.wav" && q.sampler.lr.size() == p.sampler.lr.size() &&
          fabs(q.sampler.lr[100] - p.sampler.lr[100]) < 1e-4, "sampler audio embedded");
    CHECK(q.takes[0].size() == 2 && q.takes[1].size() == 1 &&
          q.takes[0][1].startBar == 4 && q.takes[0][1].audio.name == "take 0-1.wav" &&
          q.takes[0][1].audio.lr.size() == 440 &&
          fabs(q.takes[0][1].audio.lr[50] - p.takes[0][1].audio.lr[50]) < 1e-4, "takes audio embedded");
    CHECK(saveProject(p, "/tmp/aurv_test_project.aurv"), "saveProject file");
    Project r;
    CHECK(loadProject(r, "/tmp/aurv_test_project.aurv") && r.bpm == 97 && r.notes.size() == 6, "loadProject file");
    // garbage must not crash and must not clobber
    Project junk; junk.bpm = 123;
    CHECK(!deserializeProject(junk, "hello world\nnot a project\n") && junk.bpm == 123, "garbage rejected");
    CHECK(!deserializeProject(junk, ""), "empty rejected");
    CHECK(deserializeProject(junk, "AURVWAVE2\nbpm notanumber\nchan 99 1 2 3\nnote x y z\n@@@\n"),
          "v2 garbage lines tolerated");
}

static void testV2Load() {
    // Hand-written AURVWAVE2 file: 12 channels, no v3 lines, timesig without
    // denominator, fx without de-esser. Appended channels/fields must default.
    std::string v2 = "AURVWAVE2\ntitle Old Song\nbpm 140\ntimesig 3\nswing 0.1\n"
                     "scale 9 1\nmaster 0.8 0.9 0.9\nmetronome 0\nloop 0 16 0\nsamplerroot 60\n"
                     "fx eqLow=1 reverbMix=0.3\n";
    const char* names[12] = {"Kick","Snare","Hat","Clap","Bass","Lead","Pad","Pluck",
                             "Piano","Sampler","Audio 1","Audio 2"};
    for (int c = 0; c < 12; c++) {
        char buf[512];
        snprintf(buf, sizeof buf, "chan %d %d 0 0.700000 0.000000 9000.000000 0 0 0 0.300000 0.200000 0 %s\n",
                 c, c, names[c]);
        v2 += buf;
        v2 += "steps " + std::to_string(c) + " 0 ";
        for (int s = 0; s < 64; s++) v2 += (c == 0 && s % 4 == 0) ? '1' : '0';
        v2 += "\nvels " + std::to_string(c) + " 0 ";
        for (int s = 0; s < 64; s++) { if (s) v2 += ','; v2 += "100"; }
        v2 += "\nplay " + std::to_string(c) + " ";
        for (int b = 0; b < 32; b++) { if (b) v2 += ','; v2 += (b < 16 ? "0" : "-1"); }
        v2 += "\n";
    }
    v2 += "note 5 0 0 4 69 100\nnote 4 0 0 16 45 105\nend\n";
    Project p;
    CHECK(deserializeProject(p, v2), "v2 header loads");
    CHECK(p.bpm == 140 && p.title == "Old Song" && p.timeSigNum == 3 &&
          p.timeSigDen == 4, "v2 fields, denominator defaults to 4");
    CHECK(std::string(p.ch[5].name) == "Lead" && near(p.ch[5].vol, 0.7f) &&
          p.ch[0].steps[0][4] && p.notes.size() == 2, "v2 channels/steps/notes map to first 12");
    CHECK(std::string(p.ch[12].name) == "808" && p.ch[12].kind == K_808 &&
          std::string(p.ch[15].name) == "Percussion" && p.ch[15].kind == K_PERC &&
          p.playlist[12][0] == -1 && p.playlist[15][0] == -1,
          "v2 load: appended channels get defaults");
    CHECK(p.markers.empty() && p.cc.empty() && p.arpOn == 0 && p.arpRate == 2 &&
          !p.frozen[0] && p.trackColor[0] == -1, "v2 load: v3 fields default");
    CHECK(near(p.fx.eqLow, 1) && near(p.fx.deessFreq, 6500) &&
          near(p.fx.deessThresh, -24) && near(p.fx.deessOn, 0),
          "v2 load: de-esser defaults");
    // Re-saving a v2 project upgrades it to the v3 header.
    CHECK(serializeProject(p).rfind("AURVSTUDIO3\n", 0) == 0, "v2 re-save writes v3 header");
}

static void testV1Load() {
    std::string v1 = "AURVWAVE1\nbpm 140\nmaster 0.700000 0.300000 0.200000 0.750000 1.000000 -1.000000 2.000000\n";
    const char* names[8] = {"Kick","Snare","Hat","Clap","Bass","Lead","Pad","Pluck"};
    for (int c = 0; c < 8; c++) {
        char buf[512];
        snprintf(buf, sizeof buf, "chan %d %d %d 0.500000 0.100000 5000.000000 %d 0 %s\n",
                 c, c, c % 4, c == 3 ? 1 : 0, names[c]);
        v1 += buf;
        v1 += "steps " + std::to_string(c) + " ";
        for (int s = 0; s < 64; s++) v1 += (c == 0 && s % 4 == 0) ? '1' : '0';
        v1 += "\nvels " + std::to_string(c) + " ";
        for (int s = 0; s < 64; s++) { if (s) v1 += ','; v1 += std::to_string(60 + s % 40); }
        v1 += "\n";
    }
    for (int c = 0; c < 8; c++) {
        v1 += "play " + std::to_string(c) + " ";
        for (int b = 0; b < 16; b++) v1 += (b < 8 || c == 0) ? '1' : '0';
        v1 += "\n";
    }
    v1 += "note 5 0 3 69 100\nnote 4 16 2 45 105\n";
    Project p;
    CHECK(deserializeProject(p, v1), "v1 loads");
    CHECK(p.bpm == 140 && near(p.masterVol, 0.7f) && near(p.fx.reverbMix, 0.3f) &&
          near(p.fx.eqHigh, 2.0f), "v1 master/fx mapping");
    CHECK(std::string(p.ch[5].name) == "Lead" && p.ch[3].mute && near(p.ch[0].vol, 0.5f), "v1 channels");
    CHECK(p.ch[0].steps[0][0] && p.ch[0].steps[0][4] && !p.ch[0].steps[0][1] &&
          p.ch[0].stepVel[0][5] == 65, "v1 steps/vels -> pattern 0");
    CHECK(p.playlist[0][15] == 0 && p.playlist[5][7] == 0 && p.playlist[5][8] == -1 &&
          p.playlist[5][31] == -1, "v1 playlist 16 bars -> v2");
    CHECK(p.notes.size() == 2 && p.notes[0].pattern == 0 && p.notes[0].pitch == 69, "v1 notes pattern 0");
    CHECK(std::string(p.ch[12].name) == "808" && std::string(p.ch[15].name) == "Percussion" &&
          p.markers.empty() && p.arpOn == 0 && p.timeSigDen == 4, "v1 load: v3 defaults");
}

static std::vector<float> makeSine(size_t frames) {
    std::vector<float> lr(frames * 2);
    for (size_t i = 0; i < frames; i++) {
        lr[i * 2] = 0.6f * sinf(2 * (float)PI * 440 * i / SR);
        lr[i * 2 + 1] = 0.3f * sinf(2 * (float)PI * 440 * i / SR);
    }
    return lr;
}
static void checkAudioRoundTrip(const char* path, const std::vector<float>& orig, const char* what) {
    AudioData a;
    IoResult r = importAudioFile(path, a);
    CHECK(r.ok, what);
    if (!r.ok) { printf("  import %s: %s\n", path, r.message.c_str()); return; }
    CHECK(a.sr == SR && !a.name.empty(), "import sr/name");
    CHECK(a.lr.size() == orig.size(), "import frame count");
    CHECK(fabs(rms(a.lr) - rms(orig)) < 0.01, "import RMS close");
}

static void testAudioFiles() {
    std::vector<float> sine = makeSine(10000); // crosses a 4096 FLAC block boundary
    CHECK(writeWavFile("/tmp/aurv_test_16.wav", sine, SR, 16, false).ok, "write wav16");
    CHECK(fileHead("/tmp/aurv_test_16.wav", 4) == "RIFF", "wav header");
    checkAudioRoundTrip("/tmp/aurv_test_16.wav", sine, "wav16 round trip");
    CHECK(writeWavFile("/tmp/aurv_test_24.wav", sine, SR, 24, false).ok, "write wav24");
    checkAudioRoundTrip("/tmp/aurv_test_24.wav", sine, "wav24 round trip");
    CHECK(writeWavFile("/tmp/aurv_test_32f.wav", sine, SR, 32, false).ok, "write wav32f");
    checkAudioRoundTrip("/tmp/aurv_test_32f.wav", sine, "wav32f round trip");
    CHECK(writeWavFile("/tmp/aurv_test_mono.wav", sine, SR, 16, true).ok, "write wav mono");
    { AudioData a; CHECK(importAudioFile("/tmp/aurv_test_mono.wav", a).ok &&
          a.lr.size() == sine.size() && near(a.lr[200], a.lr[201], 1e-4f), "wav mono duplicated"); }
    CHECK(writeAiffFile("/tmp/aurv_test_16.aiff", sine, SR, 16, false).ok, "write aiff16");
    CHECK(fileHead("/tmp/aurv_test_16.aiff", 4) == "FORM", "aiff header");
    checkAudioRoundTrip("/tmp/aurv_test_16.aiff", sine, "aiff16 round trip");
    CHECK(writeAiffFile("/tmp/aurv_test_24.aiff", sine, SR, 24, false).ok, "write aiff24");
    checkAudioRoundTrip("/tmp/aurv_test_24.aiff", sine, "aiff24 round trip");
    CHECK(writeFlacFile("/tmp/aurv_test_16.flac", sine, SR, 16, false).ok, "write flac16");
    CHECK(fileHead("/tmp/aurv_test_16.flac", 4) == "fLaC", "flac header");
    checkAudioRoundTrip("/tmp/aurv_test_16.flac", sine, "flac16 round trip");
    CHECK(writeFlacFile("/tmp/aurv_test_24.flac", sine, SR, 24, false).ok, "write flac24");
    checkAudioRoundTrip("/tmp/aurv_test_24.flac", sine, "flac24 round trip");
    CHECK(writeFlacFile("/tmp/aurv_test_mono.flac", sine, SR, 16, true).ok, "write flac mono");
    { AudioData a; CHECK(importAudioFile("/tmp/aurv_test_mono.flac", a).ok &&
          a.lr.size() == sine.size(), "flac mono round trip"); }
    CHECK(!writeFlacFile("/tmp/x.flac", sine, SR, 32, false).ok, "flac 32-bit rejected with message");
    { std::vector<float> tiny(10, 0.25f); // 5 frames: padded to FLAC's 16-sample minimum block
      CHECK(writeFlacFile("/tmp/aurv_test_tiny.flac", tiny, SR, 16, false).ok, "write tiny flac");
      AudioData a; CHECK(importAudioFile("/tmp/aurv_test_tiny.flac", a).ok &&
            a.lr.size() / 2 >= 5, "tiny flac round trip"); }
    CHECK(!writeAiffFile("/tmp/x.aiff", sine, SR, 32, false).ok, "aiff 32-bit rejected with message");
    // resampling import: 22050 Hz wav -> 44100
    std::vector<float> half = makeSine(5000);
    CHECK(writeWavFile("/tmp/aurv_test_22k.wav", half, 22050, 16, false).ok, "write 22k wav");
    { AudioData a; CHECK(importAudioFile("/tmp/aurv_test_22k.wav", a).ok &&
          a.sr == SR && a.lr.size() > 19000 && a.lr.size() < 21000, "import resamples to 44100"); }
}

static void testRenderAndExport() {
    Project p; p.clearAll(); p.bpm = 120;
    p.notes.push_back({5, 0, 0, 4, 69, 100});
    ExportOpts opt; opt.startBar = 0; opt.endBar = 2; opt.songMode = true;
    int outSr = 0;
    std::vector<float> lr = renderProject(p, opt, outSr);
    CHECK(outSr == SR, "render sr");
    // 2 bars at 120bpm 4/4 = 4s + 1s tail
    CHECK(lr.size() / 2 > (size_t)(4.9 * SR) && lr.size() / 2 < (size_t)(5.1 * SR), "render frames bars+tail");
    ExportOpts o2 = opt; o2.sampleRate = 22050;
    std::vector<float> lr2 = renderProject(p, o2, outSr);
    CHECK(outSr == 22050 && lr2.size() * 2 > lr.size() * 9 / 10 && lr2.size() * 2 < lr.size() * 11 / 10,
          "render resampled");
    ExportOpts o3 = opt; o3.songMode = false; o3.stemChannel = 5;
    std::vector<float> lr3 = renderProject(p, o3, outSr);
    CHECK(!lr3.empty(), "pattern-mode stem render non-empty");
    CHECK(exportAudio(p, "/tmp/aurv_export.wav", "wav", opt).ok && fileSize("/tmp/aurv_export.wav") > 44,
          "exportAudio wav");
    CHECK(exportAudio(p, "/tmp/aurv_export.flac", "flac", opt).ok &&
          fileHead("/tmp/aurv_export.flac", 4) == "fLaC", "exportAudio flac");
    CHECK(exportAudio(p, "/tmp/aurv_export.aiff", "aiff", opt).ok &&
          fileHead("/tmp/aurv_export.aiff", 4) == "FORM", "exportAudio aiff");
    CHECK(exportAudio(p, "/tmp/aurv_export.mid", "midi", opt).ok &&
          fileHead("/tmp/aurv_export.mid", 4) == "MThd", "exportAudio midi");
    IoResult mp3 = exportAudio(p, "/tmp/aurv_export.mp3", "mp3", opt);
    CHECK(!mp3.ok && mp3.message.find("MP3") != std::string::npos, "mp3 export explanation");
    IoResult ogg = exportAudio(p, "/tmp/aurv_export.ogg", "ogg", opt);
    CHECK(!ogg.ok && ogg.message.find("OGG") != std::string::npos, "ogg export explanation");
    // mp3/ogg import explanations
    { std::ofstream f("/tmp/aurv_fake.mp3", std::ios::binary); f << "ID3\x03\x00garbage"; }
    { std::ofstream f("/tmp/aurv_fake.ogg", std::ios::binary); f << "OggSgarbage"; }
    AudioData a;
    IoResult r1 = importAudioFile("/tmp/aurv_fake.mp3", a);
    CHECK(!r1.ok && r1.message.find("MP3") != std::string::npos &&
          r1.message.find("WAV") != std::string::npos, "mp3 import explanation");
    IoResult r2 = importAudioFile("/tmp/aurv_fake.ogg", a);
    CHECK(!r2.ok && r2.message.find("OGG") != std::string::npos, "ogg import explanation");
    IoResult r3 = importAudioFile("/tmp/does_not_exist_aurv.wav", a);
    CHECK(!r3.ok, "missing file import fails cleanly");
}

static void testMidi() {
    Project p; p.clearAll(); p.bpm = 100; p.title = "Midi Test";
    p.tempoMap.push_back({0, 100}); p.tempoMap.push_back({8, 140});
    for (int b = 0; b < 4; b++) { p.playlist[5][b] = 0; p.playlist[0][b] = 0; }
    p.notes.push_back({5, 0, 0, 4, 69, 101});
    p.notes.push_back({5, 0, 16, 4, 72, 102});
    p.notes.push_back({5, 0, 32, 8, 76, 103});
    p.notes.push_back({5, 0, 48, 2, 74, 104});
    for (int s = 0; s < STEPS; s += 4) { p.ch[0].steps[0][s] = true; p.ch[0].stepVel[0][s] = 115; }
    IoResult r = exportMidi(p, "/tmp/aurv_test.mid");
    CHECK(r.ok, "exportMidi");
    std::string head = fileHead("/tmp/aurv_test.mid", 14);
    CHECK(head.size() == 14 && head.compare(0, 4, "MThd") == 0 &&
          (uint8_t)head[9] == 1, "SMF format 1");
    Project q; q.clearAll();
    IoResult ri = importMidi(q, "/tmp/aurv_test.mid", 5, 0);
    CHECK(ri.ok, "importMidi melodic");
    int leadNotes = 0; bool velOk = false, lenOk = false;
    for (auto& n : q.notes) if (n.channel == 5) {
        leadNotes++;
        if (n.pitch == 69 && n.vel == 101 && n.start == 0) velOk = true;
        if (n.pitch == 76 && n.len == 8 && n.start == 32) lenOk = true;
    }
    CHECK(leadNotes == 4, "midi export+import note count (drums skipped, repeats collapsed)");
    CHECK(velOk && lenOk, "midi velocity/length preserved, quantized to 16ths");
    Project d; d.clearAll();
    IoResult rd = importMidi(d, "/tmp/aurv_test.mid", 0, 0);
    CHECK(rd.ok, "importMidi into drum channel");
    int drumNotes = 0; bool kickOk = false;
    for (auto& n : d.notes) if (n.channel == 0) { drumNotes++; if (n.pitch == 36) kickOk = true; }
    CHECK(drumNotes > 4 && kickOk, "drum notes on ch10 with GM kick 36");
}

static void testStems() {
    Project p; p.clearAll(); p.bpm = 120;
    p.notes.push_back({5, 0, 0, 4, 69, 100});
    p.ch[0].steps[0][0] = true;
    p.clips.push_back({10, 0, 4, 0, 1.0f, 0.0f});
    ExportOpts opt; opt.startBar = 0; opt.endBar = 2;
    IoResult r = exportStems(p, "/tmp/aurv_stems_test", opt);
    CHECK(r.ok, "exportStems ok");
    if (!r.ok) printf("  stems: %s\n", r.message.c_str());
    CHECK(fileSize("/tmp/aurv_stems_test/01_Kick.wav") > 44, "stem kick file");
    CHECK(fileSize("/tmp/aurv_stems_test/06_Lead.wav") > 44, "stem lead file");
    CHECK(fileSize("/tmp/aurv_stems_test/11_Audio_1.wav") > 44, "stem audio clip file (sanitized name)");
    CHECK(fileHead("/tmp/aurv_stems_test/06_Lead.wav", 4) == "RIFF", "stem wav header");
    // Frozen track: muted in normal render, but its stem (bounce) renders.
    Project f; f.clearAll(); f.bpm = 120;
    for (int b = 0; b < BARS; b++) f.playlist[12][b] = 0;
    f.notes.push_back({12, 0, 0, 14, 33, 115});
    f.frozen[12] = true;
    ExportOpts fo; fo.startBar = 0; fo.endBar = 2;
    int sr2 = 0;
    std::vector<float> mix = renderProject(f, fo, sr2);
    ExportOpts so = fo; so.stemChannel = 12;
    std::vector<float> stem = renderProject(f, so, sr2);
    printf("frozen mix rms=%.5f stem rms=%.4f\n", rms(mix), rms(stem));
    CHECK(rms(mix) < 0.001 && rms(stem) > 0.01,
          "frozen muted in mix, audible in stem/bounce render");
}

static AudioData makeAudio(const std::vector<float>& framesL, float scaleR = 0.5f) {
    AudioData a; a.sr = SR; a.name = "test";
    for (float s : framesL) { a.lr.push_back(s); a.lr.push_back(s * scaleR); }
    return a;
}
static float peakOf(const AudioData& a) {
    float p = 0; for (float s : a.lr) p = std::max(p, fabsf(s)); return p;
}
static int zeroCrossings(const AudioData& a) {
    int zc = 0;
    for (size_t i = 1; i < a.lr.size() / 2; i++)
        if ((a.lr[(i - 1) * 2] < 0) != (a.lr[i * 2] < 0)) zc++;
    return zc;
}

static void testAudioEdits() {
    // reverse: frame order flipped, L/R pairs stay together
    {
        AudioData a = makeAudio({0.1f, 0.2f, 0.3f, 0.4f});
        reverseAudio(a);
        CHECK(near(a.lr[0], 0.4f) && near(a.lr[1], 0.2f) && near(a.lr[6], 0.1f) &&
              a.lr.size() == 8, "reverseAudio flips frames");
        AudioData empty; reverseAudio(empty);
        CHECK(empty.lr.empty(), "reverseAudio empty no-op");
    }
    // normalize: peak lands on target dB
    {
        AudioData a = makeAudio({0.25f, -0.1f, 0.05f});
        normalizeAudio(a);   // -1 dB
        CHECK(near(peakOf(a), powf(10.0f, -1.0f / 20.0f), 1e-4f), "normalizeAudio to -1dB");
        normalizeAudio(a, -6.0f);
        CHECK(near(peakOf(a), powf(10.0f, -6.0f / 20.0f), 1e-4f), "normalizeAudio to -6dB");
        AudioData silence = makeAudio({0, 0, 0});
        normalizeAudio(silence);
        CHECK(peakOf(silence) == 0, "normalizeAudio silence unchanged");
    }
    // fades
    {
        std::vector<float> ones(SR / 2, 1.0f);   // 0.5 s
        AudioData a = makeAudio(ones, 1.0f);
        fadeAudio(a, true, 0.25f);
        CHECK(near(a.lr[0], 0) && a.lr[(SR / 8) * 2] > 0.4f && a.lr[(SR / 8) * 2] < 0.6f &&
              near(a.lr[(SR / 4) * 2], 1.0f, 0.01f) && near(a.lr.back(), 1.0f),
              "fadeAudio in: 0 -> 1 over fade, rest untouched");
        AudioData b = makeAudio(ones, 1.0f);
        fadeAudio(b, false, 0.25f);
        CHECK(near(b.lr[0], 1.0f) && near(b.lr.back(), 0.0f, 1e-6f),
              "fadeAudio out: ends at 0");
        AudioData c = makeAudio(ones, 1.0f);
        fadeAudio(c, true, 0.0f);
        CHECK(near(c.lr[0], 1.0f), "fadeAudio zero seconds no-op");
    }
    // trim
    {
        std::vector<float> ramp(SR, 0.0f);
        for (int i = 0; i < SR; i++) ramp[i] = i / (float)SR;
        AudioData a = makeAudio(ramp, 1.0f);
        trimAudio(a, 0.25, 0.75);
        CHECK(a.lr.size() / 2 == (size_t)(SR / 2) && near(a.lr[0], 0.25f, 0.001f),
              "trimAudio keeps [0.25, 0.75)");
        AudioData b = makeAudio(ramp, 1.0f);
        trimAudio(b, -1.0, 99.0);   // clamped to whole file
        CHECK(b.lr.size() / 2 == (size_t)SR, "trimAudio clamps to file bounds");
        AudioData c = makeAudio(ramp, 1.0f);
        trimAudio(c, 0.8, 0.2);     // invalid: unchanged
        CHECK(c.lr.size() / 2 == (size_t)SR, "trimAudio invalid range unchanged");
    }
    // time stretch (varispeed)
    {
        AudioData a; a.sr = SR; a.lr = makeSine(10000);
        timeStretchAudio(a, 2.0);
        CHECK(a.lr.size() / 2 == 20000, "timeStretchAudio x2 doubles length");
        timeStretchAudio(a, 0.5);
        CHECK(a.lr.size() / 2 == 10000, "timeStretchAudio x0.5 halves length");
        AudioData b; b.sr = SR; b.lr = makeSine(1000);
        timeStretchAudio(b, 0.0);
        CHECK(b.lr.size() / 2 == 1000, "timeStretchAudio factor 0 unchanged");
        timeStretchAudio(b, 100.0);   // clamped to x8
        CHECK(b.lr.size() / 2 == 8000, "timeStretchAudio factor clamped");
    }
    // pitch shift: length preserved, zero crossings follow the interval
    {
        AudioData a; a.sr = SR; a.lr = makeSine(SR);   // 440 Hz, 1 s
        int zc0 = zeroCrossings(a);
        pitchShiftAudio(a, 12);
        int zcUp = zeroCrossings(a);
        printf("pitchShift +12: frames=%zu zc %d -> %d peak=%.3f\n",
               a.lr.size() / 2, zc0, zcUp, peakOf(a));
        CHECK(a.lr.size() / 2 == (size_t)SR, "pitchShiftAudio preserves length");
        CHECK(zcUp > zc0 * 1.7 && zcUp < zc0 * 2.3, "pitchShiftAudio +12 doubles pitch");
        CHECK(peakOf(a) > 0.2f && peakOf(a) < 1.0f, "pitchShiftAudio level sane");
        AudioData b; b.sr = SR; b.lr = makeSine(SR);
        pitchShiftAudio(b, -12);
        int zcDown = zeroCrossings(b);
        printf("pitchShift -12: zc %d -> %d\n", zc0, zcDown);
        CHECK(zcDown > zc0 * 0.35 && zcDown < zc0 * 0.65, "pitchShiftAudio -12 halves pitch");
        AudioData c; c.sr = SR; c.lr = makeSine(1000);
        pitchShiftAudio(c, 0);
        CHECK(c.lr.size() / 2 == 1000 && near(c.lr[100], makeSine(1000)[100], 1e-6f),
              "pitchShiftAudio 0 semis unchanged");
    }
}

int main() {
    testProjectRoundTrip();
    testV2Load();
    testV1Load();
    testAudioEdits();
    testAudioFiles();
    testRenderAndExport();
    testMidi();
    testStems();
    printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
