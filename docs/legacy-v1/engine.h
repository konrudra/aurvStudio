// AURV Wave - original audio engine (no third-party code/assets)
// FL Studio-style channel rack/piano roll + Logic Pro-style playlist/mixer,
// inspired by the idea of a portable single-exe DAW. All synthesis is original.
#pragma once
#include <cmath>
#include <cstring>
#include <cstdint>
#include <cstdio>
#include <vector>
#include <algorithm>

namespace wl {
constexpr int SR = 44100;
constexpr int NCH = 8;
constexpr int STEPS = 64;      // 4 bars of 16ths per pattern
constexpr int BARS = 16;       // playlist length
constexpr double PI = 3.141592653589793;

enum Kind { K_KICK=0,K_SNARE,K_HAT,K_CLAP,K_BASS,K_LEAD,K_PAD,K_PLUCK };
struct Note { int channel=4; int start=0; int len=4; int pitch=60; int vel=100; };
struct Channel {
    char name[16]={0}; int kind=0; int wave=0; //0 sine 1 saw 2 square 3 triangle
    float vol=0.8f, pan=0.0f, cutoff=8000.0f; bool mute=false, solo=false;
    bool steps[STEPS]={0}; int stepVel[STEPS]={0};
    Channel(){ for(int i=0;i<STEPS;i++) stepVel[i]=100; }
};
struct Project {
    int bpm=128; Channel ch[NCH]; std::vector<Note> notes;
    bool playlist[NCH][BARS]={0};
    float masterVol=0.85f, reverbMix=0.22f, delayMix=0.18f, delayBeats=0.75f;
    float eqLow=0.0f, eqMid=0.0f, eqHigh=0.0f; // dB -12..+12
    Project(){ initDefault(); }
    void initDefault(){
        bpm=128; notes.clear();
        const char* names[NCH]={"Kick","Snare","Hat","Clap","Bass","Lead","Pad","Pluck"};
        int kinds[NCH]={K_KICK,K_SNARE,K_HAT,K_CLAP,K_BASS,K_LEAD,K_PAD,K_PLUCK};
        int waves[NCH]={0,0,0,0,1,2,1,3};
        float vols[NCH]={0.95f,0.8f,0.55f,0.6f,0.8f,0.55f,0.5f,0.55f};
        float pans[NCH]={0,0,0.15f,-0.15f,0,-0.1f,0.1f,0.2f};
        for(int c=0;c<NCH;c++){ Channel&k=ch[c]; k=Channel(); snprintf(k.name,16,"%s",names[c]);
            k.kind=kinds[c]; k.wave=waves[c]; k.vol=vols[c]; k.pan=pans[c];
            k.cutoff = c==4?900.0f:(c==6?2200.0f:9000.0f);
            for(int b=0;b<BARS;b++) playlist[c][b]=true; }
        // four-on-floor + offbeat hats, snare/clap on 2&4
        for(int s=0;s<STEPS;s++){
            if(s%4==0) ch[0].steps[s]=true;
            if(s%16==4||s%16==12){ ch[1].steps[s]=true; if(s>=32) ch[3].steps[s]=true; }
            if(s%2==0) ch[2].steps[s]=true;
            ch[2].stepVel[s]=(s%4==2)?110:70;
        }
        // Am - F - C - G bass + pad chords + lead melody (A minor)
        int roots[4]={33,29,36,31}; // A1 F1 C2 G1 midi
        int chords[4][3]={{57,60,64},{53,57,60},{48,52,55},{55,59,62}};
        for(int bar=0;bar<4;bar++){
            for(int i=0;i<8;i++) notes.push_back({4,bar*16+i*2,2,roots[bar]+12+(i==7?7:0),105});
            for(int n=0;n<3;n++) notes.push_back({6,bar*16,16,chords[bar][n],72});
        }
        int mel[16]={69,0,72,76, 74,72,69,0, 65,69,72,0, 71,74,79,76};
        for(int i=0;i<16;i++) if(mel[i]) notes.push_back({5,i*4,3,mel[i],100});
        int plk[8]={81,76,72,76,77,72,69,72};
        for(int i=0;i<8;i++) notes.push_back({7,32+i*4,2,plk[i],85});
        // playlist arrangement: intro (no lead/pluck), build, full, break
        for(int b=0;b<BARS;b++){
            playlist[5][b]= b>=4; playlist[7][b]= b>=8;
            playlist[3][b]= b>=4; playlist[6][b]= !(b>=12&&b<14);
            playlist[0][b]= !(b>=12&&b<14); playlist[1][b]= b>=2;
        }
    }
};

struct Biquad{ double b0=1,b1=0,b2=0,a1=0,a2=0,x1=0,x2=0,y1=0,y2=0;
    void set(double B0,double B1,double B2,double A1,double A2){b0=B0;b1=B1;b2=B2;a1=A1;a2=A2;}
    float process(float x){ double y=b0*x+b1*x1+b2*x2-a1*y1-a2*y2; x2=x1;x1=x;y2=y1;y1=y; return (float)y; }
    void reset(){x1=x2=y1=y2=0;}
};
inline void peaking(Biquad&q,double f,double db,double Q=0.9){
    double A=pow(10.0,db/40.0), w=2*PI*f/SR, al=sin(w)/(2*Q), cw=cos(w);
    double a0=1+al/A; q.set((1+al*A)/a0,(-2*cw)/a0,(1-al*A)/a0,(-2*cw)/a0,(1-al/A)/a0); }
inline void lowpass(Biquad&q,double f,double Q=0.707){
    f=std::max(40.0,std::min(18000.0,f)); double w=2*PI*f/SR, al=sin(w)/(2*Q), cw=cos(w);
    double a0=1+al; q.set(((1-cw)/2)/a0,(1-cw)/a0,((1-cw)/2)/a0,(-2*cw)/a0,(1-al)/a0); }

struct Voice{
    bool active=false; int kind=0,channel=0,wave=0,pitch=60;
    double phase=0,phase2=0,freq=440; float vel=1,pan=0,vol=1;
    long age=0,gate=SR/4; bool released=false; uint32_t noise=22222;
    Biquad filt; float cutoff=9000;
    float rnd(){ noise=noise*1664525u+1013904223u; return ((noise>>9)&0x7FFFFF)/4194304.0f-1.0f; }
};
struct Comb{ std::vector<float> buf; size_t idx=0; float damp=0;
    void init(int n){buf.assign(n,0);idx=0;damp=0;}
    float process(float x){ float y=buf[idx]; damp=damp*0.35f+y*0.65f; buf[idx]=x+damp*0.78f; idx=(idx+1)%buf.size(); return y; } };
struct Allpass{ std::vector<float> buf; size_t idx=0;
    void init(int n){buf.assign(n,0);idx=0;}
    float process(float x){ float y=buf[idx]; float out=-x+y; buf[idx]=x+y*0.5f; idx=(idx+1)%buf.size(); return out; } };

struct Engine{
    Project* proj=nullptr; bool playing=false, songMode=true;
    double stepPos=0; long lastStep=-1; long totalStepsPlayed=0;
    Voice voices[128]; float peakL=0,peakR=0; float chanPeak[NCH]={0};
    // FX
    Biquad eqL[3],eqR[3]; float lastEq[3]={99,99,99};
    std::vector<float> delayBufL,delayBufR; size_t delayIdx=0;
    Comb combsL[4],combsR[4]; Allpass apL[2],apR[2];
    Engine(){ delayBufL.assign(SR*2,0); delayBufR.assign(SR*2,0);
        int cl[4]={1557,1617,1491,1422}, cr[4]={1617,1557,1422,1491};
        for(int i=0;i<4;i++){combsL[i].init(cl[i]);combsR[i].init(cr[i]);}
        apL[0].init(556);apL[1].init(441);apR[0].init(441);apR[1].init(556); }
    double samplesPerStep() const { return SR*60.0/proj->bpm/4.0; }
    int currentStep() const { return ((long)floor(stepPos))%STEPS; }
    int currentBar() const { return (int)(((long)floor(stepPos))/16)%BARS; }
    Voice* alloc(){ for(auto&v:voices) if(!v.active) return &v;
        Voice*old=&voices[0]; for(auto&v:voices) if(v.age>old->age) old=&v; return old; }
    void trigger(int channel,int pitch,int vel,int gateSteps){
        Channel&c=proj->ch[channel]; Voice*v=alloc(); *v=Voice();
        v->active=true; v->kind=c.kind; v->channel=channel; v->wave=c.wave; v->pitch=pitch;
        v->freq=440.0*pow(2.0,(pitch-69)/12.0); v->vel=vel/127.0f; v->pan=c.pan; v->vol=c.vol;
        v->cutoff=c.cutoff; v->gate=(long)(gateSteps*samplesPerStep());
        v->noise=12345u+channel*999u+pitch*77u; lowpass(v->filt,c.cutoff,0.9);
    }
    void liveNoteOn(int channel,int pitch,int vel){ trigger(channel,pitch,vel,64); }
    void liveNoteOff(int channel,int pitch){ for(auto&v:voices)
        if(v.active&&v.channel==channel&&v.pitch==pitch) v.released=true; }
    bool audible(int c){ bool anySolo=false; for(auto&k:proj->ch) if(k.solo) anySolo=true;
        return !proj->ch[c].mute && (!anySolo||proj->ch[c].solo); }
    void fireStep(long step){
        int s=(int)(step%STEPS); int bar=(int)((step/16)%BARS);
        for(int c=0;c<NCH;c++){ if(!audible(c)) continue;
            if(songMode && !proj->playlist[c][bar]) continue;
            if(c<4 && proj->ch[c].steps[s]) trigger(c,60,proj->ch[c].stepVel[s],2); }
        for(auto&n:proj->notes){ if(n.start!=s) continue; if(!audible(n.channel)) continue;
            if(songMode && !proj->playlist[n.channel][bar]) continue;
            trigger(n.channel,n.pitch,n.vel,n.len); }
    }
    float osc(Voice&v,double ph){
        double p=ph-floor(ph);
        switch(v.wave){ case 1: return (float)(2*p-1); case 2: return p<0.5f?0.7f:-0.7f;
            case 3: return (float)(p<0.5?4*p-1:3-4*p); default: return (float)sin(2*PI*p); } }
    float voiceSample(Voice&v){
        double t=v.age/(double)SR; float out=0; float env=1;
        bool gateDone = v.released || v.age>v.gate;
        switch(v.kind){
        case K_KICK:{ double f=150*exp(-t*28)+42; v.phase+=f/SR; env=(float)exp(-t*9);
            out=(float)sin(2*PI*v.phase)*env*1.2f; break; }
        case K_SNARE:{ env=(float)exp(-t*22); v.phase+=190.0/SR;
            out=(v.rnd()*0.75f+(float)sin(2*PI*v.phase)*0.35f)*env; break; }
        case K_HAT:{ env=(float)exp(-t*55); float n=v.rnd(); static thread_local float hp=0;
            out=(n-hp)*env*0.6f; hp=n; break; }
        case K_CLAP:{ float burst=0; for(int i=0;i<3;i++){ double bt=t-i*0.012;
                if(bt>=0) burst+=(float)exp(-bt*90); } env=(float)(burst*0.5+exp(-t*18)*0.6);
            out=v.rnd()*env*0.7f; break; }
        default:{
            double det = v.kind==K_PAD?0.004:0.0;
            v.phase+=v.freq/SR; v.phase2+=v.freq*(1+det)/SR;
            float raw=osc(v,v.phase)+(v.kind==K_PAD?osc(v,v.phase2)*0.7f:0);
            double atk=v.kind==K_PAD?0.25:0.004, dec=v.kind==K_PLUCK?0.28:0.12;
            double sus=v.kind==K_PLUCK?0.15:(v.kind==K_PAD?0.8:0.65);
            if(t<atk) env=(float)(t/atk); else if(t<atk+dec) env=(float)(1-(1-sus)*(t-atk)/dec);
            else env=(float)sus;
            if(gateDone){ long relAge=v.age-v.gate; if(v.released) relAge=std::min(relAge,(long)(0.25*SR));
                env*=(float)exp(-std::max(0L,relAge)/(double)SR*(v.kind==K_PAD?6:14)); }
            out=v.filt.process(raw)*env*(v.kind==K_BASS?0.95f:0.6f); break; } }
        v.age++;
        long maxAge = v.kind<4? SR/2 : v.gate+SR;
        if(v.age>maxAge || (gateDone&&env<0.001f&&v.age>SR/20)) v.active=false;
        return out*v.vel*v.vol;
    }
    void updateEq(){ float e[3]={proj->eqLow,proj->eqMid,proj->eqHigh};
        if(e[0]==lastEq[0]&&e[1]==lastEq[1]&&e[2]==lastEq[2]) return;
        for(int i=0;i<3;i++) lastEq[i]=e[i];
        double f[3]={120,1000,7000};
        for(int i=0;i<3;i++){ peaking(eqL[i],f[i],e[i]); peaking(eqR[i],f[i],e[i]); } }
    // interleaved stereo float
    void render(float* out,int frames){
        updateEq();
        double sps=samplesPerStep();
        size_t delaySamples=(size_t)std::max(1.0,std::min((double)SR*2-1,proj->delayBeats*60.0/proj->bpm*SR));
        for(int i=0;i<frames;i++){
            if(playing){ long st=(long)floor(stepPos);
                if(st!=lastStep){ lastStep=st; totalStepsPlayed++; fireStep(st); }
                stepPos+=1.0/sps;
                long loopSteps=songMode? (long)STEPS*4 : STEPS;
                if(stepPos>=loopSteps){ stepPos-=loopSteps; lastStep=-1; } }
            float L=0,R=0;
            for(auto&v:voices){ if(!v.active) continue; float s=voiceSample(v);
                float gl=cosf((v.pan+1)*0.785398f), gr=sinf((v.pan+1)*0.785398f);
                L+=s*gl; R+=s*gr;
                float a=fabsf(s); if(a>chanPeak[v.channel]) chanPeak[v.channel]=a; }
            // delay (ping-pong-ish)
            float dL=delayBufL[(delayIdx+delayBufL.size()-delaySamples)%delayBufL.size()];
            float dR=delayBufR[(delayIdx+delayBufR.size()-delaySamples)%delayBufR.size()];
            delayBufL[delayIdx]=L+dR*0.38f; delayBufR[delayIdx]=R+dL*0.38f;
            delayIdx=(delayIdx+1)%delayBufL.size();
            L+=dL*proj->delayMix; R+=dR*proj->delayMix;
            // reverb send
            float wetL=0,wetR=0; for(int c=0;c<4;c++){ wetL+=combsL[c].process(L*0.25f); wetR+=combsR[c].process(R*0.25f); }
            wetL=apL[1].process(apL[0].process(wetL*0.25f)); wetR=apR[1].process(apR[0].process(wetR*0.25f));
            L+=wetL*proj->reverbMix; R+=wetR*proj->reverbMix;
            for(int b=0;b<3;b++){ L=eqL[b].process(L); R=eqR[b].process(R); }
            L*=proj->masterVol; R*=proj->masterVol;
            L=tanhf(L*1.15f); R=tanhf(R*1.15f); // soft clip
            out[i*2]=L; out[i*2+1]=R;
            if(fabsf(L)>peakL)peakL=fabsf(L); if(fabsf(R)>peakR)peakR=fabsf(R);
        }
        peakL*=0.92f; peakR*=0.92f; for(int c=0;c<NCH;c++) chanPeak[c]*=0.90f;
    }
    void stop(){ playing=false; stepPos=0; lastStep=-1; for(auto&v:voices)v.active=false; }
};

// ---- project save/load (plain text, .aurv) ----
inline bool saveProject(const Project&p,const char*path){
    FILE*f=fopen(path,"w"); if(!f) return false;
    fprintf(f,"AURVWAVE1\nbpm %d\nmaster %f %f %f %f %f %f %f\n",p.bpm,p.masterVol,p.reverbMix,p.delayMix,p.delayBeats,p.eqLow,p.eqMid,p.eqHigh);
    for(int c=0;c<NCH;c++){ const Channel&k=p.ch[c];
        fprintf(f,"chan %d %d %d %f %f %f %d %d %s\n",c,k.kind,k.wave,k.vol,k.pan,k.cutoff,k.mute?1:0,k.solo?1:0,k.name);
        fprintf(f,"steps %d ",c); for(int s=0;s<STEPS;s++) fputc(k.steps[s]?'1':'0',f); fputc('\n',f);
        fprintf(f,"vels %d ",c); for(int s=0;s<STEPS;s++) fprintf(f,"%d%c",k.stepVel[s],s+1<STEPS?',':'\n'); }
    for(int c=0;c<NCH;c++){ fprintf(f,"play %d ",c); for(int b=0;b<BARS;b++) fputc(p.playlist[c][b]?'1':'0',f); fputc('\n',f); }
    for(auto&n:p.notes) fprintf(f,"note %d %d %d %d %d\n",n.channel,n.start,n.len,n.pitch,n.vel);
    fclose(f); return true;
}
inline bool loadProject(Project&p,const char*path){
    FILE*f=fopen(path,"r"); if(!f) return false; char line[4096];
    if(!fgets(line,sizeof line,f)||strncmp(line,"AURVWAVE1",9)){fclose(f);return false;}
    p.notes.clear();
    while(fgets(line,sizeof line,f)){
        if(!strncmp(line,"bpm ",4)) p.bpm=atoi(line+4);
        else if(!strncmp(line,"master ",7)) sscanf(line+7,"%f %f %f %f %f %f %f",&p.masterVol,&p.reverbMix,&p.delayMix,&p.delayBeats,&p.eqLow,&p.eqMid,&p.eqHigh);
        else if(!strncmp(line,"chan ",5)){ int c,kind,wave,mute,solo; float vol,pan,cut; char nm[16]={0};
            if(sscanf(line+5,"%d %d %d %f %f %f %d %d %15s",&c,&kind,&wave,&vol,&pan,&cut,&mute,&solo,nm)>=8&&c>=0&&c<NCH){
                Channel&k=p.ch[c]; k.kind=kind;k.wave=wave;k.vol=vol;k.pan=pan;k.cutoff=cut;k.mute=mute;k.solo=solo;
                if(nm[0]) snprintf(k.name,16,"%s",nm); } }
        else if(!strncmp(line,"steps ",6)){ int c; char bits[128]={0};
            if(sscanf(line+6,"%d %127s",&c,bits)==2&&c>=0&&c<NCH)
                for(int s=0;s<STEPS&&bits[s];s++) p.ch[c].steps[s]=bits[s]=='1'; }
        else if(!strncmp(line,"vels ",5)){ int c; char*ptr=line+5; c=strtol(ptr,&ptr,10);
            if(c>=0&&c<NCH) for(int s=0;s<STEPS;s++){ p.ch[c].stepVel[s]=strtol(ptr,&ptr,10); if(*ptr==',')ptr++; } }
        else if(!strncmp(line,"play ",5)){ int c; char bits[64]={0};
            if(sscanf(line+5,"%d %63s",&c,bits)==2&&c>=0&&c<NCH)
                for(int b=0;b<BARS&&bits[b];b++) p.playlist[c][b]=bits[b]=='1'; }
        else if(!strncmp(line,"note ",5)){ Note n;
            if(sscanf(line+5,"%d %d %d %d %d",&n.channel,&n.start,&n.len,&n.pitch,&n.vel)==5) p.notes.push_back(n); }
    }
    fclose(f); return true;
}
// ---- WAV export (offline render) ----
inline bool exportWav(Project&p,const char*path,bool songMode){
    Engine e; e.proj=&p; e.songMode=songMode; e.playing=true;
    long totalSteps=songMode?(long)STEPS*4:STEPS;
    long frames=(long)(totalSteps*e.samplesPerStep())+SR; // +1s tail
    std::vector<int16_t> data; data.reserve(frames*2);
    std::vector<float> buf(4096*2); long done=0;
    while(done<frames){ int n=(int)std::min<long>(4096,frames-done); e.render(buf.data(),n);
        for(int i=0;i<n*2;i++){ float s=std::max(-1.0f,std::min(1.0f,buf[i])); data.push_back((int16_t)(s*32767)); }
        done+=n; }
    FILE*f=fopen(path,"wb"); if(!f) return false;
    uint32_t dataBytes=(uint32_t)data.size()*2;
    auto w32=[&](uint32_t v){fwrite(&v,4,1,f);}; auto w16=[&](uint16_t v){fwrite(&v,2,1,f);};
    fwrite("RIFF",1,4,f); w32(36+dataBytes); fwrite("WAVEfmt ",1,8,f); w32(16); w16(1); w16(2);
    w32(SR); w32(SR*4); w16(4); w16(16); fwrite("data",1,4,f); w32(dataBytes);
    fwrite(data.data(),2,data.size(),f); fclose(f); return true;
}
} // namespace wl
