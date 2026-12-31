// AURVSTUDIO v3 - core data model (original code, no third-party assets)
// Channel indices 0-11 are identical to AURVWave v2 (.aurv compat);
// v3 appends 12=808, 13=Electric Piano, 14=Multi-Sampler, 15=Percussion.
#pragma once
#include <cmath>
#include <cstring>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <algorithm>

namespace aurv {
constexpr int SR = 44100;
constexpr int NCH = 16;          // v2's 12 + 808, electric piano, multi-sampler, percussion
constexpr int NPAT = 4;          // patterns A-D
constexpr int STEPS = 64;        // 4 bars of 16ths per pattern
constexpr int BARS = 32;         // playlist length
constexpr double PI = 3.141592653589793;

enum Kind { K_KICK=0,K_SNARE,K_HAT,K_CLAP,K_BASS,K_LEAD,K_PAD,K_PLUCK,K_PIANO,K_SAMPLER,
            K_AUDIO,K_AUDIO2,K_808,K_EPIANO,K_MULTI,K_PERC };
inline bool isDrum(int c){ return (c>=0 && c<4) || c==15; }
inline bool isMelodic(int c){ return (c>=4 && c<10) || (c>=12 && c<15); }
inline bool isAudio(int c){ return c==10 || c==11; }

struct Note { int channel=5, pattern=0, start=0, len=4, pitch=60, vel=100; };

struct FxParams {
    float eqLow=0, eqMid=0, eqHigh=0;                 // dB
    float compThresh=-18, compRatio=3, compOn=1;      // dB, ratio
    float limiterCeil=0.95f, limiterOn=1;
    float reverbMix=0.22f, reverbSize=0.7f;
    float delayMix=0.18f, delayBeats=0.75f, delayFb=0.38f;
    float chorusMix=0.0f, chorusRate=0.6f, chorusDepth=0.5f;
    float flangerMix=0.0f, flangerRate=0.25f, flangerFb=0.4f;
    float phaserMix=0.0f, phaserRate=0.4f;
    float distortion=0.0f, saturation=0.15f;
    float widener=0.3f;                                // 0..1 extra width
    float gateThresh=-60, gateOn=0;                    // dB
    float filterCut=16000, filterRes=0.7f, filterOn=0;
    float pitchSemis=0, pitchMix=0;                    // master pitch shifter
    // v3 (appended; existing field order unchanged for compat):
    float deessFreq=6500, deessThresh=-24, deessOn=0;  // de-esser Hz, dB, on/off
};

struct Channel {
    char name[20]={0}; int kind=0, wave=0; //0 sine 1 saw 2 square 3 triangle
    float vol=0.8f, pan=0.0f, cutoff=8000.0f;
    bool mute=false, solo=false, arm=false;
    float sendRev=0.3f, sendDelay=0.2f; int bus=0; //0 master 1 busA 2 busB
    bool steps[NPAT][STEPS]={}; int stepVel[NPAT][STEPS]={};
    Channel(){ for(int p=0;p<NPAT;p++) for(int i=0;i<STEPS;i++) stepVel[p][i]=100; }
};

struct AutoPoint { int target=0; float bar=0, value=0; };
// targets: 0 masterVol 1 reverbMix 2 delayMix 3 filterCut(norm) 4 distortion 5 widener
struct TempoPoint { int bar=0, bpm=128; };

struct AudioData { std::vector<float> lr; int sr=SR; std::string name; // interleaved stereo
    double seconds() const { return sr? (double)(lr.size()/2)/sr : 0; } };
struct Take { AudioData audio; int startBar=0; };
struct AudioClip { int channel=10, bar=0, lenBars=4, take=0; float gain=1, offsetSec=0; };

// v3: arrangement marker and per-step MIDI CC event (also aliased inside
// Project as Project::Marker / Project::CcEvent).
struct Marker { int bar=0; char name[24]={0}; };
struct CcEvent { int channel=0, pattern=0, start=0, cc=1, value=64; };
// CcEvent: start is a pattern step 0..63; pattern -1 = every pattern.
// Engine applies cc 1 (mod -> filter cutoff scale), 7 (volume), 10 (pan)
// at the step; other CC numbers are stored but not rendered.

struct Project {
    using Marker = aurv::Marker;
    using CcEvent = aurv::CcEvent;
    int bpm=128; int timeSigNum=4; int timeSigDen=4;
    float swing=0.0f;                 // 0..0.6
    int scaleRoot=9, scaleMode=1;     // A minor default; mode 0 major 1 minor 2 dorian 3 penta
    Channel ch[NCH]; std::vector<Note> notes;
    int playlist[NCH][BARS];          // -1 off, else pattern index (audio: 0=clip lane on)
    std::vector<AutoPoint> automation;
    std::vector<TempoPoint> tempoMap;
    float masterVol=0.85f, busVol[2]={0.9f,0.9f};
    FxParams fx;
    bool metronome=false; int loopStart=0, loopEnd=16; bool loopOn=false;
    // sampler + audio
    AudioData sampler; int samplerRoot=60;
    std::vector<Take> takes[2]; int compTake[2][BARS];
    std::vector<AudioClip> clips;
    std::string title="Untitled";
    // ---- v3 additions ----
    std::vector<Marker> markers;
    std::vector<CcEvent> cc;
    int arpOn=0, arpMode=0;   // mode: 0 up, 1 down, 2 up-down, 3 random (seeded/deterministic)
    int arpRate=2;            // retrigger every this many steps
    int arpOct=1;             // octave range the arp cycles through (1 = as written)
    bool frozen[NCH]={};      // frozen = muted in engine render; bounce/stem handled in io/UI
    int trackColor[NCH]={-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1}; // -1 = default
    Project(){ initDemo(); }
    void clearAll(){
        notes.clear(); automation.clear(); tempoMap.clear(); clips.clear();
        markers.clear(); cc.clear();
        arpOn=0; arpMode=0; arpRate=2; arpOct=1; timeSigDen=4;
        for(int c=0;c<NCH;c++){ frozen[c]=false; trackColor[c]=-1; }
        for(int i=0;i<2;i++){ takes[i].clear(); for(int b=0;b<BARS;b++) compTake[i][b]=0; }
        sampler=AudioData();
        const char* names[NCH]={"Kick","Snare","Hat","Clap","Bass","Lead","Pad","Pluck","Piano","Sampler",
                                "Audio 1","Audio 2","808","Electric Piano","Multi-Sampler","Percussion"};
        int kinds[NCH]={0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};
        int waves[NCH]={0,0,0,0,1,2,1,3,0,0,0,0,0,0,0,0};
        float vols[NCH]={0.95f,0.8f,0.55f,0.6f,0.8f,0.55f,0.5f,0.55f,0.7f,0.8f,0.9f,0.9f,
                         0.9f,0.65f,0.8f,0.55f};
        for(int c=0;c<NCH;c++){ Channel&k=ch[c]; k=Channel(); snprintf(k.name,20,"%s",names[c]);
            k.kind=kinds[c]; k.wave=waves[c]; k.vol=vols[c];
            k.cutoff = c==4?900.0f:(c==6?2200.0f:(c==12?1500.0f:9000.0f));
            k.sendRev = (c==1||c==5||c==8||c==13)?0.45f:0.2f;
            k.sendDelay = c==5?0.4f:(c==15?0.2f:0.12f);
            for(int b=0;b<BARS;b++) playlist[c][b]=-1; }
        fx=FxParams(); masterVol=0.85f; swing=0; loopStart=0; loopEnd=16; loopOn=false;
    }
    void initDemo(){
        clearAll(); bpm=128; title="AURV Demo - Am F C G";
        for(int c=0;c<10;c++) for(int b=0;b<16;b++) playlist[c][b]=0;
        for(int s=0;s<STEPS;s++){
            if(s%4==0) ch[0].steps[0][s]=true;
            if(s%16==4||s%16==12){ ch[1].steps[0][s]=true; if(s>=32) ch[3].steps[0][s]=true; }
            if(s%2==0) ch[2].steps[0][s]=true;
            ch[2].stepVel[0][s]=(s%4==2)?110:70;
            // pattern B: busier
            if(s%4==0||s==14||s==30) ch[0].steps[1][s]=true;
            if(s%16==4||s%16==12){ ch[1].steps[1][s]=true; ch[3].steps[1][s]=true; }
            ch[2].steps[1][s]=true; ch[2].stepVel[1][s]=(s%4==2)?115:60;
            // v3 percussion: offbeat shaker hits + ghost ticks (vel = brightness)
            if(s%4==2){ ch[15].steps[0][s]=true; ch[15].stepVel[0][s]=95; }
            if(s%16==7||s%16==15){ ch[15].steps[0][s]=true; ch[15].stepVel[0][s]=55; }
            if(s%2==0){ ch[15].steps[1][s]=true;
                         ch[15].stepVel[1][s]=(s%4==2)?110:65; }
        }
        int roots[4]={33,29,36,31};
        int chords[4][3]={{57,60,64},{53,57,60},{48,52,55},{55,59,62}};
        for(int bar=0;bar<4;bar++){
            for(int i=0;i<8;i++) notes.push_back({4,0,bar*16+i*2,2,roots[bar]+12+(i==7?7:0),105});
            for(int n=0;n<3;n++){ notes.push_back({6,0,bar*16,16,chords[bar][n],72});
                                 notes.push_back({8,0,bar*16+n*2,10,chords[bar][n]+12,80}); }
            // v3 808: long pitched sub on the chord root + a fifth pickup
            notes.push_back({12,0,bar*16,14,roots[bar],115});
            notes.push_back({12,0,bar*16+10,5,roots[bar]+7,100});
        }
        int mel[16]={69,0,72,76, 74,72,69,0, 65,69,72,0, 71,74,79,76};
        for(int i=0;i<16;i++) if(mel[i]) notes.push_back({5,0,i*4,3,mel[i],100});
        int plk[8]={81,76,72,76,77,72,69,72};
        for(int i=0;i<8;i++) notes.push_back({7,0,32+i*4,2,plk[i],85});
        for(int b=0;b<16;b++){
            playlist[5][b]= b>=4?0:-1; playlist[7][b]= b>=8?0:-1; playlist[8][b]= b>=2?0:-1;
            playlist[3][b]= b>=4?0:-1; playlist[6][b]= (b>=12&&b<14)?-1:0;
            playlist[0][b]= (b>=12&&b<14)?-1:(b>=8?1:0); playlist[1][b]= b>=2?(b>=8?1:0):-1;
            playlist[2][b]= b>=8?1:0; playlist[9][b]=-1;
            playlist[12][b]= b>=2?0:-1;                 // 808 joins at bar 2
            playlist[15][b]= (b>=12&&b<14)?-1:(b>=8?1:0); // percussion, out in break
            playlist[13][b]=-1; playlist[14][b]=-1;     // epiano/multi: empty in demo
        }
        automation.push_back({0,0,0.8f}); automation.push_back({0,12,0.65f}); automation.push_back({0,14,0.9f});
        tempoMap.push_back({0,128});
    }
    int bpmAtBar(int bar) const { int b=bpm; for(auto&t:tempoMap) if(t.bar<=bar) b=t.bpm; return b; }
    float autoValue(int target,float bar,float fallback) const {
        float v=fallback; const AutoPoint* prev=nullptr; const AutoPoint* next=nullptr;
        for(auto&a:automation){ if(a.target!=target) continue;
            if(a.bar<=bar && (!prev||a.bar>prev->bar)) prev=&a;
            if(a.bar>bar && (!next||a.bar<next->bar)) next=&a; }
        if(prev&&next){ float t=(bar-prev->bar)/(next->bar-prev->bar); v=prev->value+(next->value-prev->value)*t; }
        else if(prev) v=prev->value; else if(next) v=next->value;
        return v;
    }
    bool inScale(int pitch) const {
        static const int scales[4][12]={{1,0,1,0,1,1,0,1,0,1,0,1},{1,0,1,1,0,1,0,1,1,0,1,0},
                                        {1,0,1,1,0,1,0,1,0,1,1,0},{1,0,0,1,0,1,0,1,0,0,1,0}};
        int pc=((pitch-scaleRoot)%12+12)%12; return scales[scaleMode&3][pc];
    }
};

// Templates: 0 demo 1 empty 2 EDM 3 LoFi 4 Piano ballad
inline void applyTemplate(Project&p,int t){
    if(t==0){ p.initDemo(); return; }
    p.clearAll();
    if(t==1){ p.title="Empty Project"; p.bpm=120; return; }
    if(t==2){ p.title="EDM Template"; p.bpm=132;
        for(int c=0;c<9;c++) for(int b=0;b<16;b++) p.playlist[c][b]=0;
        for(int s=0;s<STEPS;s++){ if(s%4==0)p.ch[0].steps[0][s]=true;
            if(s%16==4||s%16==12)p.ch[1].steps[0][s]=true; if(s%4==2)p.ch[2].steps[0][s]=true; }
        int roots[4]={38,38,34,36};
        for(int bar=0;bar<4;bar++) for(int i=0;i<16;i+=2)
            p.notes.push_back({4,0,bar*16+i,2,roots[bar]+12,110});
        p.fx.reverbMix=0.3f; p.fx.delayMix=0.25f; return; }
    if(t==3){ p.title="LoFi Template"; p.bpm=82; p.swing=0.35f;
        for(int c=0;c<9;c++) for(int b=0;b<16;b++) p.playlist[c][b]=0;
        for(int s=0;s<STEPS;s++){ if(s%16==0||s%16==10)p.ch[0].steps[0][s]=true;
            if(s%16==4||s%16==12)p.ch[1].steps[0][s]=true; if(s%2==0)p.ch[2].steps[0][s]=true; }
        int chords[4][4]={{53,57,60,64},{50,53,57,60},{48,52,55,59},{51,55,58,62}};
        for(int bar=0;bar<4;bar++) for(int n=0;n<4;n++)
            p.notes.push_back({8,0,bar*16,15,chords[bar][n],70});
        p.fx.saturation=0.5f; p.fx.filterOn=1; p.fx.filterCut=5200; p.fx.reverbMix=0.35f; return; }
    p.title="Piano Ballad"; p.bpm=72;
    for(int b=0;b<16;b++){ p.playlist[8][b]=0; p.playlist[6][b]=0; }
    int chords[4][3]={{60,64,67},{57,60,64},{53,57,60},{55,59,62}};
    for(int bar=0;bar<4;bar++) for(int n=0;n<3;n++){
        p.notes.push_back({8,0,bar*16+n*4,12,chords[bar][n],85});
        p.notes.push_back({6,0,bar*16,16,chords[bar][n]-12,65}); }
    p.fx.reverbMix=0.45f;
}
} // namespace aurv
