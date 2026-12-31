// AURVSTUDIO v3 file IO: .aurv project (AURVSTUDIO3 + AURVWAVE2/1 load),
// WAV/AIFF/FLAC(verbatim), MIDI, audio edit operations.
// Original code, no third-party libraries. MP3/OGG/compressed-FLAC have no bundled
// decoder/encoder and return a clear explanation instead of failing silently.
#include "io.h"
#include "../audio/engine.h"
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <tuple>
#include <sstream>
#include <utility>
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif

namespace aurv {
namespace {

// ---------- small helpers ----------
float fin(float v, float dflt) { return std::isfinite(v) ? v : dflt; }
float clampf(float v, float lo, float hi) { return std::max(lo, std::min(hi, v)); }
int clampi(int v, int lo, int hi) { return std::max(lo, std::min(hi, v)); }
std::string fmtF(float v) { char b[64]; snprintf(b, sizeof b, "%.9g", (double)fin(v, 0)); return b; }
std::string lower(std::string s) { for (auto& c : s) c = (char)tolower((unsigned char)c); return s; }
std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && isspace((unsigned char)s[a])) a++;
    while (b > a && isspace((unsigned char)s[b - 1])) b--;
    return s.substr(a, b - a);
}
std::string baseName(const std::string& p) {
    size_t s = p.find_last_of("/\\");
    return s == std::string::npos ? p : p.substr(s + 1);
}
std::string extOf(const std::string& p) {
    std::string b = baseName(p); size_t d = b.find_last_of('.');
    return d == std::string::npos ? "" : lower(b.substr(d + 1));
}
bool readFileBytes(const char* path, std::vector<uint8_t>& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    f.seekg(0, std::ios::end); std::streamoff n = f.tellg();
    if (n < 0) return false;
    f.seekg(0); out.resize((size_t)n);
    return n == 0 || (bool)f.read((char*)out.data(), n);
}
bool writeFileBytes(const char* path, const std::vector<uint8_t>& d) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    if (!d.empty()) f.write((const char*)d.data(), (std::streamsize)d.size());
    f.flush(); return (bool)f;
}
void put16le(std::vector<uint8_t>& v, uint16_t x) { v.push_back(x & 255); v.push_back((x >> 8) & 255); }
void put32le(std::vector<uint8_t>& v, uint32_t x) { for (int i = 0; i < 4; i++) v.push_back((x >> (8 * i)) & 255); }
void put16be(std::vector<uint8_t>& v, uint16_t x) { v.push_back((x >> 8) & 255); v.push_back(x & 255); }
void put32be(std::vector<uint8_t>& v, uint32_t x) { for (int i = 3; i >= 0; i--) v.push_back((x >> (8 * i)) & 255); }
void putTag(std::vector<uint8_t>& v, const char* t) { for (int i = 0; i < 4; i++) v.push_back((uint8_t)t[i]); }
uint16_t rd16le(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
uint32_t rd32le(const uint8_t* p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
uint16_t rd16be(const uint8_t* p) { return (uint16_t)((p[0] << 8) | p[1]); }
uint32_t rd32be(const uint8_t* p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
bool tagEq(const uint8_t* p, const char* t) { return memcmp(p, t, 4) == 0; }

int16_t floatToI16(float s) { return (int16_t)clampi((int)lrint(clampf(fin(s, 0), -1, 1) * 32767.0f), -32768, 32767); }
int32_t floatToI24(float s) { return clampi((int)lrint(clampf(fin(s, 0), -1, 1) * 8388607.0f), -8388608, 8388607); }

// ---------- base64 ----------
const char* B64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
std::string b64encode(const uint8_t* d, size_t n) {
    std::string o; o.reserve(((n + 2) / 3) * 4);
    for (size_t i = 0; i < n; i += 3) {
        uint32_t v = (uint32_t)d[i] << 16;
        if (i + 1 < n) v |= (uint32_t)d[i + 1] << 8;
        if (i + 2 < n) v |= d[i + 2];
        o += B64[(v >> 18) & 63]; o += B64[(v >> 12) & 63];
        o += (i + 1 < n) ? B64[(v >> 6) & 63] : '=';
        o += (i + 2 < n) ? B64[v & 63] : '=';
    }
    return o;
}
std::string b64encodeStr(const std::string& s) { return b64encode((const uint8_t*)s.data(), s.size()); }
std::vector<uint8_t> b64decode(const std::string& s) {
    static int8_t tbl[256];
    static bool init = false;
    if (!init) { memset(tbl, -1, sizeof tbl); for (int i = 0; i < 64; i++) tbl[(uint8_t)B64[i]] = (int8_t)i; init = true; }
    std::vector<uint8_t> o; o.reserve(s.size() * 3 / 4 + 3);
    int val = 0, bits = -8;
    for (char ch : s) {
        if (ch == '=') break;
        int8_t v = tbl[(uint8_t)ch];
        if (v < 0) continue; // skip whitespace/garbage
        val = (val << 6) | v; bits += 6;
        if (bits >= 0) { o.push_back((uint8_t)((val >> bits) & 255)); bits -= 8; }
    }
    return o;
}
std::string b64decodeStr(const std::string& s) {
    if (s.empty() || s == "-") return "";
    auto v = b64decode(s); return std::string((const char*)v.data(), v.size());
}

// embedded audio: interleaved stereo float -> PCM16 LE -> base64 (chunked lines)
void appendAudioLines(std::string& out, const char* tag, const std::string& id, const AudioData& a) {
    std::vector<uint8_t> pcm; pcm.reserve(a.lr.size() * 2);
    for (float s : a.lr) { int16_t v = floatToI16(s); pcm.push_back(v & 255); pcm.push_back(((uint16_t)v >> 8) & 255); }
    std::string enc = b64encode(pcm.data(), pcm.size());
    for (size_t i = 0; i < enc.size(); i += 8192) {
        out += tag; out += ' '; out += id; out += ' ';
        out.append(enc, i, std::min<size_t>(8192, enc.size() - i)); out += '\n';
    }
}
AudioData audioFromB64(const std::string& enc, int sr, const std::string& name) {
    AudioData a; a.sr = sr > 0 ? sr : SR; a.name = name;
    auto pcm = b64decode(enc);
    a.lr.reserve(pcm.size() / 2);
    for (size_t i = 0; i + 1 < pcm.size(); i += 2) {
        int16_t v = (int16_t)(pcm[i] | (pcm[i + 1] << 8));
        a.lr.push_back(v / 32767.0f);
    }
    if (a.lr.size() % 2) a.lr.push_back(0);
    return a;
}

// ---------- FxParams field table (every field, by name) ----------
struct FxField { const char* name; float FxParams::* m; };
const FxField FX_FIELDS[] = {
    {"eqLow",&FxParams::eqLow},{"eqMid",&FxParams::eqMid},{"eqHigh",&FxParams::eqHigh},
    {"compThresh",&FxParams::compThresh},{"compRatio",&FxParams::compRatio},{"compOn",&FxParams::compOn},
    {"limiterCeil",&FxParams::limiterCeil},{"limiterOn",&FxParams::limiterOn},
    {"reverbMix",&FxParams::reverbMix},{"reverbSize",&FxParams::reverbSize},
    {"delayMix",&FxParams::delayMix},{"delayBeats",&FxParams::delayBeats},{"delayFb",&FxParams::delayFb},
    {"chorusMix",&FxParams::chorusMix},{"chorusRate",&FxParams::chorusRate},{"chorusDepth",&FxParams::chorusDepth},
    {"flangerMix",&FxParams::flangerMix},{"flangerRate",&FxParams::flangerRate},{"flangerFb",&FxParams::flangerFb},
    {"phaserMix",&FxParams::phaserMix},{"phaserRate",&FxParams::phaserRate},
    {"distortion",&FxParams::distortion},{"saturation",&FxParams::saturation},
    {"widener",&FxParams::widener},
    {"gateThresh",&FxParams::gateThresh},{"gateOn",&FxParams::gateOn},
    {"filterCut",&FxParams::filterCut},{"filterRes",&FxParams::filterRes},{"filterOn",&FxParams::filterOn},
    {"pitchSemis",&FxParams::pitchSemis},{"pitchMix",&FxParams::pitchMix},
    {"deessFreq",&FxParams::deessFreq},{"deessThresh",&FxParams::deessThresh},{"deessOn",&FxParams::deessOn},
};

void resetProject(Project& p) {
    p.clearAll();   // also resets v3 fields (markers/cc/arp/frozen/colors/den)
    p.bpm = 128; p.timeSigNum = 4; p.timeSigDen = 4; p.swing = 0; p.scaleRoot = 9; p.scaleMode = 1;
    p.masterVol = 0.85f; p.busVol[0] = p.busVol[1] = 0.9f;
    p.metronome = false; p.loopStart = 0; p.loopEnd = 16; p.loopOn = false;
    p.samplerRoot = 60; p.title = "Untitled";
}
std::string oneLine(std::string s) { for (auto& c : s) if (c == '\n' || c == '\r') c = ' '; return s; }

} // namespace

// ================= project serialize / deserialize =================
std::string serializeProject(const Project& p) {
    std::string o; o.reserve(8192);
    char buf[1024];
    o += "AURVSTUDIO3\n";
    o += "title " + oneLine(p.title) + "\n";
    snprintf(buf, sizeof buf, "bpm %d\ntimesig %d %d\nswing %s\nscale %d %d\n",
             p.bpm, p.timeSigNum, p.timeSigDen, fmtF(p.swing).c_str(), p.scaleRoot, p.scaleMode); o += buf;
    snprintf(buf, sizeof buf, "master %s %s %s\n", fmtF(p.masterVol).c_str(),
             fmtF(p.busVol[0]).c_str(), fmtF(p.busVol[1]).c_str()); o += buf;
    snprintf(buf, sizeof buf, "metronome %d\nloop %d %d %d\nsamplerroot %d\n",
             p.metronome ? 1 : 0, p.loopStart, p.loopEnd, p.loopOn ? 1 : 0, p.samplerRoot); o += buf;
    o += "fx";
    for (auto& f : FX_FIELDS) { o += ' '; o += f.name; o += '='; o += fmtF(p.fx.*(f.m)); }
    o += '\n';
    for (int c = 0; c < NCH; c++) {
        const Channel& k = p.ch[c];
        snprintf(buf, sizeof buf, "chan %d %d %d %s %s %s %d %d %d %s %s %d ",
                 c, k.kind, k.wave, fmtF(k.vol).c_str(), fmtF(k.pan).c_str(), fmtF(k.cutoff).c_str(),
                 k.mute ? 1 : 0, k.solo ? 1 : 0, k.arm ? 1 : 0,
                 fmtF(k.sendRev).c_str(), fmtF(k.sendDelay).c_str(), k.bus);
        o += buf; o += oneLine(k.name); o += '\n';
        for (int pat = 0; pat < NPAT; pat++) {
            snprintf(buf, sizeof buf, "steps %d %d ", c, pat); o += buf;
            for (int s = 0; s < STEPS; s++) o += k.steps[pat][s] ? '1' : '0';
            o += '\n';
            snprintf(buf, sizeof buf, "vels %d %d ", c, pat); o += buf;
            for (int s = 0; s < STEPS; s++) {
                if (s) o += ',';
                snprintf(buf, sizeof buf, "%d", k.stepVel[pat][s]); o += buf;
            }
            o += '\n';
        }
    }
    for (int c = 0; c < NCH; c++) {
        snprintf(buf, sizeof buf, "play %d ", c); o += buf;
        for (int b = 0; b < BARS; b++) {
            if (b) o += ',';
            snprintf(buf, sizeof buf, "%d", p.playlist[c][b]); o += buf;
        }
        o += '\n';
    }
    for (auto& n : p.notes) {
        snprintf(buf, sizeof buf, "note %d %d %d %d %d %d\n",
                 n.channel, n.pattern, n.start, n.len, n.pitch, n.vel); o += buf;
    }
    for (auto& a : p.automation) {
        snprintf(buf, sizeof buf, "auto %d %s %s\n", a.target, fmtF(a.bar).c_str(), fmtF(a.value).c_str()); o += buf;
    }
    for (auto& t : p.tempoMap) {
        snprintf(buf, sizeof buf, "tempo %d %d\n", t.bar, t.bpm); o += buf;
    }
    // ---- v3 fields (absent in v1/v2 files -> defaults on load) ----
    for (auto& m : p.markers) {
        snprintf(buf, sizeof buf, "marker %d ", m.bar); o += buf;
        o += oneLine(m.name); o += '\n';
    }
    for (auto& ev : p.cc) {
        snprintf(buf, sizeof buf, "cc %d %d %d %d %d\n",
                 ev.channel, ev.pattern, ev.start, ev.cc, ev.value); o += buf;
    }
    snprintf(buf, sizeof buf, "arp %d %d %d %d\n",
             p.arpOn, p.arpMode, p.arpRate, p.arpOct); o += buf;
    o += "frozen ";
    for (int c = 0; c < NCH; c++) o += p.frozen[c] ? '1' : '0';
    o += '\n';
    o += "colors ";
    for (int c = 0; c < NCH; c++) {
        if (c) o += ',';
        snprintf(buf, sizeof buf, "%d", p.trackColor[c]); o += buf;
    }
    o += '\n';
    for (auto& cl : p.clips) {
        snprintf(buf, sizeof buf, "clip %d %d %d %d %s %s\n", cl.channel, cl.bar, cl.lenBars, cl.take,
                 fmtF(cl.gain).c_str(), fmtF(cl.offsetSec).c_str()); o += buf;
    }
    for (int lane = 0; lane < 2; lane++) {
        snprintf(buf, sizeof buf, "comp %d ", lane); o += buf;
        for (int b = 0; b < BARS; b++) {
            if (b) o += ',';
            snprintf(buf, sizeof buf, "%d", p.compTake[lane][b]); o += buf;
        }
        o += '\n';
    }
    // sampler + takes audio, embedded base64 PCM16 (written however large)
    snprintf(buf, sizeof buf, "sampler %d %zu %s\n", p.sampler.sr, p.sampler.lr.size() / 2,
             p.sampler.name.empty() ? "-" : b64encodeStr(p.sampler.name).c_str()); o += buf;
    appendAudioLines(o, "audiodata", "sampler", p.sampler);
    for (int lane = 0; lane < 2; lane++)
        for (size_t i = 0; i < p.takes[lane].size(); i++) {
            const Take& t = p.takes[lane][i];
            snprintf(buf, sizeof buf, "take %d %zu %d %d %zu %s\n", lane, i, t.startBar,
                     t.audio.sr, t.audio.lr.size() / 2,
                     t.audio.name.empty() ? "-" : b64encodeStr(t.audio.name).c_str()); o += buf;
            appendAudioLines(o, "audiodata", "take" + std::to_string(lane) + ":" + std::to_string(i), t.audio);
        }
    o += "end\n";
    return o;
}

namespace {
bool parseV1(Project& p, std::istringstream& in) {
    // v1: 8 channels, 64 steps (pattern 0), playlist 16 bars of 0/1, notes w/o pattern
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream ss(line); std::string kw; if (!(ss >> kw)) continue;
        if (kw == "bpm") { int v; if (ss >> v) p.bpm = clampi(v, 20, 400); }
        else if (kw == "master") {
            float mv, rv, dv, db, lo, mi, hi;
            if (ss >> mv >> rv >> dv >> db >> lo >> mi >> hi) {
                p.masterVol = clampf(fin(mv, .85f), 0, 2);
                p.fx.reverbMix = fin(rv, .22f); p.fx.delayMix = fin(dv, .18f); p.fx.delayBeats = fin(db, .75f);
                p.fx.eqLow = fin(lo, 0); p.fx.eqMid = fin(mi, 0); p.fx.eqHigh = fin(hi, 0);
            }
        } else if (kw == "chan") {
            int c, kind, wave, mute, solo; float vol, pan, cut;
            if (ss >> c >> kind >> wave >> vol >> pan >> cut >> mute >> solo && c >= 0 && c < 8) {
                Channel& k = p.ch[c];
                k.kind = clampi(kind, 0, 11); k.wave = clampi(wave, 0, 3);
                k.vol = clampf(fin(vol, .8f), 0, 2); k.pan = clampf(fin(pan, 0), -1, 1);
                k.cutoff = clampf(fin(cut, 8000), 20, 20000); k.mute = mute != 0; k.solo = solo != 0;
                std::string rest; std::getline(ss, rest); rest = trim(rest);
                if (!rest.empty()) snprintf(k.name, sizeof k.name, "%s", rest.c_str());
            }
        } else if (kw == "steps") {
            int c; std::string bits;
            if (ss >> c >> bits && c >= 0 && c < 8)
                for (int s = 0; s < STEPS && s < (int)bits.size(); s++) p.ch[c].steps[0][s] = bits[s] == '1';
        } else if (kw == "vels") {
            int c; std::string rest;
            if (ss >> c && c >= 0 && c < 8 && std::getline(ss, rest)) {
                std::stringstream vs(rest); std::string tok; int s = 0;
                while (s < STEPS && std::getline(vs, tok, ',')) p.ch[c].stepVel[0][s++] = clampi(atoi(tok.c_str()), 1, 127);
            }
        } else if (kw == "play") {
            int c; std::string bits;
            if (ss >> c >> bits && c >= 0 && c < 8)
                for (int b = 0; b < 16 && b < (int)bits.size(); b++) p.playlist[c][b] = bits[b] == '1' ? 0 : -1;
        } else if (kw == "note") {
            Note n; n.pattern = 0;
            if (ss >> n.channel >> n.start >> n.len >> n.pitch >> n.vel &&
                n.channel >= 0 && n.channel < 8 && p.notes.size() < 1000000) {
                n.start = clampi(n.start, 0, STEPS - 1); n.len = clampi(n.len, 1, STEPS);
                n.pitch = clampi(n.pitch, 0, 127); n.vel = clampi(n.vel, 1, 127);
                p.notes.push_back(n);
            }
        }
    }
    if (p.tempoMap.empty()) p.tempoMap.push_back({0, p.bpm});
    return true;
}
} // namespace

bool deserializeProject(Project& p, const std::string& s) {
    std::istringstream in(s);
    std::string line, header;
    // first non-empty line must be a known header; garbage -> false, p untouched
    while (std::getline(in, line)) { header = trim(line); if (!header.empty()) break; }
    if (header != "AURVSTUDIO3" && header != "AURVWAVE2" && header != "AURVWAVE1")
        return false;
    // v2 files carry only channels 0-11 and no v3 lines: the appended
    // channels and v3 fields keep their clearAll() defaults.
    Project t; resetProject(t);
    if (header == "AURVWAVE1") { parseV1(t, in); p = std::move(t); return true; }

    std::map<std::string, std::string> audioB64;   // "sampler" / "take<lane>:<idx>"
    int samplerSr = SR; std::string samplerName;
    struct TakeMeta { int lane, idx, startBar, sr; std::string name; };
    std::vector<TakeMeta> takeMeta;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::istringstream ss(line); std::string kw; if (!(ss >> kw)) continue;
        if (kw == "end") break;
        else if (kw == "title") { std::string r; std::getline(ss, r); t.title = trim(r); if (t.title.empty()) t.title = "Untitled"; }
        else if (kw == "bpm") { int v; if (ss >> v) t.bpm = clampi(v, 20, 400); }
        else if (kw == "timesig") { int v, d;
            if (ss >> v) { t.timeSigNum = clampi(v, 1, 12);
                if (ss >> d) t.timeSigDen = clampi(d, 1, 32); } } // den absent in v2
        else if (kw == "swing") { float v; if (ss >> v) t.swing = clampf(fin(v, 0), 0, 0.6f); }
        else if (kw == "scale") { int a, b; if (ss >> a >> b) { t.scaleRoot = clampi(a, 0, 11); t.scaleMode = clampi(b, 0, 3); } }
        else if (kw == "master") { float a, b, c; if (ss >> a >> b >> c) {
            t.masterVol = clampf(fin(a, .85f), 0, 2); t.busVol[0] = clampf(fin(b, .9f), 0, 2); t.busVol[1] = clampf(fin(c, .9f), 0, 2); } }
        else if (kw == "metronome") { int v; if (ss >> v) t.metronome = v != 0; }
        else if (kw == "loop") { int a, b, c; if (ss >> a >> b >> c) {
            t.loopStart = clampi(a, 0, BARS - 1); t.loopEnd = clampi(b, 1, BARS); t.loopOn = c != 0; } }
        else if (kw == "samplerroot") { int v; if (ss >> v) t.samplerRoot = clampi(v, 0, 127); }
        else if (kw == "fx") {
            std::string tok;
            while (ss >> tok) {
                size_t eq = tok.find('='); if (eq == std::string::npos) continue;
                std::string name = tok.substr(0, eq);
                float v = (float)atof(tok.substr(eq + 1).c_str());
                if (!std::isfinite(v)) continue;
                for (auto& f : FX_FIELDS) if (name == f.name) { t.fx.*(f.m) = clampf(v, -1e6f, 1e6f); break; }
            }
        } else if (kw == "chan") {
            int c, kind, wave, mute, solo, arm, bus; float vol, pan, cut, sr_, sd;
            if (ss >> c >> kind >> wave >> vol >> pan >> cut >> mute >> solo >> arm >> sr_ >> sd >> bus &&
                c >= 0 && c < NCH) {
                Channel& k = t.ch[c];
                k.kind = clampi(kind, 0, 15); k.wave = clampi(wave, 0, 3);
                k.vol = clampf(fin(vol, .8f), 0, 2); k.pan = clampf(fin(pan, 0), -1, 1);
                k.cutoff = clampf(fin(cut, 8000), 20, 20000);
                k.mute = mute != 0; k.solo = solo != 0; k.arm = arm != 0;
                k.sendRev = clampf(fin(sr_, .3f), 0, 1); k.sendDelay = clampf(fin(sd, .2f), 0, 1);
                k.bus = clampi(bus, 0, 2);
                std::string rest; std::getline(ss, rest); rest = trim(rest);
                if (!rest.empty()) snprintf(k.name, sizeof k.name, "%s", rest.c_str());
            }
        } else if (kw == "steps") {
            int c, pat; std::string bits;
            if (ss >> c >> pat >> bits && c >= 0 && c < NCH && pat >= 0 && pat < NPAT)
                for (int s2 = 0; s2 < STEPS && s2 < (int)bits.size(); s2++) t.ch[c].steps[pat][s2] = bits[s2] == '1';
        } else if (kw == "vels") {
            int c, pat; std::string rest;
            if (ss >> c >> pat && c >= 0 && c < NCH && pat >= 0 && pat < NPAT && std::getline(ss, rest)) {
                std::stringstream vs(rest); std::string tok; int s2 = 0;
                while (s2 < STEPS && std::getline(vs, tok, ',')) t.ch[c].stepVel[pat][s2++] = clampi(atoi(tok.c_str()), 1, 127);
            }
        } else if (kw == "play") {
            int c; std::string rest;
            if (ss >> c && c >= 0 && c < NCH && std::getline(ss, rest)) {
                std::stringstream vs(rest); std::string tok; int b = 0;
                while (b < BARS && std::getline(vs, tok, ',')) {
                    int v = atoi(tok.c_str());
                    t.playlist[c][b++] = (v >= -1 && v < NPAT) ? v : -1;
                }
            }
        } else if (kw == "note") {
            Note n;
            if (ss >> n.channel >> n.pattern >> n.start >> n.len >> n.pitch >> n.vel &&
                n.channel >= 0 && n.channel < NCH && t.notes.size() < 1000000) {
                n.pattern = clampi(n.pattern, 0, NPAT - 1); n.start = clampi(n.start, 0, STEPS - 1);
                n.len = clampi(n.len, 1, STEPS); n.pitch = clampi(n.pitch, 0, 127); n.vel = clampi(n.vel, 1, 127);
                t.notes.push_back(n);
            }
        } else if (kw == "auto") {
            AutoPoint a;
            if (ss >> a.target >> a.bar >> a.value && a.target >= 0 && a.target <= 5 &&
                std::isfinite(a.bar) && std::isfinite(a.value) && t.automation.size() < 100000) {
                a.bar = clampf(a.bar, 0, (float)BARS); t.automation.push_back(a);
            }
        } else if (kw == "tempo") {
            TempoPoint tp;
            if (ss >> tp.bar >> tp.bpm && t.tempoMap.size() < 10000) {
                tp.bar = clampi(tp.bar, 0, 1024); tp.bpm = clampi(tp.bpm, 20, 400); t.tempoMap.push_back(tp);
            }
        } else if (kw == "marker") {
            Marker m;
            if (ss >> m.bar && t.markers.size() < 10000) {
                m.bar = clampi(m.bar, 0, BARS - 1);
                std::string rest; std::getline(ss, rest); rest = trim(rest);
                snprintf(m.name, sizeof m.name, "%s", rest.c_str());
                t.markers.push_back(m);
            }
        } else if (kw == "cc") {
            CcEvent ev;
            if (ss >> ev.channel >> ev.pattern >> ev.start >> ev.cc >> ev.value &&
                ev.channel >= 0 && ev.channel < NCH && t.cc.size() < 100000) {
                ev.pattern = clampi(ev.pattern, -1, NPAT - 1);
                ev.start = clampi(ev.start, 0, STEPS - 1);
                ev.cc = clampi(ev.cc, 0, 127);
                ev.value = clampi(ev.value, 0, 127);
                t.cc.push_back(ev);
            }
        } else if (kw == "arp") {
            int on, mode, rate, oct;
            if (ss >> on >> mode >> rate >> oct) {
                t.arpOn = on ? 1 : 0;
                t.arpMode = clampi(mode, 0, 3);
                t.arpRate = clampi(rate, 1, 16);
                t.arpOct = clampi(oct, 1, 4);
            }
        } else if (kw == "frozen") {
            std::string bits;
            if (ss >> bits)
                for (int c = 0; c < NCH && c < (int)bits.size(); c++)
                    t.frozen[c] = bits[c] == '1';
        } else if (kw == "colors") {
            std::string rest;
            if (std::getline(ss, rest)) {
                std::stringstream vs(rest); std::string tok; int c = 0;
                while (c < NCH && std::getline(vs, tok, ','))
                    t.trackColor[c++] = atoi(tok.c_str());
            }
        } else if (kw == "clip") {
            AudioClip cl;
            if (ss >> cl.channel >> cl.bar >> cl.lenBars >> cl.take >> cl.gain >> cl.offsetSec &&
                cl.channel >= 0 && cl.channel < NCH && t.clips.size() < 100000) {
                cl.bar = clampi(cl.bar, 0, BARS - 1); cl.lenBars = clampi(cl.lenBars, 1, BARS);
                cl.take = std::max(0, cl.take); cl.gain = clampf(fin(cl.gain, 1), 0, 4);
                cl.offsetSec = clampf(fin(cl.offsetSec, 0), 0, 3600); t.clips.push_back(cl);
            }
        } else if (kw == "comp") {
            int lane; std::string rest;
            if (ss >> lane && lane >= 0 && lane < 2 && std::getline(ss, rest)) {
                std::stringstream vs(rest); std::string tok; int b = 0;
                while (b < BARS && std::getline(vs, tok, ',')) t.compTake[lane][b++] = std::max(0, atoi(tok.c_str()));
            }
        } else if (kw == "sampler") {
            long long frames; std::string nm;
            if (ss >> samplerSr >> frames >> nm) samplerName = b64decodeStr(nm);
            if (samplerSr <= 0 || samplerSr > 768000) samplerSr = SR;
        } else if (kw == "take") {
            TakeMeta m; long long frames; std::string nm;
            if (ss >> m.lane >> m.idx >> m.startBar >> m.sr >> frames >> nm &&
                m.lane >= 0 && m.lane < 2 && m.idx >= 0 && m.idx < 10000) {
                m.name = b64decodeStr(nm);
                if (m.sr <= 0 || m.sr > 768000) m.sr = SR;
                takeMeta.push_back(m);
            }
        } else if (kw == "audiodata") {
            std::string id, chunk;
            if (ss >> id >> chunk && audioB64[id].size() < (size_t)600 * 1024 * 1024) audioB64[id] += chunk;
        }
        // unknown lines ignored (forward compatible / garbage tolerant)
    }
    t.sampler = audioFromB64(audioB64["sampler"], samplerSr, samplerName);
    for (auto& m : takeMeta) {
        if ((int)t.takes[m.lane].size() <= m.idx) t.takes[m.lane].resize(m.idx + 1);
        Take& tk = t.takes[m.lane][m.idx];
        tk.startBar = clampi(m.startBar, 0, BARS - 1);
        tk.audio = audioFromB64(audioB64["take" + std::to_string(m.lane) + ":" + std::to_string(m.idx)], m.sr, m.name);
    }
    p = std::move(t);
    return true;
}

