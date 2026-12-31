// AURV Wave (AURVWave) - original native C++ DAW for Windows
// FL Studio-style channel rack + piano roll, Logic Pro-style playlist + mixer,
// portable single-exe idea. No third-party code, samples or assets.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <commdlg.h>
#include <shellapi.h>
#include <thread>
#include <atomic>
#include <string>
#include "engine.h"
using namespace wl;

static Project g_proj; static Engine g_eng;
static CRITICAL_SECTION g_lock;
static HWND g_hwnd=nullptr; static int g_view=0; //0 rack 1 piano 2 playlist 3 mixer
static int g_selChan=5; static int g_pianoTop=84; static int g_octave=4;
static bool g_recording=false; static std::string g_status="Ready - demo song loaded. Space = Play";
static std::string g_midiName="MIDI: none found (computer keys A-K play notes)";
static HMIDIIN g_midi=nullptr;
static std::atomic<bool> g_audioRun{false};
struct Rect{int x,y,w,h; bool hit(int mx,int my)const{return mx>=x&&mx<x+w&&my>=y&&my<y+h;}};
struct Btn{Rect r; const char* label; int id;};
static std::vector<Btn> g_btns;
enum {B_PLAY=1,B_STOP,B_BPM_D,B_BPM_U,B_MODE,B_REC,B_SAVE,B_LOAD,B_EXPORT,B_NEW,
      B_TAB0,B_TAB1,B_TAB2,B_TAB3,B_CHAN0=20}; // B_CHAN0+0..7 piano channel select

static void setStatus(const std::string&s){ g_status=s; if(g_hwnd) InvalidateRect(g_hwnd,nullptr,FALSE); }

