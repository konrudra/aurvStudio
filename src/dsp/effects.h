// AURVSTUDIO v3 DSP effects chain (original implementations)
#pragma once
#include "../core/model.h"
namespace aurv {
struct Biquad{ double b0=1,b1=0,b2=0,a1=0,a2=0,x1=0,x2=0,y1=0,y2=0;
    void set(double B0,double B1,double B2,double A1,double A2){b0=B0;b1=B1;b2=B2;a1=A1;a2=A2;}
    float process(float x){ double y=b0*x+b1*x1+b2*x2-a1*y1-a2*y2; x2=x1;x1=x;y2=y1;y1=y; return (float)y; }
    void reset(){x1=x2=y1=y2=0;} };
void peaking(Biquad&q,double f,double db,double Q=0.9);
void lowpass(Biquad&q,double f,double Q=0.707);
void highpass(Biquad&q,double f,double Q=0.707);

// Stereo master FX chain. Sends (reverb/delay) are fed separately via processSends.
struct FxChain {
    FxParams* p=nullptr;
    Biquad eqL[3],eqR[3]; float lastEq[3]={99,99,99};
    Biquad filtL,filtR; float lastCut=-1,lastRes=-1;
    // delay + reverb sends
    std::vector<float> delayBufL,delayBufR; size_t delayIdx=0;
    struct Comb{ std::vector<float> buf; size_t idx=0; float damp=0;
        void init(int n){buf.assign(n,0);idx=0;damp=0;}
        float process(float x,float fb){ float y=buf[idx]; damp=damp*0.35f+y*0.65f;
            buf[idx]=x+damp*fb; idx=(idx+1)%buf.size(); return y; } };
    struct Allpass{ std::vector<float> buf; size_t idx=0;
        void init(int n){buf.assign(n,0);idx=0;}
        float process(float x){ float y=buf[idx]; float out=-x+y; buf[idx]=x+y*0.5f;
            idx=(idx+1)%buf.size(); return out; } };
    Comb combsL[4],combsR[4]; Allpass apL[2],apR[2];
    // modulation fx
    std::vector<float> modBufL,modBufR; size_t modIdx=0; double modPhase=0,phasPhase=0;
    struct PhasStage{ float x1=0,y1=0; float process(float x,float a){
        float y=-a*x+x1+a*y1; x1=x; y1=y; return y; } };
    PhasStage phasL[4],phasR[4];
    // dynamics
    float compEnv=0, gateEnv=0, gateGain=1;
    // de-esser (v3): LR-style crossover (cascaded LP/HP biquad pairs, so the
    // bands sum flat), dynamic gain reduction on the HF band only
    Biquad deessHpL[2], deessHpR[2], deessLpL[2], deessLpR[2];
    float deessEnv=0, deessGain=1, lastDeessFreq=-1;
    // pitch shifter (dual delay-line crossfade)
    std::vector<float> pitchBufL,pitchBufR; size_t pitchIdx=0; double pitchPhase=0;
    FxChain();
    void reset();
    // in: dry stereo + send buses; bpm for delay time. Writes wet stereo to L/R refs.
    void process(float&L,float&R,float sendRevL,float sendRevR,float sendDelL,float sendDelR,int bpm);
};
} // namespace aurv