bool saveProject(const Project& p, const char* path) {
    if (!path) return false;
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f << serializeProject(p); f.flush(); return (bool)f;
}
bool loadProject(Project& p, const char* path) {
    if (!path) return false;
    std::vector<uint8_t> d;
    if (!readFileBytes(path, d)) return false;
    return deserializeProject(p, std::string((const char*)d.data(), d.size()));
}

// ================= rendering =================
namespace {
std::vector<float> resampleStereo(const std::vector<float>& in, int fromSr, int toSr) {
    if (fromSr <= 0 || toSr <= 0 || fromSr == toSr || in.size() < 2) return in;
    size_t inFrames = in.size() / 2;
    size_t outFrames = (size_t)llrint((double)inFrames * toSr / fromSr);
    std::vector<float> out(outFrames * 2);
    for (size_t i = 0; i < outFrames; i++) {
        double pos = (double)i * fromSr / toSr;
        size_t j = (size_t)pos; double fr = pos - (double)j;
        size_t j2 = std::min(j + 1, inFrames - 1); j = std::min(j, inFrames - 1);
        for (int c = 0; c < 2; c++)
            out[i * 2 + c] = (float)(in[j * 2 + c] * (1 - fr) + in[j2 * 2 + c] * fr);
    }
    return out;
}
} // namespace