// ---------- audio output (waveOut) ----------
static void audioThread(){
    WAVEFORMATEX fmt={}; fmt.wFormatTag=WAVE_FORMAT_PCM; fmt.nChannels=2;
    fmt.nSamplesPerSec=SR; fmt.wBitsPerSample=16; fmt.nBlockAlign=4; fmt.nAvgBytesPerSec=SR*4;
    HWAVEOUT out=nullptr;
    if(waveOutOpen(&out,WAVE_MAPPER,&fmt,0,0,CALLBACK_NULL)!=MMSYSERR_NOERROR){
        setStatus("Audio device could not open - editing/export still work"); return; }
    const int FR=1024,NB=4; static int16_t bufs[NB][FR*2]; WAVEHDR hdr[NB]={};
    for(int i=0;i<NB;i++){ hdr[i].lpData=(LPSTR)bufs[i]; hdr[i].dwBufferLength=FR*4;
        waveOutPrepareHeader(out,&hdr[i],sizeof(WAVEHDR)); hdr[i].dwFlags|=WHDR_DONE; }
    std::vector<float> tmp(FR*2); int cur=0;
    while(g_audioRun){
        WAVEHDR&h=hdr[cur];
        if(!(h.dwFlags&WHDR_DONE)){ Sleep(2); continue; }
        EnterCriticalSection(&g_lock); g_eng.render(tmp.data(),FR); LeaveCriticalSection(&g_lock);
        for(int i=0;i<FR*2;i++){ float s=tmp[i]; if(s>1)s=1; if(s<-1)s=-1; bufs[cur][i]=(int16_t)(s*32767); }
        h.dwFlags&=~WHDR_DONE; waveOutWrite(out,&h,sizeof(WAVEHDR)); cur=(cur+1)%NB;
    }
    waveOutReset(out); for(int i=0;i<NB;i++) waveOutUnprepareHeader(out,&hdr[i],sizeof(WAVEHDR));
    waveOutClose(out);
}
// ---------- MIDI keyboard input ----------
static void CALLBACK midiCb(HMIDIIN,UINT msg,DWORD_PTR,DWORD_PTR p1,DWORD_PTR){
    if(msg!=MIM_DATA) return; int status=p1&0xFF, note=(p1>>8)&0xFF, vel=(p1>>16)&0xFF;
    EnterCriticalSection(&g_lock);
    if((status&0xF0)==0x90&&vel>0){ g_eng.liveNoteOn(g_selChan<4?5:g_selChan,note,vel);
        if(g_recording&&g_eng.playing){ int s=g_eng.currentStep();
            g_proj.notes.push_back({g_selChan<4?5:g_selChan,s,4,note,vel}); } }
    else if((status&0xF0)==0x80||((status&0xF0)==0x90&&vel==0))
        g_eng.liveNoteOff(g_selChan<4?5:g_selChan,note);
    LeaveCriticalSection(&g_lock);
}
static void initMidi(){
    if(midiInGetNumDevs()==0) return; MIDIINCAPS caps={};
    midiInGetDevCaps(0,&caps,sizeof caps);
    if(midiInOpen(&g_midi,0,(DWORD_PTR)midiCb,0,CALLBACK_FUNCTION)==MMSYSERR_NOERROR){
        midiInStart(g_midi); g_midiName=std::string("MIDI: ")+caps.szPname; }
}
// ---------- file dialogs ----------
static bool pickFile(bool save,const char*filter,const char*defExt,char*out,int outLen){
    OPENFILENAMEA ofn={}; ofn.lStructSize=sizeof ofn; ofn.hwndOwner=g_hwnd;
    ofn.lpstrFilter=filter; ofn.lpstrFile=out; ofn.nMaxFile=outLen; ofn.lpstrDefExt=defExt;
    ofn.Flags=OFN_PATHMUSTEXIST|(save?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
    out[0]=0; return save?GetSaveFileNameA(&ofn)!=0:GetOpenFileNameA(&ofn)!=0;
}
static void doSave(){ char path[MAX_PATH]={0};
    if(pickFile(true,"AURV Wave Project\0*.aurv\0All Files\0*.*\0","aurv",path,MAX_PATH)){
        EnterCriticalSection(&g_lock); bool ok=saveProject(g_proj,path); LeaveCriticalSection(&g_lock);
        setStatus(ok?std::string("Saved ")+path:"Save failed"); } }
static void doLoad(const char*preset=nullptr){ char path[MAX_PATH]={0};
    if(preset) lstrcpynA(path,preset,MAX_PATH);
    else if(!pickFile(false,"AURV Wave Project\0*.aurv\0All Files\0*.*\0","aurv",path,MAX_PATH)) return;
    EnterCriticalSection(&g_lock); bool ok=loadProject(g_proj,path); g_eng.stop(); LeaveCriticalSection(&g_lock);
    setStatus(ok?std::string("Loaded ")+path:"Load failed - not an AURV Wave project"); }
static void doExport(){ char path[MAX_PATH]={0};
    if(pickFile(true,"WAV Audio\0*.wav\0All Files\0*.*\0","wav",path,MAX_PATH)){
        setStatus("Exporting WAV...");
        std::thread([p=std::string(path)]{ Project copy; EnterCriticalSection(&g_lock);
            copy=g_proj; bool song=g_eng.songMode; LeaveCriticalSection(&g_lock);
            bool ok=exportWav(copy,p.c_str(),song);
            setStatus(ok?"Exported WAV: "+p:"WAV export failed"); }).detach(); } }

// ---------- drawing helpers ----------
static void fill(HDC dc,Rect r,COLORREF c){ HBRUSH b=CreateSolidBrush(c); RECT rc={r.x,r.y,r.x+r.w,r.y+r.h};
    FillRect(dc,&rc,b); DeleteObject(b); }
static void frame(HDC dc,Rect r,COLORREF c){ HPEN p=CreatePen(PS_SOLID,1,c); HGDIOBJ o=SelectObject(dc,p);
    SelectObject(dc,GetStockObject(NULL_BRUSH)); Rectangle(dc,r.x,r.y,r.x+r.w,r.y+r.h);
    SelectObject(dc,o); DeleteObject(p); }
static void text(HDC dc,int x,int y,const std::string&s,COLORREF c=RGB(230,232,238),int size=14,bool bold=false){
    HFONT f=CreateFontA(-size,0,0,0,bold?FW_BOLD:FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,"Segoe UI");
    HGDIOBJ o=SelectObject(dc,f); SetBkMode(dc,TRANSPARENT); SetTextColor(dc,c);
    TextOutA(dc,x,y,s.c_str(),(int)s.size()); SelectObject(dc,o); DeleteObject(f); }
static const COLORREF BG=RGB(24,26,32),PANEL=RGB(34,37,46),PANEL2=RGB(42,46,58),
    ACCENT=RGB(255,138,42),GREEN=RGB(64,200,120),CYAN=RGB(70,190,230),DIM=RGB(150,155,170);
static COLORREF chanColor(int c){ static COLORREF cols[NCH]={RGB(255,90,80),RGB(255,180,60),RGB(240,230,120),
    RGB(255,120,200),RGB(90,200,255),RGB(120,255,170),RGB(170,140,255),RGB(255,150,90)}; return cols[c]; }
static void button(HDC dc,Btn b,bool active=false){
    fill(dc,b.r,active?ACCENT:PANEL2); frame(dc,b.r,RGB(70,76,92));
    text(dc,b.r.x+8,b.r.y+6,b.label,active?RGB(20,20,20):RGB(230,232,238),13,true); }

static void drawTransport(HDC dc,int W){
    fill(dc,{0,0,W,54},RGB(18,19,24));
    text(dc,12,8,"AURV Wave",ACCENT,22,true); text(dc,12,33,"AURVWave Studio",DIM,11);
    g_btns.clear();
    auto add=[&](int x,int w,const char*l,int id){ g_btns.push_back({{x,12,w,30},l,id}); };
    add(150,74,g_eng.playing?"Pause":"Play",B_PLAY); add(230,58,"Stop",B_STOP);
    add(300,30,"-",B_BPM_D); add(392,30,"+",B_BPM_U);
    add(434,104,g_eng.songMode?"SONG mode":"PATTERN",B_MODE);
    add(546,64,g_recording?"REC on":"Record",B_REC);
    add(618,58,"Save",B_SAVE); add(682,58,"Open",B_LOAD);
    add(746,92,"Export WAV",B_EXPORT); add(844,58,"New",B_NEW);
    for(auto&b:g_btns) button(dc,b,(b.id==B_PLAY&&g_eng.playing)||(b.id==B_REC&&g_recording));
    char buf[64]; snprintf(buf,64,"%d BPM",g_proj.bpm); text(dc,334,18,buf,RGB(255,255,255),15,true);
    // master meter
    int mx=W-190; fill(dc,{mx,14,170,10},RGB(50,54,66)); fill(dc,{mx,14,(int)(170*std::min(1.0f,g_eng.peakL)),10},GREEN);
    fill(dc,{mx,28,170,10},RGB(50,54,66)); fill(dc,{mx,28,(int)(170*std::min(1.0f,g_eng.peakR)),10},GREEN);
    const char* tabs[4]={"Channel Rack","Piano Roll","Playlist","Mixer (X)"};
    for(int i=0;i<4;i++){ Btn b={{12+i*150,60,142,28},tabs[i],B_TAB0+i}; g_btns.push_back(b); button(dc,b,g_view==i); }
    text(dc,630,66,g_midiName,DIM,12);
}

// ---------- views ----------
static int contentY(){ return 96; }
static void drawRack(HDC dc,int W,int H){
    text(dc,12,contentY(),"Step Sequencer / Channel Rack  -  click steps, right-click = accent velocity",DIM,13);
    int x0=210,y0=contentY()+30,rowH=52; int sw=std::max(10,(W-x0-16)/STEPS);
    int cur=g_eng.currentStep();
    for(int c=0;c<NCH;c++){ int y=y0+c*rowH; Channel&k=g_proj.ch[c];
        fill(dc,{12,y,186,rowH-6},PANEL); fill(dc,{12,y,5,rowH-6},chanColor(c));
        text(dc,24,y+4,k.name,RGB(255,255,255),15,true);
        char b[64]; snprintf(b,64,"%s  vol %.0f%%",k.mute?"MUTED":"",k.vol*100); text(dc,24,y+25,b,DIM,11);
        int pk=(int)(70*std::min(1.0f,g_eng.chanPeak[c])); fill(dc,{120,y+8,pk,6},GREEN);
        for(int s=0;s<STEPS;s++){ int x=x0+s*sw;
            COLORREF col=k.steps[s]?chanColor(c):(s/16%2?RGB(46,50,62):RGB(38,41,52));
            if(g_eng.playing&&s==cur) col=k.steps[s]?RGB(255,255,255):RGB(90,96,115);
            fill(dc,{x+1,y+4,sw-2,rowH-14},col);
            if(s%16==0) frame(dc,{x+1,y+4,sw-2,rowH-14},RGB(90,96,115)); } }
    text(dc,12,y0+NCH*rowH+8,"Drums are synthesized (no samples). Bass/Lead/Pad/Pluck play from the Piano Roll.",DIM,12);
}
static bool isBlack(int pitch){ int n=pitch%12; return n==1||n==3||n==6||n==8||n==10; }
static void drawPiano(HDC dc,int W,int H){
    const char* names[4]={"Bass","Lead","Pad","Pluck"};
    for(int i=0;i<4;i++){ Btn b={{12+i*110,contentY(),102,26},names[i],B_CHAN0+i};
        g_btns.push_back(b); button(dc,b,g_selChan==4+i); }
    text(dc,470,contentY()+4,"Click grid = add/remove note | wheel = scroll pitch | keys A-K play",DIM,12);
    int x0=86,y0=contentY()+36; int sw=std::max(10,(W-x0-14)/STEPS);
    int rows=36; int rh=std::max(11,(H-y0-46)/rows); int cur=g_eng.currentStep();
    for(int r=0;r<rows;r++){ int pitch=g_pianoTop-r; int y=y0+r*rh;
        fill(dc,{12,y,70,rh-1},isBlack(pitch)?RGB(28,28,34):RGB(225,226,230));
        if(pitch%12==0){ char b[16]; snprintf(b,16,"C%d",pitch/12-1);
            text(dc,16,y,b,isBlack(pitch)?RGB(200,200,200):RGB(40,40,40),10,true); }
        for(int s=0;s<STEPS;s++){ int x=x0+s*sw;
            COLORREF col=isBlack(pitch)?RGB(30,32,40):RGB(40,43,54);
            if(s/16%2) col=isBlack(pitch)?RGB(34,36,46):RGB(45,48,60);
            if(g_eng.playing&&s==cur) col=RGB(80,86,104);
            fill(dc,{x+1,y,sw-1,rh-1},col); } }
    for(auto&n:g_proj.notes){ if(n.channel!=g_selChan) continue;
        int r=g_pianoTop-n.pitch; if(r<0||r>=rows) continue;
        fill(dc,{x0+n.start*sw+1,y0+r*rh+1,n.len*sw-2,rh-3},chanColor(n.channel));
        frame(dc,{x0+n.start*sw+1,y0+r*rh+1,n.len*sw-2,rh-3},RGB(255,255,255)); }
}
static void drawPlaylist(HDC dc,int W,int H){
    text(dc,12,contentY(),"Playlist / Timeline (Song mode) - click a bar to enable/disable that channel clip",DIM,13);
    int x0=170,y0=contentY()+34,rowH=50; int bw=std::max(34,(W-x0-16)/BARS); int curBar=g_eng.currentBar();
    for(int b=0;b<BARS;b++){ char t[8]; snprintf(t,8,"%d",b+1);
        text(dc,x0+b*bw+bw/2-4,y0-20,t,(g_eng.playing&&b==curBar)?ACCENT:DIM,12,true); }
    for(int c=0;c<NCH;c++){ int y=y0+c*rowH;
        fill(dc,{12,y,146,rowH-6},PANEL); fill(dc,{12,y,5,rowH-6},chanColor(c));
        text(dc,24,y+12,g_proj.ch[c].name,RGB(255,255,255),15,true);
        for(int b=0;b<BARS;b++){ int x=x0+b*bw; bool on=g_proj.playlist[c][b];
            fill(dc,{x+2,y+3,bw-4,rowH-12},on?chanColor(c):RGB(38,41,52));
            if(on) text(dc,x+8,y+14,g_proj.ch[c].name,RGB(20,20,20),11,true);
            if(g_eng.playing&&b==curBar) frame(dc,{x+2,y+3,bw-4,rowH-12},RGB(255,255,255)); } }
}
struct Slider{Rect track; float* val; float lo,hi; const char* label; int fmt;}; // fmt 0 pct 1 db
static std::vector<Slider> g_sliders;
static void drawSlider(HDC dc,Slider s,bool vertical){
    fill(dc,s.track,RGB(50,54,66));
    float t=(*s.val-s.lo)/(s.hi-s.lo); if(t<0)t=0; if(t>1)t=1;
    if(vertical) fill(dc,{s.track.x,s.track.y+(int)(s.track.h*(1-t)),s.track.w,(int)(s.track.h*t)},ACCENT);
    else fill(dc,{s.track.x,s.track.y,(int)(s.track.w*t),s.track.h},ACCENT);
    char b[64]; if(s.fmt==1) snprintf(b,64,"%s %+.0fdB",s.label,*s.val);
    else snprintf(b,64,"%s %.0f%%",s.label,t*100);
    text(dc,s.track.x-4,s.track.y+s.track.h+4,b,DIM,11);
}
static void drawMixer(HDC dc,int W,int H){
    text(dc,12,contentY(),"Mixer - drag volume/pan, click M/S. Master FX on the right.",DIM,13);
    g_sliders.clear(); int y0=contentY()+36; int stripW=104;
    for(int c=0;c<NCH;c++){ int x=14+c*stripW; Channel&k=g_proj.ch[c];
        fill(dc,{x,y0,stripW-10,H-y0-52},PANEL); fill(dc,{x,y0,stripW-10,5},chanColor(c));
        text(dc,x+8,y0+10,k.name,RGB(255,255,255),14,true);
        int pk=(int)(190*std::min(1.0f,g_eng.chanPeak[c]));
        fill(dc,{x+70,y0+34+(190-pk),10,pk},GREEN);
        g_sliders.push_back({{x+22,y0+34,16,190},&k.vol,0,1.2f,"Vol",0});
        g_sliders.push_back({{x+10,y0+248,74,10},&k.pan,-1,1,"Pan",0});
        Btn m={{x+8,y0+282,34,24},"M",100+c}; Btn s={{x+48,y0+282,34,24},"S",120+c};
        g_btns.push_back(m); g_btns.push_back(s); button(dc,m,k.mute); button(dc,s,k.solo); }
    int fx=14+NCH*stripW+12; fill(dc,{fx,y0,W-fx-12,H-y0-52},PANEL);
    text(dc,fx+12,y0+10,"Master FX",RGB(255,255,255),16,true);
    g_sliders.push_back({{fx+14,y0+52,190,12},&g_proj.masterVol,0,1.2f,"Master",0});
    g_sliders.push_back({{fx+14,y0+96,190,12},&g_proj.reverbMix,0,0.8f,"Reverb",0});
    g_sliders.push_back({{fx+14,y0+140,190,12},&g_proj.delayMix,0,0.8f,"Delay",0});
    g_sliders.push_back({{fx+14,y0+184,190,12},&g_proj.eqLow,-12,12,"EQ Low",1});
    g_sliders.push_back({{fx+14,y0+228,190,12},&g_proj.eqMid,-12,12,"EQ Mid",1});
    g_sliders.push_back({{fx+14,y0+272,190,12},&g_proj.eqHigh,-12,12,"EQ High",1});
    for(auto&s:g_sliders) drawSlider(dc,s,s.track.h>40);
}
static void paint(HWND hwnd){
    PAINTSTRUCT ps; HDC dc0=BeginPaint(hwnd,&ps); RECT rc; GetClientRect(hwnd,&rc);
    int W=rc.right,H=rc.bottom; HDC dc=CreateCompatibleDC(dc0);
    HBITMAP bmp=CreateCompatibleBitmap(dc0,W,H); HGDIOBJ ob=SelectObject(dc,bmp);
    fill(dc,{0,0,W,H},BG);
    EnterCriticalSection(&g_lock);
    drawTransport(dc,W);
    if(g_view==0)drawRack(dc,W,H); else if(g_view==1)drawPiano(dc,W,H);
    else if(g_view==2)drawPlaylist(dc,W,H); else drawMixer(dc,W,H);
    LeaveCriticalSection(&g_lock);
    fill(dc,{0,H-26,W,26},RGB(18,19,24)); text(dc,12,H-21,g_status,CYAN,12);
    BitBlt(dc0,0,0,W,H,dc,0,0,SRCCOPY); SelectObject(dc,ob); DeleteObject(bmp); DeleteDC(dc);
    EndPaint(hwnd,&ps);
}

// ---------- input ----------
static Slider* g_drag=nullptr; static bool g_dragVert=false;
static void sliderSet(Slider*s,int mx,int my){
    float t=g_dragVert?1.0f-(my-s->track.y)/(float)s->track.h:(mx-s->track.x)/(float)s->track.w;
    if(t<0)t=0; if(t>1)t=1; *s->val=s->lo+t*(s->hi-s->lo); }
static void onButton(int id){
    EnterCriticalSection(&g_lock);
    switch(id){
    case B_PLAY: g_eng.playing=!g_eng.playing; break;
    case B_STOP: g_eng.stop(); break;
    case B_BPM_D: if(g_proj.bpm>40)g_proj.bpm--; break;
    case B_BPM_U: if(g_proj.bpm<240)g_proj.bpm++; break;
    case B_MODE: g_eng.songMode=!g_eng.songMode; g_eng.stop(); break;
    case B_REC: g_recording=!g_recording; break;
    case B_NEW: g_eng.stop(); g_proj=Project(); break;
    default:
        if(id>=B_TAB0&&id<=B_TAB3) g_view=id-B_TAB0;
        else if(id>=B_CHAN0&&id<B_CHAN0+4) g_selChan=4+(id-B_CHAN0);
        else if(id>=100&&id<108) g_proj.ch[id-100].mute=!g_proj.ch[id-100].mute;
        else if(id>=120&&id<128) g_proj.ch[id-120].solo=!g_proj.ch[id-120].solo;
        break; }
    LeaveCriticalSection(&g_lock);
    if(id==B_SAVE)doSave(); else if(id==B_LOAD)doLoad(); else if(id==B_EXPORT)doExport();
    if(id==B_NEW)setStatus("New project (demo pattern)");
}
static void onClick(int mx,int my,bool right,int W,int H){
    for(auto&b:g_btns) if(b.r.hit(mx,my)){ if(!right)onButton(b.id); return; }
    EnterCriticalSection(&g_lock);
    if(g_view==3){ for(auto&s:g_sliders){ Rect hit=s.track; hit.x-=8;hit.y-=8;hit.w+=16;hit.h+=16;
            if(hit.hit(mx,my)){ g_drag=&s; g_dragVert=s.track.h>40; sliderSet(&s,mx,my); break; } } }
    else if(g_view==0){ int x0=210,y0=contentY()+30,rowH=52; int sw=std::max(10,(W-x0-16)/STEPS);
        int c=(my-y0)/rowH, s=(mx-x0)/sw;
        if(mx>=x0&&c>=0&&c<NCH&&s>=0&&s<STEPS){ Channel&k=g_proj.ch[c];
            if(right){ k.steps[s]=true; k.stepVel[s]=k.stepVel[s]>90?70:120; }
            else { k.steps[s]=!k.steps[s]; if(k.steps[s]&&c<4) g_eng.trigger(c,60,k.stepVel[s],2); }
            g_selChan=c; }
        else if(mx<198&&c>=0&&c<NCH){ g_selChan=c; if(right)g_proj.ch[c].mute=!g_proj.ch[c].mute; } }
    else if(g_view==1){ int x0=86,y0=contentY()+36; int sw=std::max(10,(W-x0-14)/STEPS);
        int rows=36,rh=std::max(11,(H-y0-46)/rows);
        if(mx>=12&&mx<82&&my>=y0){ int r=(my-y0)/rh; if(r>=0&&r<rows) g_eng.liveNoteOn(g_selChan,g_pianoTop-r,100); }
        else if(mx>=x0&&my>=y0){ int s=(mx-x0)/sw,r=(my-y0)/rh;
            if(s>=0&&s<STEPS&&r>=0&&r<rows){ int pitch=g_pianoTop-r; bool removed=false;
                for(size_t i=0;i<g_proj.notes.size();i++){ Note&n=g_proj.notes[i];
                    if(n.channel==g_selChan&&n.pitch==pitch&&s>=n.start&&s<n.start+n.len){
                        g_proj.notes.erase(g_proj.notes.begin()+i); removed=true; break; } }
                if(!removed&&!right){ g_proj.notes.push_back({g_selChan,s,4,pitch,100});
                    g_eng.liveNoteOn(g_selChan,pitch,100); } } } }
    else if(g_view==2){ int x0=170,y0=contentY()+34,rowH=50; int bw=std::max(34,(W-x0-16)/BARS);
        int c=(my-y0)/rowH,b=(mx-x0)/bw;
        if(mx>=x0&&c>=0&&c<NCH&&b>=0&&b<BARS) g_proj.playlist[c][b]=!g_proj.playlist[c][b]; }
    LeaveCriticalSection(&g_lock);
}
static int keyPitch(WPARAM k){ // A W S E D F T G Y H U J K
    const char* keys="AWSEDFTGYHUJK"; const int semis[13]={0,1,2,3,4,5,6,7,8,9,10,11,12};
    for(int i=0;i<13;i++) if(k==(WPARAM)keys[i]) return (g_octave+1)*12+semis[i]; return -1; }
static LRESULT CALLBACK wndProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    RECT rc; GetClientRect(hwnd,&rc); int W=rc.right,H=rc.bottom;
    switch(msg){
    case WM_PAINT: paint(hwnd); return 0;
    case WM_TIMER: InvalidateRect(hwnd,nullptr,FALSE); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_LBUTTONDOWN: SetCapture(hwnd); onClick(LOWORD(lp),HIWORD(lp),false,W,H); break;
    case WM_RBUTTONDOWN: onClick(LOWORD(lp),HIWORD(lp),true,W,H); break;
    case WM_MOUSEMOVE: if(g_drag){ EnterCriticalSection(&g_lock);
            sliderSet(g_drag,LOWORD(lp),HIWORD(lp)); LeaveCriticalSection(&g_lock); } break;
    case WM_LBUTTONUP: g_drag=nullptr; ReleaseCapture(); break;
    case WM_MOUSEWHEEL: if(g_view==1){ g_pianoTop+=(GET_WHEEL_DELTA_WPARAM(wp)>0?3:-3);
            if(g_pianoTop>108)g_pianoTop=108; if(g_pianoTop<48)g_pianoTop=48; } break;
    case WM_DROPFILES:{ HDROP d=(HDROP)wp; char path[MAX_PATH]={0};
            if(DragQueryFileA(d,0,path,MAX_PATH)) doLoad(path); DragFinish(d); break; }
    case WM_KEYDOWN:{
        bool ctrl=GetKeyState(VK_CONTROL)&0x8000;
        if(ctrl&&wp=='S')doSave(); else if(ctrl&&wp=='O')doLoad();
        else if(ctrl&&wp=='E')doExport();
        else if(ctrl&&wp=='N')onButton(B_NEW);
        else if(wp==VK_SPACE){ onButton(B_PLAY); }
        else if(wp=='X'&&!ctrl) g_view=3;
        else if(wp=='Z') g_octave=std::max(1,g_octave-1);
        else if(wp=='X'&&ctrl) {}
        else if(wp==VK_TAB) g_view=(g_view+1)%4;
        else { int p=keyPitch(wp); if(p>=0&&!(lp&0x40000000)){
            EnterCriticalSection(&g_lock);
            int ch=g_selChan<4?5:g_selChan; g_eng.liveNoteOn(ch,p,105);
            if(g_recording&&g_eng.playing) g_proj.notes.push_back({ch,g_eng.currentStep(),4,p,105});
            LeaveCriticalSection(&g_lock); } }
        break; }
    case WM_KEYUP:{ int p=keyPitch(wp); if(p>=0){ EnterCriticalSection(&g_lock);
            g_eng.liveNoteOff(g_selChan<4?5:g_selChan,p); LeaveCriticalSection(&g_lock); } break; }
    case WM_DESTROY: g_audioRun=false; if(g_midi){midiInStop(g_midi);midiInClose(g_midi);}
        PostQuitMessage(0); return 0;
    }
    InvalidateRect(hwnd,nullptr,FALSE);
    return DefWindowProcA(hwnd,msg,wp,lp);
}
int WINAPI WinMain(HINSTANCE inst,HINSTANCE,LPSTR cmd,int show){
    InitializeCriticalSection(&g_lock); g_eng.proj=&g_proj;
    bool autoPlay=false; std::string openPath;
    if(cmd){ std::string c=cmd;
        if(c.find("--play")!=std::string::npos)autoPlay=true;
        if(c.find("--piano")!=std::string::npos)g_view=1;
        size_t p=c.find(".aurv"); if(p!=std::string::npos){ size_t s=c.rfind(' ',p);
            openPath=c.substr(s==std::string::npos?0:s+1,p+5-(s==std::string::npos?0:s+1));
            if(!openPath.empty()&&openPath.front()=='"')openPath.erase(openPath.begin()); } }
    WNDCLASSA wc={}; wc.lpfnWndProc=wndProc; wc.hInstance=inst; wc.lpszClassName="AURVWave";
    wc.hCursor=LoadCursor(nullptr,IDC_ARROW); wc.hbrBackground=(HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClassA(&wc);
    g_hwnd=CreateWindowA("AURVWave","AURV Wave - AURVWave Studio",WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,CW_USEDEFAULT,1320,820,nullptr,nullptr,inst,nullptr);
    DragAcceptFiles(g_hwnd,TRUE); ShowWindow(g_hwnd,show); UpdateWindow(g_hwnd);
    if(!openPath.empty()) doLoad(openPath.c_str());
    initMidi(); g_audioRun=true; std::thread(audioThread).detach();
    if(autoPlay) g_eng.playing=true;
    SetTimer(g_hwnd,1,33,nullptr);
    MSG m; while(GetMessageA(&m,nullptr,0,0)>0){ TranslateMessage(&m); DispatchMessageA(&m); }
    return 0;
}
