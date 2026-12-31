#include "engine.h"
#include <cstdio>
#include <cmath>
int main(){
    wl::Project p; wl::Engine e; e.proj=&p; e.playing=true; e.songMode=true;
    std::vector<float> buf(44100*2); double sumsq=0; float peak=0; long frames=0;
    for(int sec=0;sec<8;sec++){ e.render(buf.data(),44100);
        for(float s:buf){ sumsq+=s*s; if(fabsf(s)>peak)peak=fabsf(s);} frames+=44100; }
    double rms=sqrt(sumsq/(frames*2));
    printf("notes=%zu bpm=%d rms=%.4f peak=%.3f steps=%ld bar=%d\n",p.notes.size(),p.bpm,rms,peak,e.totalStepsPlayed,e.currentBar());
    if(rms<0.01||peak<0.1||peak>1.0){printf("FAIL audio\n");return 1;}
    if(!wl::saveProject(p,"/tmp/test.aurv")){printf("FAIL save\n");return 1;}
    wl::Project q; q.notes.clear(); if(!wl::loadProject(q,"/tmp/test.aurv")){printf("FAIL load\n");return 1;}
    printf("loaded notes=%zu bpm=%d kick0=%d play_lead_bar0=%d\n",q.notes.size(),q.bpm,(int)q.ch[0].steps[0],(int)q.playlist[5][0]);
    if(q.notes.size()!=p.notes.size()||q.bpm!=p.bpm){printf("FAIL roundtrip\n");return 1;}
    if(!wl::exportWav(p,"/tmp/test_export.wav",true)){printf("FAIL wav\n");return 1;}
    FILE*f=fopen("/tmp/test_export.wav","rb"); fseek(f,0,SEEK_END); long sz=ftell(f); fclose(f);
    printf("wav bytes=%ld (expect ~%.1fs)\n",sz,sz/176400.0);
    if(sz<1000000){printf("FAIL wav size\n");return 1;}
    // live synth + midi-style note
    wl::Engine e2; e2.proj=&p; e2.liveNoteOn(5,69,110); e2.render(buf.data(),22050);
    double s2=0; for(float s:buf)s2+=s*s; printf("live rms=%.4f\n",sqrt(s2/88200));
    printf("ALL TESTS PASS\n"); return 0;
}