std::vector<float> renderProject(Project& p, const ExportOpts& opt, int& outSr) {
    outSr = opt.sampleRate > 0 ? opt.sampleRate : SR;
    Project stemCopy;
    Project* proj = &p;
    if (opt.stemChannel >= 0 && opt.stemChannel < NCH) {
        stemCopy = p; proj = &stemCopy;
        for (int c = 0; c < NCH; c++) {
            stemCopy.ch[c].solo = (c == opt.stemChannel);
            stemCopy.ch[c].mute = (c != opt.stemChannel);
        }
        // Stem render is the freeze/bounce path: a frozen track renders its
        // live synth here even though the engine mutes it in normal playback.
        stemCopy.frozen[opt.stemChannel] = false;
    }
    int startBar = clampi(opt.startBar, 0, BARS - 1);
    int bars = opt.songMode ? std::max(1, clampi(opt.endBar, 1, BARS) - startBar) : 4;
    int beats = clampi(proj->timeSigNum, 1, 12);
    double seconds = 0;
    for (int b = 0; b < bars; b++) {
        int bpm = std::max(20, proj->bpmAtBar(startBar + b));
        seconds += beats * 60.0 / bpm;
    }
    seconds += 1.0; // tail for reverb/delay release
    long long frames = (long long)llrint(seconds * SR);
    frames = std::max<long long>(0, std::min<long long>(frames, (long long)SR * 7200));
    std::vector<float> out;
    out.reserve((size_t)frames * 2);
    Engine e;
    e.proj = proj;
    e.songMode = opt.songMode;
    e.seekBar(startBar);
    e.playing = true;
    std::vector<float> buf(4096 * 2);
    long long done = 0;
    while (done < frames) {
        int n = (int)std::min<long long>(4096, frames - done);
        e.render(buf.data(), n);
        out.insert(out.end(), buf.begin(), buf.begin() + n * 2);
        done += n;
    }
    e.playing = false;
    if (outSr != SR) out = resampleStereo(out, SR, outSr);
    return out;
}

