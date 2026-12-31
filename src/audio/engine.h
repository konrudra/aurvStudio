// AURVSTUDIO v3 audio engine: sequencer, voices, sampler, audio clips,
// recording capture, arpeggiator, per-step CC, frozen tracks
#pragma once
#include "../core/model.h"
#include "../dsp/effects.h"
namespace aurv {
struct Voice{
    bool active=false; int kind=0,channel=0,wave=0,pitch=60;
    double phase=0,phase2=0,freq=440; float vel=1,pan=0,vol=1;
    long age=0,gate=SR/4; bool released=false; uint32_t noise=22222;
    Biquad filt; float cutoff=9000; float hpPrev=0;
    float lpL=0, lpR=0;  // one-pole state (multi-sampler velocity layer, perc)
    double samplePos=0; // sampler / multi-sampler
    float rnd(){ noise=noise*1664525u+1013904223u; return ((noise>>9)&0x7FFFFF)/4194304.0f-1.0f; }
};
struct Engine{
    Project* proj=nullptr; bool playing=false, songMode=true, recording=false;
    double stepPos=0; long nextStep=0; long totalStepsPlayed=0;
    double songSample=0; // samples since song start (for audio clips)
    Voice voices[160]; float peakL=0,peakR=0; float chanPeak[NCH]={0};
    FxChain fx;
    // v3 per-channel CC state, applied at steps (see Project::CcEvent):
    // cc1 -> cutoff scale, cc7 -> volume scale, cc10 -> absolute pan (-2 = unset)
    float ccCutScale[NCH]={1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1};
    float ccVolScale[NCH]={1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1};
    float ccPanVal[NCH]={-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2,-2};
    uint32_t triggerSeq=0; // varies drum noise seeds hit to hit (deterministic per run)
    void resetCc();
    int cpuPermille=0;
    // recording capture (fed by UI waveIn thread or tests)
    std::vector<float> recBuf; bool recArmedCapture=false; int recStartBar=0;
    double samplesPerStep() const;
    int currentStep() const { return ((long)floor(stepPos))%STEPS; }
    int currentPatternStep() const { return currentStep(); }
    int currentBar() const;
    int patternAt(int channel,int bar) const;
    void trigger(int channel,int pitch,int vel,int gateSteps);
    void liveNoteOn(int channel,int pitch,int vel){ trigger(channel,pitch,vel,64); }
    void liveNoteOff(int channel,int pitch);
    bool audible(int c) const;
    void render(float* out,int frames); // interleaved stereo
    void stop();
    void seekBar(int bar);
    // recording
    void startCapture(int startBar){ recBuf.clear(); recStartBar=startBar; recArmedCapture=true; }
    void feedInput(const float* lr,int frames); // interleaved stereo input
    bool finishCaptureToTake(int audioLane);    // lane 0/1 -> proj->takes[lane]
};
} // namespace aurv
