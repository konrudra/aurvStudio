// AURVSTUDIO v3 AI generator tests (offline rule/statistical models).
#include "ai/ai.h"
#include <cstdio>
int main(){ aurv::Project p; p.clearAll();
  printf("%s\n",aurv::ai::generateSong(p,1,42).c_str());
  printf("notes=%d kicksteps=%d\n",(int)p.notes.size(),(int)p.ch[0].steps[0][0]);
  printf("%s\n%s\n%s\n",aurv::ai::smartQuantize(p,5,0,1).c_str(),aurv::ai::autoMix(p).c_str(),aurv::ai::autoMaster(p).c_str());
  int inScale=0,tot=0; for(auto&n:p.notes){tot++; if(p.inScale(n.pitch))inScale++;}
  printf("inScale %d/%d\n",inScale,tot);
  // v3 channels are written by the generators and survive auto-mix
  int n808=0,nEp=0,percSteps=0;
  for(auto&n:p.notes){ if(n.channel==12)n808++; if(n.channel==13)nEp++; }
  for(int pat=0;pat<aurv::NPAT;pat++)for(int s=0;s<aurv::STEPS;s++)
    if(p.ch[15].steps[pat][s])percSteps++;
  printf("808notes=%d epianonotes=%d percsteps=%d vol808=%.2f volPerc=%.2f\n",
         n808,nEp,percSteps,p.ch[12].vol,p.ch[15].vol);
  bool ok = p.notes.size()>50 && inScale==tot && n808>0 && nEp>0 && percSteps>0
            && p.ch[12].vol>0.3f && p.ch[15].vol>0.2f
            && p.playlist[12][8]==0 && p.playlist[15][8]>=0;
  printf("%s\n", ok?"PASS ai v3":"FAIL ai v3");
  return ok?0:1; }