// ================= WAV / AIFF writers =================
IoResult writeWavFile(const char* path, const std::vector<float>& lr, int sr, int bits, bool mono) {
    if (!path) return {false, "No output path given."};
    if (bits != 16 && bits != 24 && bits != 32)
        return {false, "WAV export supports 16-bit, 24-bit or 32-bit float (got " + std::to_string(bits) + "-bit)."};
    if (sr <= 0) sr = SR;
    int chans = mono ? 1 : 2;
    size_t frames = lr.size() / 2;
    int bytesPer = bits / 8;
    uint32_t dataBytes = (uint32_t)(frames * chans * bytesPer);
    std::vector<uint8_t> v; v.reserve(44 + dataBytes);
    putTag(v, "RIFF"); put32le(v, 36 + dataBytes); putTag(v, "WAVE");
    putTag(v, "fmt "); put32le(v, 16);
    put16le(v, bits == 32 ? 3 : 1); // 3 = IEEE float
    put16le(v, (uint16_t)chans); put32le(v, (uint32_t)sr);
    put32le(v, (uint32_t)(sr * chans * bytesPer));
    put16le(v, (uint16_t)(chans * bytesPer)); put16le(v, (uint16_t)bits);
    putTag(v, "data"); put32le(v, dataBytes);
    for (size_t i = 0; i < frames; i++) {
        for (int c = 0; c < chans; c++) {
            float s = mono ? (lr[i * 2] + lr[i * 2 + 1]) * 0.5f : lr[i * 2 + c];
            s = clampf(fin(s, 0), -1, 1);
            if (bits == 16) put16le(v, (uint16_t)floatToI16(s));
            else if (bits == 24) { uint32_t x = (uint32_t)floatToI24(s); v.push_back(x & 255); v.push_back((x >> 8) & 255); v.push_back((x >> 16) & 255); }
            else { uint32_t x; memcpy(&x, &s, 4); put32le(v, x); }
        }
    }
    if (!writeFileBytes(path, v)) return {false, std::string("Could not write WAV file: ") + path};
    return {true, std::string("Wrote WAV: ") + path};
}

namespace {
void putExtended80(std::vector<uint8_t>& v, int sr) {
    // IEEE 754 80-bit extended (big-endian), as used by AIFF COMM
    if (sr <= 0) { for (int i = 0; i < 10; i++) v.push_back(0); return; }
    int h = 0; while ((sr >> (h + 1)) > 0) h++; // highest set bit
    uint16_t exp = (uint16_t)(16383 + h);
    uint64_t mant = (uint64_t)sr << (63 - h);
    put16be(v, exp);
    for (int i = 7; i >= 0; i--) v.push_back((uint8_t)((mant >> (8 * i)) & 255));
}
double readExtended80(const uint8_t* p) {
    int exp = ((p[0] & 0x7F) << 8) | p[1];
    uint64_t mant = 0;
    for (int i = 0; i < 8; i++) mant = (mant << 8) | p[2 + i];
    if (exp == 0 && mant == 0) return 0;
    double v = ldexp((double)mant, exp - 16383 - 63);
    return (p[0] & 0x80) ? -v : v;
}
} // namespace

IoResult writeAiffFile(const char* path, const std::vector<float>& lr, int sr, int bits, bool mono) {
    if (!path) return {false, "No output path given."};
    if (bits != 16 && bits != 24)
        return {false, "AIFF export supports 16-bit or 24-bit PCM (got " + std::to_string(bits) + "-bit)."};
    if (sr <= 0) sr = SR;
    int chans = mono ? 1 : 2;
    size_t frames = lr.size() / 2;
    int bytesPer = bits / 8;
    uint32_t ssndBytes = (uint32_t)(8 + frames * chans * bytesPer);
    std::vector<uint8_t> v; v.reserve(54 + ssndBytes);
    putTag(v, "FORM"); put32be(v, 4 + (8 + 18) + (8 + ssndBytes + (ssndBytes & 1))); putTag(v, "AIFF");
    putTag(v, "COMM"); put32be(v, 18);
    put16be(v, (uint16_t)chans); put32be(v, (uint32_t)frames); put16be(v, (uint16_t)bits);
    putExtended80(v, sr);
    putTag(v, "SSND"); put32be(v, ssndBytes); put32be(v, 0); put32be(v, 0); // offset, blockSize
    for (size_t i = 0; i < frames; i++) {
        for (int c = 0; c < chans; c++) {
            float s = mono ? (lr[i * 2] + lr[i * 2 + 1]) * 0.5f : lr[i * 2 + c];
            if (bits == 16) put16be(v, (uint16_t)floatToI16(s));
            else { uint32_t x = (uint32_t)floatToI24(s); v.push_back((x >> 16) & 255); v.push_back((x >> 8) & 255); v.push_back(x & 255); }
        }
    }
    if (ssndBytes & 1) v.push_back(0);
    if (!writeFileBytes(path, v)) return {false, std::string("Could not write AIFF file: ") + path};
    return {true, std::string("Wrote AIFF: ") + path};
}

// ================= FLAC (verbatim subframes) =================
namespace {
uint8_t crc8(const uint8_t* d, size_t n) { // poly x^8+x^2+x+1
    uint8_t crc = 0;
    for (size_t i = 0; i < n; i++) {
        crc ^= d[i];
        for (int b = 0; b < 8; b++) crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x07) : (uint8_t)(crc << 1);
    }
    return crc;
}
uint16_t crc16(const uint8_t* d, size_t n) { // poly x^16+x^15+x^2+1
    uint16_t crc = 0;
    for (size_t i = 0; i < n; i++) {
        crc ^= (uint16_t)d[i] << 8;
        for (int b = 0; b < 8; b++) crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x8005) : (uint16_t)(crc << 1);
    }
    return crc;
}
struct BitWriter {
    std::vector<uint8_t> v; uint32_t acc = 0; int nbits = 0;
    void bits(uint64_t val, int n) {
        for (int i = n - 1; i >= 0; i--) {
            acc = (acc << 1) | (uint32_t)((val >> i) & 1); nbits++;
            if (nbits == 8) { v.push_back((uint8_t)acc); acc = 0; nbits = 0; }
        }
    }
    void align() { if (nbits) { acc <<= (8 - nbits); v.push_back((uint8_t)acc); acc = 0; nbits = 0; } }
};
struct BitReader {
    const uint8_t* d; size_t n; size_t bytePos = 0; int bitPos = 0; bool err = false;
    BitReader(const uint8_t* d_, size_t n_) : d(d_), n(n_) {}
    uint32_t bits(int cnt) {
        uint32_t v = 0;
        for (int i = 0; i < cnt; i++) {
            if (bytePos >= n) { err = true; return v; }
            v = (v << 1) | ((d[bytePos] >> (7 - bitPos)) & 1);
            if (++bitPos == 8) { bitPos = 0; bytePos++; }
        }
        return v;
    }
    void align() { if (bitPos) { bitPos = 0; bytePos++; } }
};
void putFlacUtf8(std::vector<uint8_t>& v, uint64_t val) {
    if (val < 0x80) { v.push_back((uint8_t)val); return; }
    int extra; uint8_t lead;
    if (val < 0x800) { extra = 1; lead = 0xC0; }
    else if (val < 0x10000) { extra = 2; lead = 0xE0; }
    else if (val < 0x200000) { extra = 3; lead = 0xF0; }
    else if (val < 0x4000000) { extra = 4; lead = 0xF8; }
    else if (val < 0x80000000ULL) { extra = 5; lead = 0xFC; }
    else { extra = 6; lead = 0xFE; }
    int leadBits = (extra == 6) ? 0 : (6 - extra); // value bits in lead byte
    v.push_back((uint8_t)(lead | (leadBits ? (val >> (6 * extra)) : 0)));
    for (int i = extra - 1; i >= 0; i--) v.push_back((uint8_t)(0x80 | ((val >> (6 * i)) & 63)));
}
bool readFlacUtf8(const uint8_t* d, size_t n, size_t& pos, uint64_t& val) {
    if (pos >= n) return false;
    uint8_t b = d[pos++];
    if (b < 0x80) { val = b; return true; }
    int extra; uint64_t v;
    if ((b & 0xE0) == 0xC0) { extra = 1; v = b & 0x1F; }
    else if ((b & 0xF0) == 0xE0) { extra = 2; v = b & 0x0F; }
    else if ((b & 0xF8) == 0xF0) { extra = 3; v = b & 0x07; }
    else if ((b & 0xFC) == 0xF8) { extra = 4; v = b & 0x03; }
    else if ((b & 0xFE) == 0xFC) { extra = 5; v = b & 0x01; }
    else if (b == 0xFE) { extra = 6; v = 0; }
    else return false;
    for (int i = 0; i < extra; i++) {
        if (pos >= n || (d[pos] & 0xC0) != 0x80) return false;
        v = (v << 6) | (d[pos++] & 63);
    }
    val = v; return true;
}
} // namespace

