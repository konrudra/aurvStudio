// Offline AI: chord progressions, Markov melody, genre beats, smart quantize, auto mix/master
#include "ai.h"
#include <map>
namespace aurv { namespace ai {
struct Rng{ uint32_t s; explicit Rng(uint32_t seed):s(seed?seed:12345){}
  uint32_t next(){ s^=s<<13; s^=s>>17; s^=s<<5; return s; }
  int range(int n){ return n<=0?0:(int)(next()%(uint32_t)n); }
  float f(){ return (next()>>8)/16777216.0f; } };
static const int* scaleIntervals(int mode,int&n){
  static const int maj[7]={0,2,4,5,7,9,11}, min_[7]={0,2,3,5,7,8,10},
                   dor[7]={0,2,3,5,7,9,10}, pen[5]={0,3,5,7,10};
  if(mode==0){n=7;return maj;} if(mode==2){n=7;return dor;}
  if(mode==3){n=5;return pen;} n=7; return min_; }
static int degreePitch(const Project&p,int degree,int octave){
  int n; const int*iv=scaleIntervals(p.scaleMode,n);
  int oct=degree/n, idx=((degree%n)+n)%n; if(degree<0) oct=(degree-n+1)/n;
  return 12*(octave+1)+p.scaleRoot+iv[idx]+12*oct; }
static void clearChannelPattern(Project&p,int ch,int pat){
  p.notes.erase(std::remove_if(p.notes.begin(),p.notes.end(),
    [&](Note&x){return x.channel==ch&&x.pattern==pat;}),p.notes.end()); }
// Chord progressions as scale degrees (0-based), per style/mode family
static std::vector<int> progression(const Project&p,int style,Rng&r){
  bool major=p.scaleMode==0;
  std::vector<std::vector<int>> opts;
  if(major) opts={{0,4,5,3},{5,3,0,4},{0,5,3,4},{3,4,0,5}};
  else if(style==1) opts={{0,0,5,6},{0,6,5,6},{0,3,5,4}};
  else if(style==2) opts={{1,4,0,5},{3,6,0,4},{0,3,5,4}};
  else if(style==3) opts={{0,5,3,6},{0,4,5,3},{5,6,0,0}};
  else opts={{0,5,2,6},{0,6,5,6},{0,3,5,4},{5,2,6,0}};
  return opts[r.range((int)opts.size())];
}
std::string generateChords(Project&p,int pattern,int style,uint32_t seed){
  Rng r(seed); auto prog=progression(p,style,r);
  clearChannelPattern(p,6,pattern); clearChannelPattern(p,8,pattern);
  clearChannelPattern(p,13,pattern);
  for(int bar=0;bar<4;bar++){ int deg=prog[bar];
    for(int k=0;k<3;k++){ int pitch=degreePitch(p,deg+2*k,3);
      p.notes.push_back({6,pattern,bar*16,16,pitch,68});
      if(style!=1) p.notes.push_back({8,pattern,bar*16+k*2,12,pitch+12,78});
      // v3 electric piano doubles the chord, softer and slightly behind
      p.notes.push_back({13,pattern,bar*16+1+k*2,13,pitch+12,58}); }
    if(style==2) p.notes.push_back({8,pattern,bar*16,15,degreePitch(p,deg+6,4),62}); }
  for(int b=0;b<16;b++){ if(p.playlist[6][b]<0)p.playlist[6][b]=pattern;
                         if(p.playlist[8][b]<0)p.playlist[8][b]=pattern;
                         if(p.playlist[13][b]<0)p.playlist[13][b]=pattern; }
  char buf[128]; snprintf(buf,128,"AI chords: progression degrees %d-%d-%d-%d in scale",
    prog[0]+1,prog[1]+1,prog[2]+1,prog[3]+1); return buf;
}
std::string generateBassline(Project&p,int pattern,int style,uint32_t seed){
  Rng r(seed+77); auto prog=progression(p,style,r);
  clearChannelPattern(p,4,pattern); clearChannelPattern(p,12,pattern);
  int stepEvery=style==2?4:2;
  for(int bar=0;bar<4;bar++){ for(int s=0;s<16;s+=stepEvery){
      int deg=prog[bar]+(s==14?4:(s==8&&r.f()<0.4f?2:0));
      p.notes.push_back({4,pattern,bar*16+s,stepEvery,degreePitch(p,deg,1)+12,105}); }
    // v3 808: long sub on the root, one octave under the bass, + fifth pickup
    p.notes.push_back({12,pattern,bar*16,14,degreePitch(p,prog[bar],1),112});
    if(style!=2) p.notes.push_back({12,pattern,bar*16+10,5,
                                    degreePitch(p,prog[bar]+4,1),96}); }
  for(int b=0;b<16;b++){ if(p.playlist[4][b]<0)p.playlist[4][b]=pattern;
                         if(p.playlist[12][b]<0)p.playlist[12][b]=pattern; }
  return "AI bassline + 808 follow chord roots";
}
std::string generateMelody(Project&p,int channel,int pattern,int style,uint32_t seed){
  Rng r(seed+131); clearChannelPattern(p,channel,pattern);
  // Markov walk over scale degrees with motif repetition
  int deg=7; std::vector<std::pair<int,int>> motif;
  float density=style==1?0.75f:(style==2?0.45f:0.6f);
  for(int bar=0;bar<4;bar++){
    bool repeat=(bar==2&&!motif.empty());
    int mi=0;
    for(int s=0;s<16;s+=2){
      if(repeat){ if(mi<(int)motif.size()&&motif[mi].first==s){
          p.notes.push_back({channel,pattern,bar*16+s,3,
            degreePitch(p,motif[mi].second,4),92}); mi++; } continue; }
      if(r.f()>density) continue;
      int move=r.range(5)-2; if(r.f()<0.15f)move+= (r.f()<0.5f?-3:3);
      deg=std::max(2,std::min(14,deg+move));
      if(bar==0) motif.push_back({s,deg});
      int len=r.f()<0.25f?4:2;
      p.notes.push_back({channel,pattern,bar*16+s,len,degreePitch(p,deg,4),
        82+r.range(30)}); } }
  for(int b=0;b<16;b++) if(p.playlist[channel][b]<0)p.playlist[channel][b]=pattern;
  return "AI melody: scale Markov walk + motif repeat in bar 3";
}
std::string generateBeat(Project&p,int pattern,int style,uint32_t seed){
  Rng r(seed+9);
  for(int c=0;c<NCH;c++) if(isDrum(c)) for(int s=0;s<STEPS;s++){
    p.ch[c].steps[pattern][s]=false; p.ch[c].stepVel[pattern][s]=100; }
  for(int bar=0;bar<4;bar++){ int o=bar*16;
    if(style==1){ for(int s=0;s<16;s+=4)p.ch[0].steps[pattern][o+s]=true;
      p.ch[1].steps[pattern][o+4]=p.ch[1].steps[pattern][o+12]=true;
      for(int s=2;s<16;s+=4){p.ch[2].steps[pattern][o+s]=true;p.ch[2].stepVel[pattern][o+s]=115;}
      if(bar==3)p.ch[0].steps[pattern][o+14]=true; }
    else if(style==2){ p.ch[0].steps[pattern][o]=true; p.ch[0].steps[pattern][o+10]=true;
      if(r.f()<0.5f)p.ch[0].steps[pattern][o+7]=true;
      p.ch[1].steps[pattern][o+4]=p.ch[1].steps[pattern][o+12]=true;
      for(int s=0;s<16;s+=2){p.ch[2].steps[pattern][o+s]=true;
        p.ch[2].stepVel[pattern][o+s]=(s%4==0?80:55);} p.swing=std::max(p.swing,0.3f); }
    else if(style==3){ p.ch[0].steps[pattern][o]=true; p.ch[0].steps[pattern][o+8]=true;
      p.ch[3].steps[pattern][o+8]=true;
      for(int s=0;s<16;s+=4)p.ch[2].steps[pattern][o+s]=true; }
    else { p.ch[0].steps[pattern][o]=p.ch[0].steps[pattern][o+8]=true;
      if(r.f()<0.6f)p.ch[0].steps[pattern][o+10]=true;
      p.ch[1].steps[pattern][o+4]=p.ch[1].steps[pattern][o+12]=true;
      for(int s=0;s<16;s+=2){p.ch[2].steps[pattern][o+s]=true;
        p.ch[2].stepVel[pattern][o+s]=(s%4==2?110:70);}
      if(bar>=2)p.ch[3].steps[pattern][o+12]=true; }
    // v3 percussion layer on top of every style (velocity = brightness)
    if(style==3){ for(int s=0;s<16;s+=8){ p.ch[15].steps[pattern][o+s]=true;
        p.ch[15].stepVel[pattern][o+s]=60; } }
    else { for(int s=2;s<16;s+=4){ p.ch[15].steps[pattern][o+s]=true;
        p.ch[15].stepVel[pattern][o+s]=style==1?110:90; }
      p.ch[15].steps[pattern][o+15]=true; p.ch[15].stepVel[pattern][o+15]=55; } }
  for(int c=0;c<NCH;c++) if(isDrum(c))
    for(int b=0;b<16;b++) if(p.playlist[c][b]<0)p.playlist[c][b]=pattern;
  const char* names[4]={"pop","EDM","lofi","cinematic"};
  return std::string("AI beat: ")+names[style&3]+" groove";
}
std::string smartQuantize(Project&p,int channel,int pattern,float strength){
  int moved=0,snapped=0;
  for(auto&n:p.notes){ if(n.channel!=channel||n.pattern!=pattern)continue;
    int grid=(n.start/2)*2; int ns=n.start+(int)roundf((grid-n.start)*strength);
    if(ns!=n.start){n.start=std::max(0,std::min(STEPS-1,ns));moved++;}
    if(!p.inScale(n.pitch)){ for(int d=1;d<6;d++){
        if(p.inScale(n.pitch+d)){n.pitch+=d;snapped++;break;}
        if(p.inScale(n.pitch-d)){n.pitch-=d;snapped++;break;} } } }
  char buf[128]; snprintf(buf,128,"Smart quantize: %d notes timed, %d snapped to scale",moved,snapped);
  return buf;
}
std::string autoMix(Project&p){
  // activity = steps + notes; role-based target levels, pan spread, sends by role
  int act[NCH]={0};
  for(int c=0;c<NCH;c++){ for(int pat=0;pat<NPAT;pat++)for(int s=0;s<STEPS;s++)
      if(p.ch[c].steps[pat][s])act[c]++; }
  for(auto&n:p.notes) if(n.channel>=0&&n.channel<NCH) act[n.channel]+=2;
  float target[NCH]={0.95f,0.8f,0.5f,0.55f,0.8f,0.6f,0.48f,0.5f,0.65f,0.75f,0.9f,0.9f,
                     0.9f,0.6f,0.75f,0.5f};
  float pans[NCH]={0,0,0.18f,-0.18f,0,-0.12f,0.12f,0.22f,-0.08f,0.08f,0,0,
                   0,-0.05f,0.05f,0.25f};
  int changed=0;
  for(int c=0;c<NCH;c++){ if(act[c]==0&&!isAudio(c)) continue;
    float density=std::min(1.0f,act[c]/160.0f);
    p.ch[c].vol=target[c]*(1.05f-0.25f*density); p.ch[c].pan=pans[c];
    p.ch[c].sendRev=(c==1||c==5||c==6||c==8||c==13)?0.45f:0.15f;
    p.ch[c].sendDelay=(c==5||c==7)?0.35f:0.08f;
    p.ch[c].bus=(c==6||c==8||c==13)?1:0; changed++; }
  char buf[160]; snprintf(buf,160,"Auto-mix: balanced %d active channels (kick/bass center, hats/pluck wide, pad/piano to Bus A)",changed);
  return buf;
}
std::string autoMaster(Project&p){
  int notes=(int)p.notes.size(); int drumHits=0;
  for(int c=0;c<NCH;c++)if(isDrum(c))for(int pat=0;pat<NPAT;pat++)for(int s=0;s<STEPS;s++)
    if(p.ch[c].steps[pat][s])drumHits++;
  float density=std::min(1.0f,(notes+drumHits)/400.0f);
  FxParams&f=p.fx;
  f.eqLow=density>0.6f?1.0f:2.0f; f.eqMid=-1.0f; f.eqHigh=2.5f;
  f.compOn=1; f.compThresh=-14-6*density; f.compRatio=2.5f+1.5f*density;
  f.limiterOn=1; f.limiterCeil=0.96f;
  f.reverbMix=std::max(f.reverbMix,0.18f); f.widener=std::max(f.widener,0.35f);
  f.saturation=std::max(f.saturation,0.2f); p.masterVol=0.9f;
  char buf[192]; snprintf(buf,192,"Auto-master: density %.0f%% -> EQ +%.0f/-1/+2.5dB, comp %.0fdB/%.1f:1, limiter 0.96, width %.0f%%",
    density*100,f.eqLow,f.compThresh,f.compRatio,f.widener*100);
  return buf;
}
std::string generateSong(Project&p,int style,uint32_t seed){
  generateBeat(p,0,style,seed); generateBeat(p,1,style,seed+5);
  generateChords(p,0,style,seed); generateBassline(p,0,style,seed);
  generateMelody(p,5,0,style,seed); generateMelody(p,7,1,style,seed+21);
  // arrangement: intro / build / full / break / full (audio lanes untouched,
  // multi-sampler left off: it needs a loaded sample)
  for(int c=0;c<NCH;c++){ if(isAudio(c)||c==14) continue;
    for(int b=0;b<16;b++){
      int pat=(b>=8&&(isDrum(c)||c==7))?1:0; bool on=true;
      if(b<2&&(c==5||c==7||c==12))on=false; if(b<4&&c==3)on=false;
      if(b>=12&&b<14&&(c==0||c==1||c==15))on=false;
      p.playlist[c][b]=on?pat:-1; } }
  autoMix(p);
  return "AI song generated: beat+percussion+chords+epiano+bass+808+melody, 16-bar arrangement, auto-mixed";
}
}} // namespace aurv::ai