IoResult writeFlacFile(const char* path, const std::vector<float>& lr, int sr, int bits, bool mono) {
    if (!path) return {false, "No output path given."};
    if (bits != 16 && bits != 24)
        return {false, "FLAC export supports 16-bit or 24-bit (got " + std::to_string(bits) + "-bit)."};
    if (sr <= 0) sr = SR;
    if (sr > 655350) return {false, "FLAC sample rate too high: " + std::to_string(sr)};
    int chans = mono ? 1 : 2;
    size_t frames = lr.size() / 2;
    // FLAC blocks are at least 16 samples (only a short *last* frame may be
    // smaller, and some decoders reject a lone tiny frame): pad with silence.
    if (frames > 0 && frames < 16) frames = 16;
    const size_t BLOCK = 4096;
    // integer samples, deinterleaved on the fly per frame
    auto sampleAt = [&](size_t i, int c) -> int32_t {
        if (i >= lr.size() / 2) return 0; // padding for tiny files
        float s = mono ? (lr[i * 2] + lr[i * 2 + 1]) * 0.5f : lr[i * 2 + c];
        return bits == 16 ? floatToI16(s) : floatToI24(s);
    };
    size_t minBlock = BLOCK, maxBlock = 0;
    for (size_t pos = 0; pos < frames;) {
        size_t n = std::min(BLOCK, frames - pos);
        minBlock = std::min(minBlock, n); maxBlock = std::max(maxBlock, n); pos += n;
    }
    if (frames == 0) { minBlock = maxBlock = (size_t)BLOCK; }
    if (minBlock < 16) minBlock = 16; // STREAMINFO minimum; a short last frame is allowed
    std::vector<uint8_t> v;
    putTag(v, "fLaC");
    v.push_back(0x80); // last metadata block, type 0 = STREAMINFO
    v.push_back(0); v.push_back(0); v.push_back(34);
    put16be(v, (uint16_t)minBlock); put16be(v, (uint16_t)maxBlock);
    v.push_back(0); v.push_back(0); v.push_back(0); // min frame size unknown
    v.push_back(0); v.push_back(0); v.push_back(0); // max frame size unknown
    // 20 bits sample rate, 3 bits (channels-1), 5 bits (bps-1), 36 bits total samples
    uint64_t packed = ((uint64_t)(uint32_t)sr << 44) | ((uint64_t)(chans - 1) << 41) |
                      ((uint64_t)(bits - 1) << 36) | (uint64_t)(frames & 0xFFFFFFFFFULL);
    for (int i = 7; i >= 0; i--) v.push_back((uint8_t)((packed >> (8 * i)) & 255));
    for (int i = 0; i < 16; i++) v.push_back(0); // MD5 zero (allowed: unset)

    for (size_t pos = 0; pos < frames;) {
        size_t n = std::min(BLOCK, frames - pos);
        std::vector<uint8_t> frame;
        BitWriter bw;
        bw.bits(0x3FFE, 14);          // sync
        bw.bits(0, 1);                // reserved
        bw.bits(1, 1);                // variable blocksize stream: coded sample number
        bw.bits(7, 4);                // blocksize code: 16-bit (blocksize-1) follows header
        bw.bits(0, 4);                // sample rate code: from STREAMINFO
        bw.bits((uint64_t)(chans - 1), 4); // independent channels
        bw.bits(bits == 16 ? 4 : 6, 3);    // sample size
        bw.bits(0, 1);                // reserved
        bw.align();
        frame = bw.v;
        putFlacUtf8(frame, pos);      // first sample number
        put16be(frame, (uint16_t)(n - 1));
        frame.push_back(crc8(frame.data(), frame.size()));
        BitWriter sw;
        for (int c = 0; c < chans; c++) {
            sw.bits(0, 1);            // padding
            sw.bits(1, 6);            // verbatim subframe
            sw.bits(0, 1);            // no wasted bits
            for (size_t i = 0; i < n; i++)
                sw.bits((uint32_t)sampleAt(pos + i, c) & (bits == 16 ? 0xFFFFu : 0xFFFFFFu), bits);
        }
        sw.align();
        frame.insert(frame.end(), sw.v.begin(), sw.v.end());
        put16be(frame, crc16(frame.data(), frame.size()));
        v.insert(v.end(), frame.begin(), frame.end());
        pos += n;
    }
    if (!writeFileBytes(path, v)) return {false, std::string("Could not write FLAC file: ") + path};
    return {true, std::string("Wrote FLAC: ") + path};
}

// ================= audio import =================
namespace {
const char* MP3_MSG = "MP3 import is not supported: AURVSTUDIO does not bundle an MP3 decoder. "
                      "Convert the file to WAV, AIFF or FLAC first (e.g. with ffmpeg or Audacity), then import it.";
const char* OGG_MSG = "OGG import is not supported: AURVSTUDIO does not bundle an Ogg Vorbis/Opus decoder. "
                      "Convert the file to WAV, AIFF or FLAC first (e.g. with ffmpeg or Audacity), then import it.";
IoResult finishImport(const char* path, AudioData& out, std::vector<float> lr, int sr, const char* fmt) {
    if (sr <= 0) return {false, std::string("Could not read sample rate from ") + fmt + " file."};
    if (lr.empty()) return {false, std::string("No audio samples found in ") + fmt + " file: " + path};
    out.lr = resampleStereo(lr, sr, SR);
    out.sr = SR;
    out.name = baseName(path);
    return {true, std::string("Imported ") + fmt + ": " + out.name};
}

IoResult importWav(const char* path, const std::vector<uint8_t>& d, AudioData& out) {
    int fmt = 0, chans = 0, sr = 0, bits = 0;
    const uint8_t* data = nullptr; size_t dataLen = 0;
    size_t pos = 12;
    while (pos + 8 <= d.size()) {
        uint32_t len = rd32le(&d[pos + 4]);
        const uint8_t* body = &d[pos + 8];
        size_t avail = std::min<size_t>(len, d.size() - std::min(d.size(), pos + 8));
        if (tagEq(&d[pos], "fmt ") && avail >= 16) {
            fmt = rd16le(body); chans = rd16le(body + 2); sr = (int)rd32le(body + 4); bits = rd16le(body + 14);
            if (fmt == 0xFFFE && avail >= 26) fmt = rd16le(body + 24); // WAVE_FORMAT_EXTENSIBLE subformat
        } else if (tagEq(&d[pos], "data")) { data = body; dataLen = avail; }
        pos += 8 + len + (len & 1);
        if (len == 0xFFFFFFFFu) break;
    }
    if (!data || chans < 1 || bits < 8) return {false, "Not a valid WAV file (missing fmt/data chunk)."};
    if (fmt != 1 && fmt != 3)
        return {false, "Unsupported WAV encoding (format " + std::to_string(fmt) +
                       "); only PCM and IEEE-float WAV can be imported. Convert it to PCM WAV first."};
    int bytesPer = bits / 8;
    size_t frames = dataLen / (size_t)(chans * bytesPer);
    std::vector<float> lr; lr.reserve(frames * 2);
    for (size_t i = 0; i < frames; i++) {
        float s[2] = {0, 0};
        for (int c = 0; c < std::min(chans, 2); c++) {
            const uint8_t* q = data + (i * chans + c) * bytesPer;
            if (fmt == 3 && bits == 32) { uint32_t x = rd32le(q); memcpy(&s[c], &x, 4); }
            else if (fmt == 3 && bits == 64) { uint64_t x = 0; for (int b = 7; b >= 0; b--) x = (x << 8) | q[b]; double dv; memcpy(&dv, &x, 8); s[c] = (float)dv; }
            else if (bits == 8) s[c] = (q[0] - 128) / 128.0f;
            else if (bits == 16) s[c] = (int16_t)rd16le(q) / 32768.0f;
            else if (bits == 24) { int32_t x = q[0] | (q[1] << 8) | (q[2] << 16); if (x & 0x800000) x -= 0x1000000; s[c] = x / 8388608.0f; }
            else if (bits == 32) s[c] = (int32_t)rd32le(q) / 2147483648.0f;
            else return {false, "Unsupported WAV bit depth: " + std::to_string(bits)};
            s[c] = clampf(fin(s[c], 0), -1, 1);
        }
        if (chans == 1) s[1] = s[0];
        lr.push_back(s[0]); lr.push_back(s[1]);
    }
    return finishImport(path, out, std::move(lr), sr, "WAV");
}

IoResult importAiff(const char* path, const std::vector<uint8_t>& d, AudioData& out) {
    bool aifc = tagEq(&d[8], "AIFC");
    int chans = 0, bits = 0; long long frames = 0; double srD = 0;
    std::string compression = "NONE";
    const uint8_t* data = nullptr; size_t dataLen = 0;
    size_t pos = 12;
    while (pos + 8 <= d.size()) {
        uint32_t len = rd32be(&d[pos + 4]);
        const uint8_t* body = &d[pos + 8];
        size_t avail = std::min<size_t>(len, d.size() - std::min(d.size(), pos + 8));
        if (tagEq(&d[pos], "COMM") && avail >= 18) {
            chans = rd16be(body); frames = rd32be(body + 2); bits = rd16be(body + 6);
            srD = readExtended80(body + 8);
            if (aifc && avail >= 22) compression.assign((const char*)body + 18, 4);
        } else if (tagEq(&d[pos], "SSND") && avail >= 8) {
            uint32_t off = rd32be(body);
            if (8 + off <= avail) { data = body + 8 + off; dataLen = avail - 8 - off; }
        }
        pos += 8 + len + (len & 1);
    }
    if (!data || chans < 1 || bits < 8) return {false, "Not a valid AIFF file (missing COMM/SSND chunk)."};
    bool little = compression == "sowt";
    if (compression != "NONE" && !little)
        return {false, "Compressed AIFF (" + compression + ") is not supported; only uncompressed PCM AIFF can be imported."};
    int bytesPer = (bits + 7) / 8;
    size_t availFrames = dataLen / (size_t)(chans * bytesPer);
    if (frames > 0) availFrames = std::min(availFrames, (size_t)frames);
    std::vector<float> lr; lr.reserve(availFrames * 2);
    for (size_t i = 0; i < availFrames; i++) {
        float s[2] = {0, 0};
        for (int c = 0; c < std::min(chans, 2); c++) {
            const uint8_t* q = data + (i * chans + c) * bytesPer;
            if (bits == 8) s[c] = (int8_t)q[0] / 128.0f;
            else if (bits == 16) s[c] = (int16_t)(little ? rd16le(q) : rd16be(q)) / 32768.0f;
            else if (bits == 24) { int32_t x = little ? (q[0] | (q[1] << 8) | (q[2] << 16))
                                                      : ((q[0] << 16) | (q[1] << 8) | q[2]);
                                   if (x & 0x800000) x -= 0x1000000; s[c] = x / 8388608.0f; }
            else if (bits == 32) s[c] = (int32_t)(little ? rd32le(q) : rd32be(q)) / 2147483648.0f;
            else return {false, "Unsupported AIFF bit depth: " + std::to_string(bits)};
            s[c] = clampf(fin(s[c], 0), -1, 1);
        }
        if (chans == 1) s[1] = s[0];
        lr.push_back(s[0]); lr.push_back(s[1]);
    }
    return finishImport(path, out, std::move(lr), (int)llrint(srD), "AIFF");
}

IoResult importFlac(const char* path, const std::vector<uint8_t>& d, AudioData& out) {
    size_t pos = 4;
    int streamSr = 0, streamChans = 0, streamBps = 0;
    bool last = false;
    while (!last) {
        if (pos + 4 > d.size()) return {false, "Truncated FLAC metadata."};
        last = (d[pos] & 0x80) != 0;
        int type = d[pos] & 0x7F;
        uint32_t len = ((uint32_t)d[pos + 1] << 16) | ((uint32_t)d[pos + 2] << 8) | d[pos + 3];
        if (pos + 4 + len > d.size()) return {false, "Truncated FLAC metadata block."};
        if (type == 0 && len >= 34) {
            const uint8_t* si = &d[pos + 4];
            streamSr = (si[10] << 12) | (si[11] << 4) | (si[12] >> 4);
            streamChans = ((si[12] >> 1) & 7) + 1;
            streamBps = (((si[12] & 1) << 4) | (si[13] >> 4)) + 1;
        }
        pos += 4 + len;
    }
    std::vector<float> lr;
    int sr = streamSr;
    const char* compressedMsg =
        "This FLAC file uses compressed (predictor/LPC) subframes, which AURVSTUDIO cannot decode yet: "
        "only verbatim-subframe FLAC (the kind AURVSTUDIO exports) can be imported. "
        "Convert it to WAV or AIFF first (e.g. with ffmpeg or Audacity), then import that.";
    while (pos + 4 <= d.size()) {
        // frame header
        if (d[pos] != 0xFF || (d[pos + 1] & 0xFC) != 0xF8) {
            if (lr.empty()) return {false, "Not a valid FLAC stream (bad frame sync)."};
            break; // trailing junk after audio: keep what we decoded
        }
        size_t hdrStart = pos;
        int blockCode = d[pos + 2] >> 4;
        int srCode = d[pos + 2] & 15;
        int chanAssign = d[pos + 3] >> 4;
        int bpsCode = (d[pos + 3] >> 1) & 7;
        pos += 4;
        uint64_t codedNum;
        if (!readFlacUtf8(d.data(), d.size(), pos, codedNum)) return {false, "Corrupt FLAC frame header."};
        long long blockSize = -1;
        if (blockCode == 1) blockSize = 192;
        else if (blockCode >= 2 && blockCode <= 5) blockSize = 576LL << (blockCode - 2);
        else if (blockCode == 6) { if (pos >= d.size()) return {false, "Truncated FLAC frame."}; blockSize = d[pos++] + 1; }
        else if (blockCode == 7) { if (pos + 2 > d.size()) return {false, "Truncated FLAC frame."}; blockSize = rd16be(&d[pos]) + 1; pos += 2; }
        else if (blockCode >= 8) blockSize = 256LL << (blockCode - 8);
        if (blockSize <= 0) return {false, "Corrupt FLAC frame (bad block size)."};
        static const int SR_TABLE[16] = {0,88200,176400,192000,8000,16000,22050,24000,32000,44100,48000,96000,0,0,0,0};
        if (srCode >= 1 && srCode <= 11) sr = SR_TABLE[srCode];
        else if (srCode == 12) { if (pos >= d.size()) return {false, "Truncated FLAC frame."}; sr = d[pos++] * 1000; }
        else if (srCode == 13) { if (pos + 2 > d.size()) return {false, "Truncated FLAC frame."}; sr = rd16be(&d[pos]); pos += 2; }
        else if (srCode == 14) { if (pos + 2 > d.size()) return {false, "Truncated FLAC frame."}; sr = rd16be(&d[pos]) * 10; pos += 2; }
        else if (srCode == 15) return {false, "Corrupt FLAC frame (bad sample rate code)."};
        if (pos >= d.size()) return {false, "Truncated FLAC frame."};
        pos++; // CRC8 (not verified; CRC16 at frame end is skipped too)
        (void)hdrStart;
        int chans, bps;
        if (chanAssign <= 7) chans = chanAssign + 1;
        else if (chanAssign <= 10) return {false, compressedMsg}; // interchannel decorrelation
        else return {false, "Corrupt FLAC frame (bad channel assignment)."};
        static const int BPS_TABLE[8] = {0,8,12,0,16,20,24,0};
        bps = bpsCode == 0 ? streamBps : BPS_TABLE[bpsCode];
        if (bps <= 0 || bps > 32) return {false, "Corrupt FLAC frame (bad sample size)."};
        if (streamChans && chans != streamChans && lr.empty()) { /* trust frame */ }
        BitReader br(d.data() + pos, d.size() - pos);
        std::vector<std::vector<int32_t>> chanData(chans, std::vector<int32_t>((size_t)blockSize, 0));
        for (int c = 0; c < chans; c++) {
            if (br.bits(1) != 0) return {false, "Corrupt FLAC subframe."};
            uint32_t type = br.bits(6);
            int wasted = 0;
            if (br.bits(1)) { wasted = 1; while (br.bits(1) == 0) { wasted++; if (wasted > bps || br.err) return {false, "Corrupt FLAC subframe."}; } }
            int effBps = bps - wasted;
            if (effBps <= 0) return {false, "Corrupt FLAC subframe."};
            auto readSample = [&]() -> int32_t {
                uint32_t raw = br.bits(effBps);
                int32_t v = (effBps == 32) ? (int32_t)raw
                        : (raw & (1u << (effBps - 1))) ? (int32_t)(raw - (1u << effBps)) : (int32_t)raw;
                return v << wasted;
            };
            if (type == 0) { // constant
                int32_t v = readSample();
                for (long long i = 0; i < blockSize; i++) chanData[c][i] = v;
            } else if (type == 1) { // verbatim
                for (long long i = 0; i < blockSize; i++) chanData[c][i] = readSample();
            } else {
                return {false, compressedMsg};
            }
            if (br.err) return {false, "Truncated FLAC frame data."};
        }
        br.align();
        pos += br.bytePos + 2; // + CRC16
        double scale = 1.0 / (double)(1LL << (bps - 1));
        for (long long i = 0; i < blockSize; i++) {
            float l = clampf((float)(chanData[0][i] * scale), -1, 1);
            float r = chans > 1 ? clampf((float)(chanData[1][i] * scale), -1, 1) : l;
            lr.push_back(l); lr.push_back(r);
        }
        if (pos > d.size()) break;
    }
    if (sr <= 0) sr = streamSr;
    return finishImport(path, out, std::move(lr), sr, "FLAC");
}
} // namespace

IoResult importAudioFile(const char* path, AudioData& out) {
    if (!path) return {false, "No input path given."};
    std::vector<uint8_t> d;
    if (!readFileBytes(path, d)) return {false, std::string("Could not open file: ") + path};
    std::string ext = extOf(path);
    if (d.size() >= 4 && tagEq(d.data(), "OggS")) return {false, OGG_MSG};
    if (d.size() >= 3 && memcmp(d.data(), "ID3", 3) == 0) return {false, MP3_MSG};
    if (d.size() >= 2 && d[0] == 0xFF && (d[1] & 0xE0) == 0xE0 && ext != "flac") return {false, MP3_MSG};
    if (ext == "mp3") return {false, MP3_MSG};
    if (ext == "ogg" || ext == "oga" || ext == "opus") return {false, OGG_MSG};
    if (d.size() >= 12 && tagEq(d.data(), "RIFF") && tagEq(&d[8], "WAVE")) return importWav(path, d, out);
    if (d.size() >= 12 && tagEq(d.data(), "FORM") && (tagEq(&d[8], "AIFF") || tagEq(&d[8], "AIFC")))
        return importAiff(path, d, out);
    if (d.size() >= 4 && tagEq(d.data(), "fLaC")) return importFlac(path, d, out);
    return {false, "Unrecognized audio file. AURVSTUDIO imports WAV, AIFF and verbatim FLAC; "
                   "MP3/OGG need converting to one of those first."};
}

// ================= export audio / stems =================
IoResult exportAudio(Project& p, const char* path, const char* format, const ExportOpts& opt) {
    if (!path || !format) return {false, "No output path/format given."};
    std::string fmt = lower(format);
    if (!fmt.empty() && fmt[0] == '.') fmt = fmt.substr(1);
    if (fmt == "mp3")
        return {false, "MP3 export is not supported: AURVSTUDIO does not bundle an MP3 encoder. "
                       "Export WAV, AIFF or FLAC instead and convert it (e.g. with ffmpeg or Audacity)."};
    if (fmt == "ogg" || fmt == "oga" || fmt == "opus")
        return {false, "OGG export is not supported: AURVSTUDIO does not bundle an Ogg Vorbis/Opus encoder. "
                       "Export WAV, AIFF or FLAC instead and convert it (e.g. with ffmpeg or Audacity)."};
    if (fmt == "midi" || fmt == "mid") return exportMidi(p, path);
    if (fmt != "wav" && fmt != "aiff" && fmt != "aif" && fmt != "flac")
        return {false, "Unknown export format '" + fmt + "'. Use wav, aiff, flac or midi."};
    int outSr;
    std::vector<float> lr = renderProject(p, opt, outSr);
    if (fmt == "wav") return writeWavFile(path, lr, outSr, opt.bits, opt.mono);
    if (fmt == "flac") return writeFlacFile(path, lr, outSr, opt.bits, opt.mono);
    return writeAiffFile(path, lr, outSr, opt.bits, opt.mono);
}

namespace {
std::string sanitizeName(const std::string& s) {
    std::string o;
    for (char c : s) {
        if (isalnum((unsigned char)c) || c == '-' || c == '_') o += c;
        else if (c == ' ' || c == '.') o += '_';
    }
    while (!o.empty() && o.front() == '_') o.erase(o.begin());
    while (!o.empty() && o.back() == '_') o.pop_back();
    return o.empty() ? "channel" : o;
}
bool makeDirs(const std::string& dir) {
    std::string cur;
    for (size_t i = 0; i <= dir.size(); i++) {
        if (i == dir.size() || dir[i] == '/' || dir[i] == '\\') {
            if (!cur.empty() && cur != "." && !(cur.size() == 2 && cur[1] == ':')) {
#ifdef _WIN32
                _mkdir(cur.c_str());
#else
                mkdir(cur.c_str(), 0777);
#endif
            }
            if (i < dir.size()) cur += dir[i];
        } else cur += dir[i];
    }
    return true;
}
bool channelUsed(const Project& p, int c) {
    for (auto& n : p.notes) if (n.channel == c) return true;
    for (int pat = 0; pat < NPAT; pat++)
        for (int s = 0; s < STEPS; s++) if (p.ch[c].steps[pat][s]) return true;
    for (auto& cl : p.clips) if (cl.channel == c) return true;
    return false;
}
} // namespace

IoResult exportStems(Project& p, const char* dirPath, const ExportOpts& opt) {
    if (!dirPath) return {false, "No stems folder given."};
    std::string dir = dirPath;
    makeDirs(dir);
    if (!dir.empty() && dir.back() != '/' && dir.back() != '\\') dir += '/';
    int written = 0;
    std::string names;
    for (int c = 0; c < NCH; c++) {
        if (!channelUsed(p, c)) continue;
        ExportOpts o = opt; o.stemChannel = c;
        int outSr;
        std::vector<float> lr = renderProject(p, o, outSr);
        char prefix[8]; snprintf(prefix, sizeof prefix, "%02d_", c + 1);
        std::string file = dir + prefix + sanitizeName(p.ch[c].name) + ".wav";
        IoResult r = writeWavFile(file.c_str(), lr, outSr, opt.bits == 24 || opt.bits == 32 ? opt.bits : 16, opt.mono);
        if (!r.ok) return {false, "Stem export failed for channel " + std::string(p.ch[c].name) + ": " + r.message};
        written++;
        if (!names.empty()) names += ", ";
        names += baseName(file);
    }
    if (!written) return {false, "No channels have notes, steps or clips, so there are no stems to export."};
    return {true, "Wrote " + std::to_string(written) + " stem WAV file(s) to " + std::string(dirPath) + ": " + names};
}

// ================= MIDI =================
namespace {
void putVlq(std::vector<uint8_t>& v, uint32_t x) {
    uint8_t tmp[5]; int n = 0;
    tmp[n++] = x & 0x7F; x >>= 7;
    while (x) { tmp[n++] = (x & 0x7F) | 0x80; x >>= 7; }
    while (n) v.push_back(tmp[--n]);
}
bool readVlq(const uint8_t* d, size_t n, size_t& pos, uint32_t& val) {
    val = 0;
    for (int i = 0; i < 5; i++) {
        if (pos >= n) return false;
        uint8_t b = d[pos++];
        val = (val << 7) | (b & 0x7F);
        if (!(b & 0x80)) return true;
    }
    return false;
}
struct MidiEvent { long long tick; int order; std::vector<uint8_t> bytes; }; // order: off(0) before on(1)
std::vector<uint8_t> buildTrack(std::vector<MidiEvent> evs, long long endTick) {
    std::sort(evs.begin(), evs.end(), [](const MidiEvent& a, const MidiEvent& b) {
        return a.tick != b.tick ? a.tick < b.tick : a.order < b.order;
    });
    std::vector<uint8_t> body;
    long long last = 0;
    for (auto& e : evs) {
        putVlq(body, (uint32_t)std::max<long long>(0, e.tick - last));
        last = std::max(last, e.tick);
        body.insert(body.end(), e.bytes.begin(), e.bytes.end());
    }
    putVlq(body, (uint32_t)std::max<long long>(0, endTick - last));
    body.insert(body.end(), {0xFF, 0x2F, 0x00});
    std::vector<uint8_t> track;
    putTag(track, "MTrk"); put32be(track, (uint32_t)body.size());
    track.insert(track.end(), body.begin(), body.end());
    return track;
}
std::vector<uint8_t> metaEvent(uint8_t type, const std::vector<uint8_t>& data) {
    std::vector<uint8_t> v = {0xFF, type};
    putVlq(v, (uint32_t)data.size());
    v.insert(v.end(), data.begin(), data.end());
    return v;
}
int drumPitch(int channel) {
    if (channel == 15) return 54;              // percussion -> GM tambourine
    static const int GM[4] = {36, 38, 42, 39}; // kick, snare, closed hat, clap
    return GM[clampi(channel, 0, 3)];
}
} // namespace

IoResult exportMidi(Project& p, const char* path) {
    if (!path) return {false, "No output path given."};
    const int PPQ = 480, STEP_TICKS = PPQ / 4, BARS_OUT = 16;
    const long long endTick = (long long)BARS_OUT * 16 * STEP_TICKS;
    std::vector<std::vector<uint8_t>> tracks;
    // tempo / time-signature track
    {
        std::vector<MidiEvent> evs;
        std::string title = p.title.empty() ? "AURVSTUDIO" : p.title;
        evs.push_back({0, 0, metaEvent(0x03, std::vector<uint8_t>(title.begin(), title.end()))});
        int denomPow = 2; // denominator as power of two (4 -> 2, 8 -> 3, ...)
        { int d = clampi(p.timeSigDen, 1, 32); denomPow = 0;
          while ((1 << denomPow) < d && denomPow < 5) denomPow++; }
        evs.push_back({0, 0, metaEvent(0x58, {(uint8_t)clampi(p.timeSigNum, 1, 32), (uint8_t)denomPow, 24, 8})});
        std::vector<TempoPoint> tempos = p.tempoMap;
        std::sort(tempos.begin(), tempos.end(), [](const TempoPoint& a, const TempoPoint& b) { return a.bar < b.bar; });
        bool hasBar0 = false;
        for (auto& t : tempos) if (t.bar == 0) hasBar0 = true;
        if (!hasBar0) tempos.insert(tempos.begin(), {0, p.bpm});
        for (auto& t : tempos) {
            if (t.bar < 0 || t.bar >= BARS_OUT) continue;
            int bpm = clampi(t.bpm, 20, 400);
            uint32_t mpqn = (uint32_t)llrint(60000000.0 / bpm);
            evs.push_back({(long long)t.bar * 16 * STEP_TICKS, 0,
                           metaEvent(0x51, {(uint8_t)(mpqn >> 16), (uint8_t)(mpqn >> 8), (uint8_t)mpqn})});
        }
        tracks.push_back(buildTrack(evs, endTick));
    }
    // one track per used melodic/drum channel, song arrangement over 16 bars.
    // A pattern is 4 bars; playlist bar b plays quarter (b%4) of the chosen pattern.
    // GM-ish programs; 808 -> synth bass, electric piano -> EP, multi -> piano
    static const int PROGRAM[NCH] = {0,0,0,0,38,80,89,45,0,0,0,0,38,4,0,0};
    for (int c = 0; c < NCH; c++) {
        if (isAudio(c) || !channelUsed(p, c)) continue;
        int midiCh = isDrum(c) ? 9 : (c < 9 ? c : c + 1); // skip GM drum ch 9
        std::vector<MidiEvent> evs;
        std::string nm = p.ch[c].name;
        evs.push_back({0, 0, metaEvent(0x03, std::vector<uint8_t>(nm.begin(), nm.end()))});
        if (!isDrum(c)) evs.push_back({0, 0, {(uint8_t)(0xC0 | midiCh), (uint8_t)PROGRAM[c]}});
        auto addNote = [&](long long tick, int pitch, int vel, long long lenTicks) {
            pitch = clampi(pitch, 0, 127); vel = clampi(vel, 1, 127);
            evs.push_back({tick, 1, {(uint8_t)(0x90 | midiCh), (uint8_t)pitch, (uint8_t)vel}});
            evs.push_back({tick + std::max<long long>(30, lenTicks), 0,
                           {(uint8_t)(0x80 | midiCh), (uint8_t)pitch, 64}});
        };
        for (int bar = 0; bar < BARS_OUT; bar++) {
            int pat = p.playlist[c][bar];
            if (pat < 0 || pat >= NPAT) continue;
            int quarter = bar % 4;
            if (isDrum(c)) {
                for (int s = quarter * 16; s < quarter * 16 + 16; s++)
                    if (p.ch[c].steps[pat][s])
                        addNote(((long long)bar * 16 + (s % 16)) * STEP_TICKS, drumPitch(c),
                                p.ch[c].stepVel[pat][s], STEP_TICKS / 2);
            }
            for (auto& n : p.notes) {
                if (n.channel != c || n.pattern != pat) continue;
                if (n.start / 16 != quarter) continue;
                int pitch = isDrum(c) ? drumPitch(c) : n.pitch;
                addNote(((long long)bar * 16 + (n.start % 16)) * STEP_TICKS, pitch, n.vel,
                        (long long)std::max(1, n.len) * STEP_TICKS);
            }
        }
        tracks.push_back(buildTrack(evs, endTick));
    }
    std::vector<uint8_t> v;
    putTag(v, "MThd"); put32be(v, 6);
    put16be(v, 1); put16be(v, (uint16_t)tracks.size()); put16be(v, PPQ);
    for (auto& t : tracks) v.insert(v.end(), t.begin(), t.end());
    if (!writeFileBytes(path, v)) return {false, std::string("Could not write MIDI file: ") + path};
    return {true, "Wrote MIDI (" + std::to_string(tracks.size()) + " tracks): " + path};
}

IoResult importMidi(Project& p, const char* path, int channel, int pattern) {
    if (!path) return {false, "No input path given."};
    if (channel < 0 || channel >= NCH) return {false, "Invalid target channel for MIDI import."};
    pattern = clampi(pattern, 0, NPAT - 1);
    std::vector<uint8_t> d;
    if (!readFileBytes(path, d)) return {false, std::string("Could not open file: ") + path};
    if (d.size() < 14 || !tagEq(d.data(), "MThd")) return {false, "Not a Standard MIDI File (missing MThd header)."};
    uint32_t hdrLen = rd32be(&d[4]);
    if (8 + hdrLen > d.size() || hdrLen < 6) return {false, "Corrupt MIDI header."};
    int format = rd16be(&d[8]);
    int ntrks = rd16be(&d[10]);
    int division = rd16be(&d[12]);
    if (format == 2) return {false, "MIDI format 2 files are not supported; convert to format 0 or 1 first."};
    if (division & 0x8000) return {false, "SMPTE-time MIDI files are not supported; convert to PPQ timing first."};
    if (division <= 0) return {false, "Corrupt MIDI file (bad time division)."};
    double ticksPerStep = division / 4.0; // 16th notes
    struct RawNote { long long on, off; int pitch, vel, chan; };
    std::vector<RawNote> raw;
    size_t pos = 8 + hdrLen;
    for (int tr = 0; tr < ntrks && pos + 8 <= d.size(); tr++) {
        uint32_t len = rd32be(&d[pos + 4]);
        bool isTrack = tagEq(&d[pos], "MTrk");
        size_t bodyStart = pos + 8;
        size_t bodyEnd = std::min(d.size(), bodyStart + len);
        pos = bodyStart + len;
        if (!isTrack) continue;
        size_t q = bodyStart;
        long long tick = 0;
        uint8_t running = 0;
        struct Open { long long on; int vel; };
        std::map<std::pair<int, int>, std::vector<Open>> open; // (chan,pitch) -> FIFO
        while (q < bodyEnd) {
            uint32_t delta;
            if (!readVlq(d.data(), bodyEnd, q, delta)) break;
            tick += delta;
            if (q >= bodyEnd) break;
            uint8_t status = d[q];
            if (status & 0x80) { q++; if (status < 0xF0) running = status; }
            else status = running;
            if (status == 0xFF) { // meta
                if (q >= bodyEnd) break;
                q++; uint32_t mlen;
                if (!readVlq(d.data(), bodyEnd, q, mlen)) break;
                q = std::min(bodyEnd, q + mlen);
                running = 0;
            } else if (status == 0xF0 || status == 0xF7) { // sysex
                uint32_t slen;
                if (!readVlq(d.data(), bodyEnd, q, slen)) break;
                q = std::min(bodyEnd, q + slen);
                running = 0;
            } else if (status >= 0x80 && status < 0xF0) {
                int type = status & 0xF0, chan = status & 15;
                int need = (type == 0xC0 || type == 0xD0) ? 1 : 2;
                if (q + need > bodyEnd) break;
                int d1 = d[q] & 127, d2 = need > 1 ? d[q + 1] & 127 : 0;
                q += need;
                bool noteOn = type == 0x90 && d2 > 0;
                bool noteOff = type == 0x80 || (type == 0x90 && d2 == 0);
                if (noteOn) open[{chan, d1}].push_back({tick, d2});
                else if (noteOff) {
                    auto it = open.find({chan, d1});
                    if (it != open.end() && !it->second.empty()) {
                        Open o = it->second.front();
                        it->second.erase(it->second.begin());
                        raw.push_back({o.on, std::max(tick, o.on + 1), d1, o.vel, chan});
                    }
                }
            } else break; // corrupt stream
        }
        for (auto& kv : open)
            for (auto& o : kv.second)
                raw.push_back({o.on, o.on + (long long)llrint(ticksPerStep), kv.first.second, o.vel, kv.first.first});
    }
    bool targetDrum = isDrum(channel);
    std::set<std::tuple<int, int, int, int, int>> seen;
    for (auto& n : p.notes)
        if (n.channel == channel && n.pattern == pattern)
            seen.insert({n.start, n.len, n.pitch, n.vel, channel});
    int imported = 0, skipped = 0;
    for (auto& r : raw) {
        if (r.chan == 9 && !targetDrum) { skipped++; continue; } // GM drums channel
        Note n;
        n.channel = channel; n.pattern = pattern;
        long long step = llrint(r.on / ticksPerStep);
        n.start = (int)((step % STEPS + STEPS) % STEPS); // wrap long songs into the 4-bar pattern
        n.len = clampi((int)llrint((r.off - r.on) / ticksPerStep), 1, STEPS);
        n.pitch = clampi(r.pitch, 0, 127);
        n.vel = clampi(r.vel, 1, 127);
        auto key = std::make_tuple(n.start, n.len, n.pitch, n.vel, channel);
        if (seen.count(key)) { skipped++; continue; } // collapse repeated bars / duplicates
        seen.insert(key);
        p.notes.push_back(n);
        imported++;
    }
    if (!imported)
        return {false, "No notes imported from MIDI file (drum-channel notes are skipped unless the target is a drum channel)."};
    return {true, "Imported " + std::to_string(imported) + " MIDI note(s) into channel " +
                  std::string(p.ch[channel].name) + " pattern " + std::to_string(pattern + 1) +
                  (skipped ? " (" + std::to_string(skipped) + " skipped/duplicate)" : "") + "."};
}

// ================= v3 audio edit operations =================
namespace {
size_t framesOf(const AudioData& a) { return a.lr.size() / 2; }
int srOf(const AudioData& a) { return a.sr > 0 ? a.sr : SR; }
// Linear-interpolated resample to exactly outFrames frames.
std::vector<float> resampleToFrames(const std::vector<float>& in, size_t outFrames) {
    size_t inFrames = in.size() / 2;
    std::vector<float> out(outFrames * 2, 0.0f);
    if (inFrames == 0 || outFrames == 0) return out;
    for (size_t i = 0; i < outFrames; i++) {
        double pos = (double)i * (double)inFrames / (double)outFrames;
        size_t j = std::min((size_t)pos, inFrames - 1);
        size_t j2 = std::min(j + 1, inFrames - 1);
        double fr = pos - (double)(size_t)pos;
        for (int c = 0; c < 2; c++)
            out[i * 2 + c] = (float)(in[j * 2 + c] * (1 - fr) + in[j2 * 2 + c] * fr);
    }
    return out;
}
} // namespace

void reverseAudio(AudioData& a) {
    size_t n = framesOf(a);
    for (size_t i = 0; i < n / 2; i++) {
        size_t j = n - 1 - i;
        std::swap(a.lr[i * 2], a.lr[j * 2]);
        std::swap(a.lr[i * 2 + 1], a.lr[j * 2 + 1]);
    }
}

void normalizeAudio(AudioData& a, float targetDb) {
    float peak = 0;
    for (float s : a.lr) peak = std::max(peak, fabsf(fin(s, 0)));
    if (peak < 1e-9f) return;                    // silence: nothing to scale
    float target = powf(10.0f, clampf(fin(targetDb, -1.0f), -60.0f, 0.0f) / 20.0f);
    float gain = target / peak;
    for (float& s : a.lr) s = fin(s, 0) * gain;
}

void fadeAudio(AudioData& a, bool fadeIn, float seconds) {
    size_t n = framesOf(a);
    if (n == 0 || !(seconds > 0) || !std::isfinite(seconds)) return;
    size_t fade = std::min(n, (size_t)llrint((double)seconds * srOf(a)));
    if (fade == 0) return;
    for (size_t i = 0; i < fade; i++) {
        float g = fade == 1 ? 0.0f : (float)i / (float)(fade - 1);  // 0 -> 1
        size_t idx = fadeIn ? i : (n - fade + i);
        float gain = fadeIn ? g : 1.0f - g;
        a.lr[idx * 2] *= gain;
        a.lr[idx * 2 + 1] *= gain;
    }
}

void trimAudio(AudioData& a, double startSec, double endSec) {
    size_t n = framesOf(a);
    if (n == 0 || !std::isfinite(startSec) || !std::isfinite(endSec)) return;
    double dur = (double)n / srOf(a);
    double s = std::max(0.0, std::min(dur, startSec));
    double e = std::max(0.0, std::min(dur, endSec));
    if (e <= s) return;                          // invalid range: unchanged
    size_t i0 = (size_t)llrint(s * srOf(a));
    size_t i1 = std::min(n, (size_t)llrint(e * srOf(a)));
    if (i1 <= i0) return;
    a.lr.assign(a.lr.begin() + i0 * 2, a.lr.begin() + i1 * 2);
}

void timeStretchAudio(AudioData& a, double factor) {
    size_t n = framesOf(a);
    if (n == 0 || !std::isfinite(factor) || factor <= 0) return;
    factor = std::max(0.1, std::min(8.0, factor));
    size_t outFrames = std::max<size_t>(1, (size_t)llrint((double)n * factor));
    a.lr = resampleToFrames(a.lr, outFrames);    // varispeed: pitch follows
}

void pitchShiftAudio(AudioData& a, int semis) {
    size_t n = framesOf(a);
    if (n < 16 || semis == 0) return;
    semis = clampi(semis, -24, 24);
    double ratio = pow(2.0, semis / 12.0);       // >1 = pitch up
    // 1) Granular overlap-add time-stretch by `ratio` (pitch preserved):
    //    Hann-windowed grains, output hop fixed, input hop scaled.
    size_t grain = std::min<size_t>(2048, n);
    size_t hop = std::max<size_t>(1, grain / 4);
    size_t stretchedFrames = std::max<size_t>(1, (size_t)llrint((double)n * ratio));
    std::vector<float> stretched(stretchedFrames * 2, 0.0f);
    std::vector<float> winSum(stretchedFrames, 0.0f);
    for (size_t outPos = 0; outPos < stretchedFrames; outPos += hop) {
        double inPosD = (double)outPos / ratio;
        size_t inPos = (size_t)llrint(inPosD);
        if (inPos >= n) break;
        for (size_t i = 0; i < grain && outPos + i < stretchedFrames; i++) {
            size_t src = inPos + i;
            if (src >= n) break;
            double w = 0.5 - 0.5 * cos(2 * PI * (double)i / (double)grain);
            stretched[(outPos + i) * 2] += (float)(a.lr[src * 2] * w);
            stretched[(outPos + i) * 2 + 1] += (float)(a.lr[src * 2 + 1] * w);
            winSum[outPos + i] += (float)w;
        }
    }
    for (size_t i = 0; i < stretchedFrames; i++) {
        float inv = winSum[i] > 1e-6f ? 1.0f / winSum[i] : 0.0f;
        stretched[i * 2] *= inv;
        stretched[i * 2 + 1] *= inv;
    }
    // 2) Resample back to the original length: pitch shifts by `ratio`,
    //    duration is restored.
    a.lr = resampleToFrames(stretched, n);
}

} // namespace aurv
