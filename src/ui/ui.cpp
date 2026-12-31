// AURVSTUDIO 3.0 UI: toolbar, transport, rack, piano roll, playlist, mixer,
// FX, audio, browser, settings. Original layout/assets, dark professional theme.
#include "app.h"
#include "../ai/ai.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
using namespace aurv;
namespace app {
int g_view=0, g_selChan=5, g_pattern=0, g_octave=4, g_pianoTop=84;
bool g_lightTheme=false, g_scaleHighlight=true;
int g_exportFmt=0, g_exportBits=16; bool g_exportMono=false;
int g_workspace=0, g_tool=1, g_snap=1, g_grid=4, g_zoom=1, g_settingsCat=0;
bool g_showToolbar=true, g_showRuler=true, g_monitoring=false, g_selectAll=false, g_ccLane=false;
static int g_fade=0, g_hoverId=-1, g_mouseX=0, g_mouseY=0;
static bool g_mouseDown=false;
static int g_aiStyle=0; static int g_autoTarget=0, g_fxPreset=0, g_selTakeLane=0, g_punchIn=4, g_punchOut=12;
static bool g_countdown=false, g_punchOn=false;
static float g_meterSmooth[NCH]={0}, g_masterSmooth[2]={0,0};
static int g_lastNoteStep=0, g_lastNotePitch=60;
static const char* kWorkspaces[8]={"Production","Beat Making","Recording","MIDI Composition",
  "Audio Editing","Mixing","Mastering","Sound Design"};
static const char* kTools[7]={"Select","Draw","Paint","Eraser","Split","Mute","Automation"};
static const int kMelodic[9]={4,5,6,7,8,9,12,13,14}; // Bass..Sampler,808,E.Piano,MultiSampler

struct Rect{int x,y,w,h; bool hit(int mx,int my)const{return mx>=x&&mx<x+w&&my>=y&&my<y+h;}};
struct Btn{Rect r; std::string label; int id; bool disabled=false;};
static std::vector<Btn> g_btns;
struct Slider{Rect track; float* val; float lo,hi; std::string label; int fmt; bool vert=false;};
static std::vector<Slider> g_sliders;
static Slider* g_drag=nullptr;
enum { B_PLAY=1,B_STOP,B_BPM_D,B_BPM_U,B_MODE,B_REC,B_SAVE,B_LOAD,B_EXPORT,B_NEW,B_UNDO,B_REDO,
  B_LOOP,B_METRO,B_TAB0=20,B_PAT0=30,B_CHAN0=40,B_MUTE0=60,B_SOLO0=80,B_ARM0=100,B_BUS0=120,
  B_QUANT=140,B_CHORD,B_SCALE,B_ROOT,B_MODE_SCALE,B_DUPPAT,B_CLEARPAT,
  B_TEMPL0=150,B_THEME,B_BUFFER,B_IMP_SAMPLER,B_IMP_A1,B_IMP_A2,B_IMP_MIDI,B_FMT,B_BITS,B_MONO,B_STEMS,
  B_FXPRESET,B_RECIN,B_TAKEDEL,B_CLIPADD,B_PUNCHIN_D,B_PUNCHIN_U,B_PUNCHOUT_D,B_PUNCHOUT_U,B_COUNT,
  B_AUTOTGT,B_AUTOCLEAR,B_TEMPO_ADD,B_TEMPO_DEL,B_RECENT0=200,
  B_AI_SONG=400,B_AI_CHORDS,B_AI_MELODY,B_AI_BEAT,B_AI_BASS,B_AI_QUANT,B_AI_MIX,B_AI_MASTER,B_AI_STYLE,
  B_TOOL0=500,B_TB_WS=510,B_SETCAT0=600,B_ARP_ON=700,B_ARP_MODE,B_ARP_RATE,B_ARP_OCT,B_CCLANE,
  B_AUD_REV=720,B_AUD_NORM,B_AUD_FIN,B_AUD_FOUT,B_AUD_TRIM,B_AUD_STRETCH,B_AUD_PITCH,B_AUD_LANE,
  B_DEESS_ON=740,B_SET_WS=750,B_SET_MONITOR,B_SET_ARM };
static COLORREF BG,PANEL,PANEL2,ACCENT,GREEN,CYAN,DIM,TXT,BORDER;
static void palette(){ if(g_lightTheme){ BG=RGB(236,237,241);PANEL=RGB(252,252,254);PANEL2=RGB(220,223,231);
    TXT=RGB(28,30,38);DIM=RGB(100,105,120);BORDER=RGB(190,194,206);}
  else { BG=RGB(18,19,23);PANEL=RGB(27,29,35);PANEL2=RGB(37,40,48);
    TXT=RGB(233,235,241);DIM=RGB(148,153,168);BORDER=RGB(56,60,72);}
  ACCENT=RGB(255,138,42);GREEN=RGB(64,200,120);CYAN=RGB(70,190,230); }
static COLORREF chanColor(int c){ static COLORREF cols[16]={RGB(255,90,80),RGB(255,180,60),RGB(240,230,120),
  RGB(255,120,200),RGB(90,200,255),RGB(120,255,170),RGB(170,140,255),RGB(255,150,90),
  RGB(255,220,170),RGB(140,240,220),RGB(255,110,110),RGB(110,160,255),
  RGB(255,70,140),RGB(150,220,255),RGB(190,255,140),RGB(255,200,90)};
  int tc=g_proj.trackColor[c];            // palette index, -1 default, or COLORREF
  if(tc>=0&&tc<16) return cols[tc];
  if(tc>16) return (COLORREF)tc;
  return cols[c%16]; }
static void fill(HDC dc,Rect r,COLORREF c){ HBRUSH b=CreateSolidBrush(c); RECT rc={r.x,r.y,r.x+r.w,r.y+r.h};
  FillRect(dc,&rc,b); DeleteObject(b); }
static void frame(HDC dc,Rect r,COLORREF c){ HPEN p=CreatePen(PS_SOLID,1,c); HGDIOBJ o=SelectObject(dc,p);
  SelectObject(dc,GetStockObject(NULL_BRUSH)); Rectangle(dc,r.x,r.y,r.x+r.w,r.y+r.h);
  SelectObject(dc,o); DeleteObject(p); }
static void line(HDC dc,int x1,int y1,int x2,int y2,COLORREF c,int wdt=1){
  HPEN p=CreatePen(PS_SOLID,wdt,c); HGDIOBJ o=SelectObject(dc,p);
  MoveToEx(dc,x1,y1,nullptr); LineTo(dc,x2,y2); SelectObject(dc,o); DeleteObject(p); }
static void text(HDC dc,int x,int y,const std::string&s,COLORREF c,int size=13,bool bold=false){
  HFONT f=CreateFontA(-size,0,0,0,bold?FW_BOLD:FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,"Segoe UI");
  HGDIOBJ o=SelectObject(dc,f); SetBkMode(dc,TRANSPARENT); SetTextColor(dc,c);
  TextOutA(dc,x,y,s.c_str(),(int)s.size()); SelectObject(dc,o); DeleteObject(f); }
static void button(HDC dc,Btn b,bool active=false){
  COLORREF bg=b.disabled?RGB(70,70,76):(active?ACCENT:(b.id==g_hoverId?RGB(58,63,78):PANEL2));
  if(g_lightTheme&&!active&&!b.disabled) bg=b.id==g_hoverId?RGB(202,207,220):PANEL2;
  fill(dc,b.r,bg); frame(dc,b.r,BORDER);
  text(dc,b.r.x+6,b.r.y+6,b.label,active?RGB(20,20,20):(b.disabled?RGB(160,160,165):TXT),12,true); }
static void addBtn(int x,int y,int w,const std::string&l,int id,bool dis=false){
  g_btns.push_back({{x,y,w,28},l,id,dis}); }
static void drawSlider(HDC dc,Slider s){
  fill(dc,s.track,g_lightTheme?RGB(200,204,214):RGB(46,50,60));
  float t=(*s.val-s.lo)/(s.hi-s.lo); t=std::max(0.0f,std::min(1.0f,t));
  if(s.vert) fill(dc,{s.track.x,s.track.y+(int)(s.track.h*(1-t)),s.track.w,(int)(s.track.h*t)},ACCENT);
  else fill(dc,{s.track.x,s.track.y,(int)(s.track.w*t),s.track.h},ACCENT);
  char b[96];
  if(s.fmt==1) snprintf(b,96,"%s %+.1fdB",s.label.c_str(),*s.val);
  else if(s.fmt==2) snprintf(b,96,"%s %.0f",s.label.c_str(),*s.val);
  else if(s.fmt==3) snprintf(b,96,"%s %+.0f st",s.label.c_str(),*s.val);
  else snprintf(b,96,"%s %.0f%%",s.label.c_str(),t*100);
  text(dc,s.track.x-2,s.track.y+s.track.h+3,b,DIM,10);
}
static int toolbarH(){ return g_showToolbar?36:0; }
static int transportY(){ return toolbarH(); }
static int tabsY(){ return transportY()+54; }
static int contentY(){ return tabsY()+36; }
static double zoomScale(){ return 0.7+0.3*g_zoom; } // zoom 1 = 100%
static int snapStep(int s){ return std::max(0,std::min(STEPS-1,(s/g_snap)*g_snap)); }
static bool isFrozen(int c){ return g_proj.frozen[c]; }

// ---------- shared edit helpers (call with g_lock held) ----------
static void quantizeNotes(){ int n=0;
  for(auto&nt:g_proj.notes) if((g_selectAll||nt.channel==g_selChan)&&nt.pattern==g_pattern){
    nt.start=snapStep(nt.start); n++; }
  char b[96]; snprintf(b,96,"Quantized %d notes to snap %d/16",n,g_snap); setStatus(b); }
static void humanizeNotes(){ int n=0; srand((unsigned)GetTickCount());
  for(auto&nt:g_proj.notes) if((g_selectAll||nt.channel==g_selChan)&&nt.pattern==g_pattern){
    nt.start=std::max(0,std::min(STEPS-1,nt.start+(rand()%3)-1));
    nt.vel=std::max(1,std::min(127,nt.vel+(rand()%25)-12)); n++; }
  char b[96]; snprintf(b,96,"Humanized %d notes (timing/velocity)",n); setStatus(b); }
static void transposeNotes(int d){ int n=0;
  for(auto&nt:g_proj.notes) if((g_selectAll||nt.channel==g_selChan)&&nt.pattern==g_pattern){
    nt.pitch=std::max(12,std::min(108,nt.pitch+d)); n++; }
  char b[96]; snprintf(b,96,"Transposed %d notes %+d semitones",n,d); setStatus(b); }
struct Clip{ bool valid=false; int chan=5; bool steps[STEPS]={}; int vel[STEPS]={};
  std::vector<Note> notes; };
static Clip g_clip;
static void copySelection(){ g_clip=Clip(); g_clip.valid=true; g_clip.chan=g_selChan;
  for(int s=0;s<STEPS;s++){ g_clip.steps[s]=g_proj.ch[g_selChan].steps[g_pattern][s];
    g_clip.vel[s]=g_proj.ch[g_selChan].stepVel[g_pattern][s]; }
  for(auto&n:g_proj.notes) if(n.channel==g_selChan&&n.pattern==g_pattern) g_clip.notes.push_back(n);
  char b[128]; snprintf(b,128,"Copied %s pattern %c (%d notes)",g_proj.ch[g_selChan].name,
    "ABCD"[g_pattern],(int)g_clip.notes.size()); setStatus(b); }
static void deleteSelection(){ int before=(int)g_proj.notes.size();
  g_proj.notes.erase(std::remove_if(g_proj.notes.begin(),g_proj.notes.end(),
    [&](Note&n){return n.pattern==g_pattern&&(g_selectAll||n.channel==g_selChan);}),g_proj.notes.end());
  for(int c=0;c<NCH;c++) if(g_selectAll||c==g_selChan)
    for(int s=0;s<STEPS;s++) g_proj.ch[c].steps[g_pattern][s]=false;
  char b[96]; snprintf(b,96,"Deleted %d notes + steps",before-(int)g_proj.notes.size()); setStatus(b); }
static void pasteSelection(){ if(!g_clip.valid){ setStatus("Clipboard empty - Copy first"); return; }
  deleteSelection();
  for(int s=0;s<STEPS;s++){ g_proj.ch[g_selChan].steps[g_pattern][s]=g_clip.steps[s];
    g_proj.ch[g_selChan].stepVel[g_pattern][s]=g_clip.vel[s]; }
  for(auto&n:g_clip.notes){ Note m=n; m.channel=g_selChan; m.pattern=g_pattern; g_proj.notes.push_back(m); }
  setStatus(std::string("Pasted into ")+g_proj.ch[g_selChan].name); }
static void duplicatePatternTo(int dst){
  for(int c=0;c<NCH;c++) for(int s=0;s<STEPS;s++){
    g_proj.ch[c].steps[dst][s]=g_proj.ch[c].steps[g_pattern][s];
    g_proj.ch[c].stepVel[dst][s]=g_proj.ch[c].stepVel[g_pattern][s]; }
  std::vector<Note> add;
  for(auto&n:g_proj.notes) if(n.pattern==g_pattern){ Note m=n; m.pattern=dst; add.push_back(m); }
  g_proj.notes.erase(std::remove_if(g_proj.notes.begin(),g_proj.notes.end(),
    [&](Note&n){return n.pattern==dst;}),g_proj.notes.end());
  for(auto&n:add) g_proj.notes.push_back(n); }
static AudioData* latestTake(int lane){
  if(g_proj.takes[lane].empty()) return nullptr;
  return &g_proj.takes[lane].back().audio; }
// Audio edit ops from io.h: reverseAudio/normalizeAudio(AudioData&),
// fadeAudio(AudioData&,bool fadeIn,float seconds),
// trimAudio(AudioData&,double startSec,double endSec),
// timeStretchAudio(AudioData&,double factor), pitchShiftAudio(AudioData&,int semis)
static bool audioEdit(int op,int lane){ AudioData*au=latestTake(lane);
  if(!au||au->lr.empty()){ setStatus("No take on this lane - record or import audio first"); return false; }
  switch(op){
    case 0: reverseAudio(*au); setStatus("Take reversed"); break;
    case 1: normalizeAudio(*au); setStatus("Take normalized to -1 dB peak"); break;
    case 2: fadeAudio(*au,true,0.5f); setStatus("Fade-in (0.5s) applied to take"); break;
    case 3: fadeAudio(*au,false,0.5f); setStatus("Fade-out (0.5s) applied to take"); break;
    case 4: trimAudio(*au,0.0,au->seconds()*0.9); setStatus("Take trimmed to first 90%"); break;
    case 5: timeStretchAudio(*au,1.25); setStatus("Take time-stretched x1.25 (longer)"); break;
    case 6: pitchShiftAudio(*au,2); setStatus("Take pitch-shifted +2 semitones"); break;
  } return true; }
static std::string projectInfo(){ char b[1024];
  int notes=(int)g_proj.notes.size(), takes=(int)g_proj.takes[0].size()+(int)g_proj.takes[1].size();
  snprintf(b,1024,"AURVSTUDIO 3.0 project\nTitle: %s\nTempo: %d BPM   Time signature: %d/%d\n"
    "Channels: %d   Notes: %d   Audio takes: %d   Markers: %d\nLoop: bars %d-%d (%s)   "
    "Master volume: %.0f%%\nFile: %s",
    g_proj.title.c_str(),g_proj.bpm,g_proj.timeSigNum,g_proj.timeSigDen,NCH,notes,takes,
    (int)g_proj.markers.size(),g_proj.loopStart+1,g_proj.loopEnd,g_proj.loopOn?"on":"off",
    g_proj.masterVol*100,g_currentPath.empty()?"(unsaved)":g_currentPath.c_str());
  return b; }

void applyWorkspace(int ws){ g_workspace=std::max(0,std::min(7,ws));
  EnterCriticalSection(&g_lock);
  switch(g_workspace){
    case 0: g_view=2; g_tool=0; break;                                  // Production
    case 1: g_view=0; g_tool=2; g_pattern=0; break;                    // Beat Making
    case 2: g_view=5; g_tool=0; g_proj.ch[10].arm=true; break;          // Recording
    case 3: g_view=1; g_tool=1; if(!isMelodic(g_selChan))g_selChan=5; break; // MIDI
    case 4: g_view=5; g_tool=4; break;                                  // Audio Editing
    case 5: g_view=3; g_tool=0; break;                                  // Mixing
    case 6: g_view=4; g_tool=0; break;                                  // Mastering
    case 7: g_view=4; g_tool=1; g_selChan=14; break;                    // Sound Design
  }
  LeaveCriticalSection(&g_lock);
  setStatus(std::string("Workspace: ")+kWorkspaces[g_workspace]); }

// ---------- toolbar + transport ----------
struct TbItem{ const char* label; const char* full; int id; int w; };
static const TbItem kToolbar[]={
  {"New","New project",MF_NEW,38},{"Open","Open project",MF_OPEN,42},
  {"Save","Save project",MF_SAVE,40},{"Undo","Undo",ME_UNDO,42},{"Redo","Redo",ME_REDO,42},
  {"Cut","Cut selection",ME_CUT,36},{"Copy","Copy selection",ME_COPY,40},
  {"Paste","Paste",ME_PASTE,42},{"Imp","Import audio to sampler",MF_IMP_SAMPLER,36},
  {"Exp","Export audio",MF_EXP_WAV,36},
  {"Play","Play",MTR_PLAY,40},{"Pause","Pause",MTR_PAUSE,44},{"Stop","Stop",MTR_STOP,40},
  {"Rec","Record (MIDI arm)",MTR_RECORD,38},{"Loop","Loop on/off (L)",MTR_LOOP,40},
  {"Metro","Metronome (M)",MTR_METRO,44}};
static void drawToolbar(HDC dc,int W){
  if(!g_showToolbar) return;
  fill(dc,{0,0,W,36},g_lightTheme?RGB(222,224,232):RGB(13,14,17));
  line(dc,0,35,W,35,BORDER);
  int x=8;
  for(auto&t:kToolbar){ Btn b={{x,4,t.w,28},t.label,t.id,false}; g_btns.push_back(b);
    bool act=(t.id==MTR_PLAY&&g_eng.playing)||(t.id==MTR_RECORD&&g_recording)||
             (t.id==MTR_LOOP&&g_proj.loopOn)||(t.id==MTR_METRO&&g_proj.metronome);
    button(dc,b,act); x+=t.w+4; if(t.id==MF_EXP_WAV||t.id==MTR_METRO) x+=8; }
  // tempo / time signature / snap / grid / zoom
  char buf[64];
  Btn tm={{x,4,22,28},"-",MTR_TEMPO_DN,false}, tp={{x+72,4,22,28},"+",MTR_TEMPO_UP,false};
  g_btns.push_back(tm); g_btns.push_back(tp); button(dc,tm); button(dc,tp);
  snprintf(buf,64,"%d BPM",g_proj.bpmAtBar(g_eng.currentBar()));
  text(dc,x+25,10,buf,TXT,12,true); x+=100;
  snprintf(buf,64,"%d/%d",g_proj.timeSigNum,g_proj.timeSigDen);
  Btn ts={{x,4,42,28},buf,MTR_TIMESIG,false}; g_btns.push_back(ts); button(dc,ts); x+=48;
  snprintf(buf,64,"Snap %d",g_snap);
  Btn sn={{x,4,54,28},buf,MV_SNAP,false}; g_btns.push_back(sn); button(dc,sn); x+=58;
  snprintf(buf,64,"Grid %d",g_grid);
  Btn gr={{x,4,50,28},buf,MV_GRID,false}; g_btns.push_back(gr); button(dc,gr); x+=54;
  Btn zd={{x,4,24,28},"-",MV_ZOOMOUT,false}, zu={{x+50,4,24,28},"+",MV_ZOOMIN,false};
  g_btns.push_back(zd); g_btns.push_back(zu); button(dc,zd); button(dc,zu);
  text(dc,x+27,11,"Zoom",DIM,10); x+=78;
  // tools
  const char* tl[7]={"Sel","Draw","Paint","Erase","Split","Mute","Auto"};
  for(int i=0;i<7;i++){ Btn b={{x,4,43,28},tl[i],B_TOOL0+i,false}; g_btns.push_back(b);
    button(dc,b,g_tool==i); x+=47; }
  x+=4;
  const char* wsShort[8]={"Production","Beat Making","Recording","MIDI Comp",
    "Audio Edit","Mixing","Mastering","Sound Des."};
  Btn ws={{x,4,104,28},wsShort[g_workspace],B_TB_WS,false}; g_btns.push_back(ws);
  button(dc,ws); x+=110;
  snprintf(buf,64,"CPU %d%%",g_eng.cpuPermille/10);
  text(dc,std::min(x,W-70),10,buf,g_eng.cpuPermille>800?RGB(255,90,80):GREEN,12,true);
}
static void drawLogo(HDC dc,int x,int y){
  fill(dc,{x,y,40,40},RGB(0,0,0)); frame(dc,{x,y,40,40},RGB(70,74,86));
  line(dc,x+8,y+32,x+20,y+8,RGB(255,255,255),3);   // A left leg
  line(dc,x+20,y+8,x+32,y+32,RGB(255,255,255),3);  // A right leg
  line(dc,x+13,y+24,x+27,y+24,ACCENT,2);           // A crossbar
  int pts[6]={30,22,34,26,18,30};                   // waveform ticks under A
  for(int i=0;i<3;i++) line(dc,x+10+i*8,y+pts[i*2]-6,x+10+i*8,y+pts[i*2+1]-6,RGB(255,255,255),2);
}
static void drawTransport(HDC dc,int W){
  int ty=transportY();
  fill(dc,{0,ty,W,54},g_lightTheme?RGB(225,227,234):RGB(15,16,20));
  drawLogo(dc,10,ty+7);
  text(dc,58,ty+5,"AURVSTUDIO",TXT,20,true); text(dc,58,ty+30,"3.0  DAW",DIM,11);
  g_btns.clear(); g_sliders.clear();
  drawToolbar(dc,W);
  int x=170; auto add=[&](int w,const std::string&l,int id,bool dis=false){
    addBtn(x,ty+13,w,l,id,dis); x+=w+6; };
  add(70,g_eng.playing?"Pause":"Play",B_PLAY); add(56,"Stop",B_STOP);
  add(28,"-",B_BPM_D); x+=62; add(28,"+",B_BPM_U);
  add(96,g_eng.songMode?"SONG":"PATTERN",B_MODE);
  add(62,g_recording?"REC on":"Record",B_REC);
  add(52,"Loop",B_LOOP); add(56,"Metro",B_METRO);
  add(52,"Undo",B_UNDO); add(52,"Redo",B_REDO);
  add(52,"Save",B_SAVE); add(52,"Open",B_LOAD); add(76,"Export",B_EXPORT); add(48,"New",B_NEW);
  char buf[64]; snprintf(buf,64,"%d BPM",g_proj.bpmAtBar(g_eng.currentBar()));
  text(dc,170+70+6+56+6+28+4,ty+19,buf,TXT,14,true);
  for(auto&b:g_btns) if(b.r.y>=ty) button(dc,b,(b.id==B_PLAY&&g_eng.playing)||
      (b.id==B_REC&&g_recording)||(b.id==B_LOOP&&g_proj.loopOn)||(b.id==B_METRO&&g_proj.metronome));
  int mx=W-176;
  for(int i=0;i<2;i++){ fill(dc,{mx,ty+9+i*15,160,10},RGB(46,50,60));
    float v=std::min(1.0f,g_masterSmooth[i]);
    fill(dc,{mx,ty+9+i*15,(int)(160*v),10},v>0.92f?RGB(255,70,60):GREEN); }
  text(dc,mx,ty+40,"Master",DIM,10);
  const char* tabs[8]={"Channel Rack","Piano Roll","Playlist","Mixer","FX Rack","Audio / Rec","Browser","Settings"};
  for(int i=0;i<8;i++){ Btn b={{12+i*124,tabsY()+2,116,28},tabs[i],B_TAB0+i,false};
    g_btns.push_back(b); button(dc,b,g_view==i); }
  int px=W-250; text(dc,px,tabsY()+8,"Pattern",DIM,11);
  for(int p=0;p<NPAT;p++){ Btn b={{px+52+p*36,tabsY()+2,32,28},std::string(1,"ABCD"[p]),B_PAT0+p,false};
    g_btns.push_back(b); button(dc,b,g_pattern==p); }
}

// ---------- channel rack (16 channels) ----------
static void rackGeom(int W,int H,int&x0,int&y0,int&rowH,int&sw){
  x0=216; y0=contentY()+62; rowH=std::max(26,(H-y0-36)/NCH);
  sw=std::max(6,(int)((W-x0-14)/STEPS*zoomScale())); if(sw*(STEPS)>W-x0-14) sw=(W-x0-14)/STEPS; }
static void drawRack(HDC dc,int W,int H){
  text(dc,12,contentY(),"Channel Rack - pattern "+std::string(1,"ABCD"[g_pattern])+
    " | tool: "+kTools[g_tool]+" | drums: click steps, right-click accent | 808/melodic: click row to preview, header opens Piano Roll",DIM,12);
  addBtn(12,contentY()+22,120,"Duplicate Pat",B_DUPPAT);
  addBtn(140,contentY()+22,110,"Clear Pattern",B_CLEARPAT);
  g_sliders.push_back({{280,contentY()+28,180,12},&g_proj.swing,0,0.6f,"Swing",0,false});
  for(size_t i=g_btns.size()-2;i<g_btns.size();i++) button(dc,g_btns[i]);
  drawSlider(dc,g_sliders.back());
  int x0,y0,rowH,sw; rackGeom(W,H,x0,y0,rowH,sw);
  int cur=g_eng.currentStep();
  for(int c=0;c<NCH;c++){ int y=y0+c*rowH; Channel&k=g_proj.ch[c];
    fill(dc,{12,y,192,rowH-3},g_selChan==c?PANEL2:PANEL); fill(dc,{12,y,5,rowH-3},chanColor(c));
    text(dc,24,y+2,k.name,TXT,13,true);
    char b[96]; snprintf(b,96,"%s%s vol %.0f%%",k.mute?"MUTED ":"",(isFrozen(c)?"FROZEN ":""),k.vol*100);
    text(dc,110,y+3,b,isFrozen(c)?CYAN:DIM,10);
    int pk=(int)(64*std::min(1.0f,g_meterSmooth[c])); fill(dc,{128,y+rowH-13,pk,5},GREEN);
    if(isDrum(c)){ for(int s=0;s<STEPS;s++){ int xx=x0+s*sw;
        COLORREF col=k.steps[g_pattern][s]?chanColor(c):(s/16%2?RGB(40,43,53):RGB(32,34,43));
        if(g_lightTheme&&!k.steps[g_pattern][s]) col=s/16%2?RGB(212,215,224):RGB(226,228,234);
        if(s%g_grid==0&&!k.steps[g_pattern][s]&&!g_lightTheme) col=RGB(52,56,68);
        if(g_eng.playing&&s==cur) col=k.steps[g_pattern][s]?RGB(255,255,255):RGB(90,96,114);
        int vh=(int)((rowH-10)*(0.45+0.55*k.stepVel[g_pattern][s]/127.0));
        fill(dc,{xx+1,y+rowH-5-vh,std::max(2,sw-2),vh},col);
        if(s%16==0) frame(dc,{xx+1,y+2,std::max(2,sw-2),rowH-7},BORDER); } }
    else { int n=0; for(auto&nt:g_proj.notes) if(nt.channel==c&&nt.pattern==g_pattern)n++;
      char bb[128]; snprintf(bb,128,isAudio(c)?"audio lane - see Audio tab":
        (c==12?"808 bass - click row: pitch preview, Draw tool adds note":"%d notes in pattern %c"),
        n,"ABCD"[g_pattern]);
      text(dc,x0+8,y+4,bb,DIM,11);
      for(auto&nt:g_proj.notes) if(nt.channel==c&&nt.pattern==g_pattern)
        fill(dc,{x0+nt.start*sw,y+rowH-13,std::max(3,nt.len*sw-1),7},chanColor(c)); } }
}
// ---------- piano roll ----------
static bool isBlack(int pitch){ int n=((pitch%12)+12)%12; return n==1||n==3||n==6||n==8||n==10; }
static void pianoGeom(int W,int H,int&x0,int&y0,int&sw,int&rows,int&rh,int&velH){
  x0=86; y0=contentY()+92; sw=std::max(6,(int)((W-x0-14)/STEPS*zoomScale()));
  if(sw*STEPS>W-x0-14) sw=(W-x0-14)/STEPS;
  rows=30; velH=54; rh=std::max(10,(H-y0-velH-36)/rows); }
static void drawPiano(HDC dc,int W,int H){
  const char* names[9]={"Bass","Lead","Pad","Pluck","Piano","Sampler","808","E.Piano","MultiSmp"};
  for(int i=0;i<9;i++){ Btn b={{12+i*86,contentY(),78,28},names[i],B_CHAN0+i,false};
    g_btns.push_back(b); button(dc,b,g_selChan==kMelodic[i]); }
  int bx=12+9*86+8;
  const char* roots[12]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
  const char* modes[4]={"Major","Minor","Dorian","Penta"};
  addBtn(bx,contentY(),96,g_scaleHighlight?"Scale: ON":"Scale: OFF",B_SCALE);
  addBtn(bx+102,contentY(),52,roots[g_proj.scaleRoot],B_ROOT);
  addBtn(bx+160,contentY(),84,modes[g_proj.scaleMode],B_MODE_SCALE);
  for(size_t i=g_btns.size()-3;i<g_btns.size();i++)
    button(dc,g_btns[i],g_btns[i].id==B_SCALE&&g_scaleHighlight);
  // row 2: edit + arp + CC lane
  int y2=contentY()+34;
  addBtn(12,y2,86,"Quantize",B_QUANT); addBtn(104,y2,92,"Humanize",ME_HUMANIZE);
  addBtn(202,y2,62,"Transp-",ME_TRANSPOSE_DN); addBtn(270,y2,62,"Transp+",ME_TRANSPOSE_UP);
  addBtn(338,y2,78,"+ Chord",B_CHORD);
  const char* arpModes[4]={"Up","Down","UpDown","Random"};
  const char* arpRateLbl=g_proj.arpRate<=1?"1/16":(g_proj.arpRate==2?"1/8":(g_proj.arpRate==4?"1/4":"1/2"));
  addBtn(430,y2,92,g_proj.arpOn?"Arp: ON":"Arp: OFF",B_ARP_ON);
  addBtn(528,y2,118,std::string("Arp ")+arpModes[g_proj.arpMode&3],B_ARP_MODE);
  addBtn(652,y2,96,std::string("Rate ")+arpRateLbl,B_ARP_RATE);
  char ob[32]; snprintf(ob,32,"Oct %d",std::max(1,g_proj.arpOct));
  addBtn(754,y2,66,ob,B_ARP_OCT);
  addBtn(826,y2,110,g_ccLane?"CC1 Lane: ON":"CC1 Lane",B_CCLANE);
  for(size_t i=g_btns.size()-9;i<g_btns.size();i++)
    button(dc,g_btns[i],(g_btns[i].id==B_ARP_ON&&g_proj.arpOn)||(g_btns[i].id==B_CCLANE&&g_ccLane));
  text(dc,12,contentY()+68,"Tool: "+std::string(kTools[g_tool])+
    " | Draw click=add, drag=move/resize | Eraser deletes, Split splits at click, Mute toggles channel | wheel=pitch, A-K play",DIM,11);
  int x0,y0,sw,rows,rh,velH; pianoGeom(W,H,x0,y0,sw,rows,rh,velH);
  int cur=g_eng.currentStep();
  for(int r=0;r<rows;r++){ int pitch=g_pianoTop-r,y=y0+r*rh;
    bool inS=g_proj.inScale(pitch);
    fill(dc,{12,y,70,rh-1},isBlack(pitch)?RGB(26,26,32):RGB(226,227,231));
    if(pitch%12==0){ char b[16]; snprintf(b,16,"C%d",pitch/12-1);
      text(dc,16,y,b,isBlack(pitch)?RGB(200,200,200):RGB(40,40,40),10,true); }
    for(int s=0;s<STEPS;s++){ int xx=x0+s*sw;
      COLORREF col=isBlack(pitch)?RGB(26,28,35):RGB(35,38,47);
      if(g_scaleHighlight&&inS) col=isBlack(pitch)?RGB(34,41,37):RGB(44,54,48);
      if(g_lightTheme) col=(g_scaleHighlight&&inS)?RGB(212,231,216):(isBlack(pitch)?RGB(220,222,228):RGB(238,239,243));
      if(s%g_grid==0&&!g_lightTheme) col=RGB(58,63,78);
      if(g_eng.playing&&s==cur) col=RGB(80,86,104);
      fill(dc,{xx+1,y,std::max(2,sw-1),rh-1},col); } }
  for(auto&n:g_proj.notes){ if(n.channel!=g_selChan||n.pattern!=g_pattern) continue;
    int r=g_pianoTop-n.pitch; if(r<0||r>=rows) continue;
    fill(dc,{x0+n.start*sw+1,y0+r*rh+1,n.len*sw-2,rh-3},chanColor(n.channel));
    frame(dc,{x0+n.start*sw+1,y0+r*rh+1,n.len*sw-2,rh-3},RGB(255,255,255)); }
  int vy=y0+rows*rh+8;
  if(g_ccLane){ text(dc,12,vy,"CC1",DIM,11); fill(dc,{x0,vy,STEPS*sw,velH-16},PANEL);
    frame(dc,{x0,vy,STEPS*sw,velH-16},CYAN);
    int px=-1,py=-1;
    std::vector<int> idx;
    for(size_t i=0;i<g_proj.cc.size();i++){ auto&p=g_proj.cc[i];
      if(p.channel==g_selChan&&p.pattern==g_pattern&&p.cc==1) idx.push_back((int)i); }
    std::sort(idx.begin(),idx.end(),[&](int a,int b){return g_proj.cc[a].start<g_proj.cc[b].start;});
    for(int i:idx){ auto&p=g_proj.cc[i];
      int xx=x0+p.start*sw+sw/2, yy=vy+velH-16-(int)((velH-20)*p.value/127.0);
      fill(dc,{xx-4,yy-4,8,8},CYAN); if(px>=0) line(dc,px,py,xx,yy,CYAN); px=xx;py=yy; }
    text(dc,x0,vy+velH-12,"Click = add CC1 point, right-click = remove nearest",DIM,10);
  } else { text(dc,12,vy,"Velocity",DIM,11); fill(dc,{x0,vy,STEPS*sw,velH-16},PANEL);
    for(auto&n:g_proj.notes){ if(n.channel!=g_selChan||n.pattern!=g_pattern) continue;
      int h=(int)((velH-20)*n.vel/127.0);
      fill(dc,{x0+n.start*sw+1,vy+velH-16-h,std::max(3,sw-2),h},chanColor(n.channel)); } }
}

// ---------- playlist ----------
static void playlistGeom(int W,int H,int&x0,int&y0,int&rowH,int&bw){
  x0=150; y0=contentY()+(g_showRuler?54:24); rowH=std::max(22,(H-y0-148)/NCH);
  bw=std::max(18,(int)((W-x0-14)/BARS*zoomScale())); if(bw*BARS>W-x0-14) bw=(W-x0-14)/BARS; }
static void drawPlaylist(HDC dc,int W,int H){
  text(dc,12,contentY(),"Playlist - tool: "+std::string(kTools[g_tool])+
    " | click cell cycles pattern, right-click=off | markers row: click add, right-click remove | header right-click=color, F=freeze",DIM,12);
  int x0,y0,rowH,bw; playlistGeom(W,H,x0,y0,rowH,bw);
  int curBar=g_eng.currentBar();
  if(g_showRuler){
    for(int b=0;b<BARS;b++){ char t[8]; snprintf(t,8,"%d",b+1);
      if(b%2==0) text(dc,x0+b*bw+2,y0-36,t,(g_eng.playing&&b==curBar)?ACCENT:DIM,10,b%4==0);
      if(b>=g_proj.loopStart&&b<g_proj.loopEnd) fill(dc,{x0+b*bw,y0-16,bw-1,6},CYAN); }
    // markers row
    fill(dc,{x0,y0-52,BARS*bw,14},PANEL);
    text(dc,12,y0-52,"Markers",DIM,11);
    for(auto&m:g_proj.markers){ if(m.bar<0||m.bar>=BARS) continue;
      int xx=x0+m.bar*bw; fill(dc,{xx,y0-52,3,14},ACCENT);
      text(dc,xx+5,y0-52,m.name,ACCENT,10,true); }
  }
  for(int c=0;c<NCH;c++){ int y=y0+c*rowH;
    fill(dc,{12,y,126,rowH-3},g_selChan==c?PANEL2:PANEL); fill(dc,{12,y,5,rowH-3},chanColor(c));
    text(dc,24,y+3,g_proj.ch[c].name,TXT,11,true);
    if(isFrozen(c)) text(dc,24,y+rowH-15,"FROZEN",CYAN,9,true);
    else if(g_proj.ch[c].mute) text(dc,24,y+rowH-15,"MUTED",RGB(255,110,100),9,true);
    Btn fb={{112,y+2,22,std::max(16,rowH-7)},"F",-1,false};
    fill(dc,fb.r,isFrozen(c)?CYAN:PANEL2); frame(dc,fb.r,BORDER);
    text(dc,118,y+4,"F",isFrozen(c)?RGB(10,10,10):DIM,11,true);
    for(int b=0;b<BARS;b++){ int xx=x0+b*bw; int pat=g_proj.playlist[c][b];
      fill(dc,{xx+1,y+2,std::max(2,bw-2),rowH-7},pat>=0?chanColor(c):(g_lightTheme?RGB(226,228,234):RGB(33,36,45)));
      if(pat>=0&&bw>16){ char t[2]={(char)('A'+pat),0}; text(dc,xx+bw/2-3,y+4,t,RGB(20,20,20),11,true); }
      if(g_eng.playing&&b==curBar) frame(dc,{xx+1,y+2,std::max(2,bw-2),rowH-7},RGB(255,255,255)); } }
  int ay=y0+NCH*rowH+12;
  const char* tgts[6]={"Master Vol","Reverb","Delay","Filter","Distortion","Widener"};
  addBtn(12,ay,150,std::string("Auto: ")+tgts[g_autoTarget],B_AUTOTGT);
  addBtn(168,ay,110,"Clear Auto",B_AUTOCLEAR);
  addBtn(284,ay,130,"Tempo+ @bar",B_TEMPO_ADD);
  addBtn(420,ay,130,"Tempo- @bar",B_TEMPO_DEL);
  for(size_t i=g_btns.size()-4;i<g_btns.size();i++) button(dc,g_btns[i]);
  int ah=56; fill(dc,{x0,ay+34,BARS*bw,ah},PANEL);
  if(g_tool==6) frame(dc,{x0,ay+34,BARS*bw,ah},ACCENT);
  for(int b=0;b<=BARS;b+=4) line(dc,x0+b*bw,ay+34,x0+b*bw,ay+34+ah,BORDER);
  int px=-1,py=-1;
  std::vector<AutoPoint> pts;
  for(auto&a:g_proj.automation) if(a.target==g_autoTarget) pts.push_back(a);
  std::sort(pts.begin(),pts.end(),[](const AutoPoint&a,const AutoPoint&b){return a.bar<b.bar;});
  for(auto&a:pts){ int xx=x0+(int)(a.bar*bw), yy=ay+34+ah-(int)(a.value*ah);
    fill(dc,{xx-4,yy-4,8,8},ACCENT); if(px>=0) line(dc,px,py,xx,yy,ACCENT); px=xx;py=yy; }
  text(dc,x0,ay+34+ah+3,"Automation lane: click = add point, right-click = remove nearest",DIM,11);
}
// ---------- mixer (16 strips) ----------
static void drawMixer(HDC dc,int W,int H){
  text(dc,12,contentY(),"Mixer - drag faders, M/S/R(arm), bus cycle, sends, frozen tracks marked FRZ",DIM,12);
  int y0=contentY()+28, stripW=std::max(58,(W-292)/NCH);
  for(int c=0;c<NCH;c++){ int x=12+c*stripW; Channel&k=g_proj.ch[c];
    fill(dc,{x,y0,stripW-5,H-y0-40},PANEL); fill(dc,{x,y0,stripW-5,5},chanColor(c));
    text(dc,x+5,y0+8,k.name,TXT,10,true);
    if(isFrozen(c)) text(dc,x+5,y0+21,"FRZ",CYAN,9,true);
    int pk=(int)(140*std::min(1.0f,g_meterSmooth[c]));
    fill(dc,{x+stripW-18,y0+36+(140-pk),8,pk},pk>126?RGB(255,70,60):GREEN);
    g_sliders.push_back({{x+12,y0+36,13,140},&k.vol,0,1.2f,"Vol",0,true});
    g_sliders.push_back({{x+5,y0+196,stripW-16,9},&k.pan,-1,1,"Pan",0,false});
    g_sliders.push_back({{x+5,y0+228,stripW-16,9},&k.sendRev,0,1,"Rev",0,false});
    g_sliders.push_back({{x+5,y0+260,stripW-16,9},&k.sendDelay,0,1,"Dly",0,false});
    Btn m={{x+4,y0+288,20,22},"M",B_MUTE0+c,false}, s={{x+27,y0+288,20,22},"S",B_SOLO0+c,false},
        a={{x+4,y0+314,20,22},"R",B_ARM0+c,false};
    const char* busN[3]={"MST","BusA","BusB"};
    Btn bs={{x+27,y0+314,std::max(30,stripW-36),22},busN[k.bus],B_BUS0+c,false};
    g_btns.push_back(m);g_btns.push_back(s);g_btns.push_back(a);g_btns.push_back(bs);
    button(dc,m,k.mute);button(dc,s,k.solo);button(dc,a,k.arm);button(dc,bs,k.bus>0); }
  int fx=12+NCH*stripW+8; fill(dc,{fx,y0,W-fx-12,H-y0-40},PANEL);
  text(dc,fx+10,y0+8,"Mastering",TXT,15,true);
  int sw2=std::max(120,W-fx-36);
  g_sliders.push_back({{fx+12,y0+44,sw2,12},&g_proj.masterVol,0,1.2f,"Master",0,false});
  g_sliders.push_back({{fx+12,y0+84,sw2,12},&g_proj.busVol[0],0,1.2f,"Bus A",0,false});
  g_sliders.push_back({{fx+12,y0+124,sw2,12},&g_proj.busVol[1],0,1.2f,"Bus B",0,false});
  g_sliders.push_back({{fx+12,y0+164,sw2,12},&g_proj.fx.eqLow,-12,12,"EQ Low",1,false});
  g_sliders.push_back({{fx+12,y0+204,sw2,12},&g_proj.fx.eqMid,-12,12,"EQ Mid",1,false});
  g_sliders.push_back({{fx+12,y0+244,sw2,12},&g_proj.fx.eqHigh,-12,12,"EQ High",1,false});
  g_sliders.push_back({{fx+12,y0+284,sw2,12},&g_proj.fx.compThresh,-40,0,"Comp Thr",1,false});
  g_sliders.push_back({{fx+12,y0+324,sw2,12},&g_proj.fx.limiterCeil,0.5f,1,"Limiter",0,false});
  for(auto&s:g_sliders) drawSlider(dc,s);
}
// ---------- FX rack ----------
static void fxSlider(HDC dc,int x,int y,const char*label,float*val,float lo,float hi,int fmt=0){
  text(dc,x,y,label,TXT,12,true);
  g_sliders.push_back({{x,y+18,200,11},val,lo,hi,"",fmt,false}); drawSlider(dc,g_sliders.back()); }
static void drawFx(HDC dc,int W,int H){
  (void)W;(void)H;
  text(dc,12,contentY(),"FX Rack - every effect is real DSP on the master/sends",DIM,12);
  const char* presets[5]={"Clean","EDM","LoFi","Big Hall","Distorted"};
  addBtn(12,contentY()+24,190,std::string("Preset: ")+presets[g_fxPreset],B_FXPRESET);
  button(dc,g_btns.back());
  FxParams&f=g_proj.fx; int y0=contentY()+70; int colW=240;
  fxSlider(dc,12,y0,"EQ Low",&f.eqLow,-12,12,1); fxSlider(dc,12,y0+58,"EQ Mid",&f.eqMid,-12,12,1);
  fxSlider(dc,12,y0+116,"EQ High",&f.eqHigh,-12,12,1);
  fxSlider(dc,12,y0+174,"Compressor Threshold",&f.compThresh,-40,0,1);
  fxSlider(dc,12,y0+232,"Compressor Ratio",&f.compRatio,1,12,2);
  fxSlider(dc,12,y0+290,"Limiter Ceiling",&f.limiterCeil,0.5f,1);
  fxSlider(dc,12+colW,y0,"Reverb Mix",&f.reverbMix,0,0.9f);
  fxSlider(dc,12+colW,y0+58,"Reverb Size",&f.reverbSize,0,1);
  fxSlider(dc,12+colW,y0+116,"Delay Mix",&f.delayMix,0,0.9f);
  fxSlider(dc,12+colW,y0+174,"Delay Beats",&f.delayBeats,0.125f,1.5f,2);
  fxSlider(dc,12+colW,y0+232,"Chorus Mix",&f.chorusMix,0,0.8f);
  fxSlider(dc,12+colW,y0+290,"Flanger Mix",&f.flangerMix,0,0.8f);
  fxSlider(dc,12+2*colW,y0,"Phaser Mix",&f.phaserMix,0,0.8f);
  fxSlider(dc,12+2*colW,y0+58,"Distortion",&f.distortion,0,1);
  fxSlider(dc,12+2*colW,y0+116,"Saturation",&f.saturation,0,1);
  fxSlider(dc,12+2*colW,y0+174,"Stereo Widener",&f.widener,0,1);
  fxSlider(dc,12+2*colW,y0+232,"Noise Gate Thr",&f.gateThresh,-80,-20,1);
  fxSlider(dc,12+2*colW,y0+290,"Filter Cutoff",&f.filterCut,100,16000,2);
  fxSlider(dc,12+3*colW,y0,"Pitch Shift",&f.pitchSemis,-12,12,3);
  fxSlider(dc,12+3*colW,y0+58,"Pitch Mix",&f.pitchMix,0,1);
  fxSlider(dc,12+3*colW,y0+116,"De-esser Freq",&f.deessFreq,2000,12000,2);
  fxSlider(dc,12+3*colW,y0+174,"De-esser Thr",&f.deessThresh,-40,0,1);
  addBtn(12+3*colW,y0+232,150,f.deessOn?"De-esser: ON":"De-esser: OFF",B_DEESS_ON);
  button(dc,g_btns.back(),f.deessOn!=0);
  text(dc,12+3*colW,y0+276,"Gate/Filter/De-esser auto-enable",DIM,11);
  text(dc,12+3*colW,y0+294,"when their sliders move.",DIM,11);
  text(dc,12+3*colW,y0+322,"VST3 hosting: not included",RGB(255,170,90),12,true);
  text(dc,12+3*colW,y0+340,"(needs JUCE/VST3 SDK build)",DIM,11);
}
// ---------- audio / recording ----------
static void drawAudio(HDC dc,int W,int H){
  (void)H;
  text(dc,12,contentY(),"Audio / Recording - arm lane, record input, edit latest take, comping per bar",DIM,12);
  int y=contentY()+28;
  addBtn(12,y,170,inputRecording()?"Stop Input Rec":"Record Input",B_RECIN);
  addBtn(190,y,150,g_countdown?"Countdown: ON":"Countdown: OFF",B_COUNT);
  addBtn(348,y,150,"Delete Last Take",B_TAKEDEL);
  addBtn(506,y,150,"Add Clip @bar1",B_CLIPADD);
  for(size_t i=g_btns.size()-4;i<g_btns.size();i++) button(dc,g_btns[i],g_btns[i].id==B_RECIN&&inputRecording());
  char b[192]; snprintf(b,192,"Punch in bar %d   Punch out bar %d   Monitoring: %s",
    g_punchIn,g_punchOut,g_monitoring?"ON":"OFF");
  text(dc,12,y+38,b,TXT,13,true);
  addBtn(12,y+60,44,"In-",B_PUNCHIN_D); addBtn(62,y+60,44,"In+",B_PUNCHIN_U);
  addBtn(116,y+60,48,"Out-",B_PUNCHOUT_D); addBtn(170,y+60,48,"Out+",B_PUNCHOUT_U);
  for(size_t i=g_btns.size()-4;i<g_btns.size();i++) button(dc,g_btns[i]);
  // take edit row (io ops on latest take of selected lane)
  int ey=y+98;
  char lb[64]; snprintf(lb,64,"Edit Lane: Audio %d",g_selTakeLane+1);
  addBtn(12,ey,150,lb,B_AUD_LANE);
  addBtn(170,ey,92,"Reverse",B_AUD_REV); addBtn(268,ey,104,"Normalize",B_AUD_NORM);
  addBtn(378,ey,84,"Fade In",B_AUD_FIN); addBtn(468,ey,88,"Fade Out",B_AUD_FOUT);
  addBtn(562,ey,84,"Trim 90%",B_AUD_TRIM); addBtn(652,ey,104,"Stretch x1.25",B_AUD_STRETCH);
  addBtn(762,ey,104,"Pitch +2 st",B_AUD_PITCH);
  for(size_t i=g_btns.size()-8;i<g_btns.size();i++) button(dc,g_btns[i]);
  for(int lane=0;lane<2;lane++){ int ly=y+140+lane*184;
    fill(dc,{12,ly,W-24,176},PANEL); fill(dc,{12,ly,5,176},chanColor(10+lane));
    if(lane==g_selTakeLane) frame(dc,{12,ly,W-24,176},ACCENT);
    char t[160]; snprintf(t,160,"%s  %s  takes: %d  clips: %d",g_proj.ch[10+lane].name,
      g_proj.ch[10+lane].arm?"ARMED":"", (int)g_proj.takes[lane].size(),
      (int)std::count_if(g_proj.clips.begin(),g_proj.clips.end(),
        [&](const AudioClip&c){return c.channel==10+lane;}));
    text(dc,24,ly+8,t,TXT,14,true);
    int wx=24,wy=ly+34,ww=W-48,wh=66; fill(dc,{wx,wy,ww,wh},g_lightTheme?RGB(235,236,240):RGB(24,26,33));
    if(!g_proj.takes[lane].empty()){ auto&au=g_proj.takes[lane].back().audio;
      int frames=(int)(au.lr.size()/2);
      for(int px=0;px<ww;px++){ int i0=frames?px*frames/ww:0; float mx=0;
        for(int j=0;j<64&&i0+j<frames;j++) mx=std::max(mx,fabsf(au.lr[(i0+j)*2]));
        int hh=(int)(mx*wh/2); line(dc,wx+px,wy+wh/2-hh,wx+px,wy+wh/2+hh,chanColor(10+lane)); } }
    else text(dc,wx+10,wy+22,"No take yet - Record Input or Import Audio in Browser",DIM,12);
    text(dc,24,ly+108,"Comping: click bar to cycle take for that bar",DIM,11);
    int bw=std::max(22,(W-48)/BARS);
    for(int bar=0;bar<BARS;bar++){ int xx=24+bar*bw;
      fill(dc,{xx+1,ly+126,bw-2,30},g_proj.takes[lane].empty()?RGB(46,50,60):chanColor(10+lane));
      char tt[16]; snprintf(tt,16,"%d",g_proj.compTake[lane][bar]+1);
      text(dc,xx+bw/2-3,ly+132,tt,RGB(20,20,20),11,true); } }
}

// ---------- browser ----------
static void drawBrowser(HDC dc,int W,int H){
  (void)W;(void)H;
  int y=contentY();
  text(dc,12,y,"Browser / Project / Library",TXT,16,true); y+=26;
  const char* templ[5]={"Demo Song","Empty","EDM","LoFi","Piano Ballad"};
  text(dc,12,y,"Templates:",DIM,12); y+=18;
  for(int i=0;i<5;i++){ addBtn(12+i*130,y,122,templ[i],B_TEMPL0+i); button(dc,g_btns.back()); } y+=36;
  text(dc,12,y,"Import (WAV/AIFF/FLAC-verbatim/MIDI real; MP3/OGG disabled - no codec bundled):",DIM,12); y+=18;
  addBtn(12,y,150,"Audio -> Sampler",B_IMP_SAMPLER); addBtn(170,y,150,"Audio -> Lane 1",B_IMP_A1);
  addBtn(328,y,150,"Audio -> Lane 2",B_IMP_A2); addBtn(486,y,130,"Import MIDI",B_IMP_MIDI);
  for(size_t i=g_btns.size()-4;i<g_btns.size();i++) button(dc,g_btns[i]); y+=36;
  const char* fmts[6]={"WAV","AIFF","FLAC","MIDI","MP3 (disabled)","OGG (disabled)"};
  text(dc,12,y,"Export settings (Export button / File > Export uses these):",DIM,12); y+=18;
  addBtn(12,y,170,std::string("Format: ")+fmts[g_exportFmt],B_FMT);
  char bb[32]; snprintf(bb,32,"Bits: %d",g_exportBits); addBtn(190,y,100,bb,B_BITS);
  addBtn(298,y,120,g_exportMono?"Mono":"Stereo",B_MONO);
  addBtn(426,y,150,"Export Stems",B_STEMS);
  for(size_t i=g_btns.size()-4;i<g_btns.size();i++) button(dc,g_btns[i]); y+=36;
  text(dc,12,y,"Workspaces:",DIM,12); y+=18;
  for(int i=0;i<8;i++){ addBtn(12+i*150,y,142,kWorkspaces[i],MV_WS0+i);
    button(dc,g_btns.back(),g_workspace==i); } y+=36;
  text(dc,12,y,"AI Assistant (offline, no cloud):",TXT,13,true); y+=18;
  { const char* st[4]={"Pop","EDM","LoFi","Cinematic"};
    addBtn(12,y,130,std::string("AI Style: ")+st[g_aiStyle],B_AI_STYLE);
    addBtn(148,y,130,"AI Song",B_AI_SONG); addBtn(284,y,110,"AI Chords",B_AI_CHORDS);
    addBtn(400,y,110,"AI Melody",B_AI_MELODY); addBtn(516,y,100,"AI Beat",B_AI_BEAT);
    addBtn(622,y,100,"AI Bass",B_AI_BASS); y+=32;
    addBtn(12,y,150,"Smart Quantize",B_AI_QUANT); addBtn(168,y,120,"Auto-Mix",B_AI_MIX);
    addBtn(294,y,140,"Auto-Master",B_AI_MASTER);
    for(size_t i=g_btns.size()-9;i<g_btns.size();i++) button(dc,g_btns[i]); y+=38; }
  text(dc,12,y,"Recent projects (click to open; also File > Recent):",TXT,13,true); y+=18;
  if(g_recent.empty()) text(dc,12,y,"(none yet)",DIM,12);
  for(size_t i=0;i<g_recent.size()&&i<6;i++){ addBtn(12,y,620,g_recent[i],B_RECENT0+(int)i);
    button(dc,g_btns.back()); y+=32; }
  y+=4; text(dc,12,y,"Autosave: every 60s to AppData\\AURVSTUDIO\\autosave.aurv.  Settings tab has theme/audio/MIDI options.",DIM,11);
}
// ---------- settings ----------
static const char* kSetCats[12]={"General","Appearance","Audio","MIDI","Recording","Plugins",
  "Files","Project","Shortcuts","Performance","Updates","Advanced"};
static void setBtn(HDC dc,int x,int y,int w,const std::string&l,int id,bool act=false){
  addBtn(x,y,w,l,id); button(dc,g_btns.back(),act); }
static void drawSettings(HDC dc,int W,int H){
  (void)H;
  text(dc,12,contentY(),"Settings",TXT,16,true);
  for(int i=0;i<12;i++){ Btn b={{12,contentY()+30+i*34,150,28},kSetCats[i],B_SETCAT0+i,false};
    g_btns.push_back(b); button(dc,b,g_settingsCat==i); }
  int x=186,y=contentY()+30; char buf[256];
  text(dc,x,y,kSetCats[g_settingsCat],ACCENT,15,true); y+=34;
  auto note=[&](const std::string&s,COLORREF c){ text(dc,x,y,s,c,12); y+=22; };
  switch(g_settingsCat){
    case 0: // General
      setBtn(dc,x,y,190,g_lightTheme?"Theme: Light":"Theme: Dark",B_THEME); y+=38;
      setBtn(dc,x,y,240,std::string("Workspace: ")+kWorkspaces[g_workspace],B_SET_WS); y+=38;
      setBtn(dc,x,y,170,"Save Project Now",MF_SAVE);
      setBtn(dc,x+178,y,190,"Save Workspace Layout",MW_SAVEWS);
      setBtn(dc,x+376,y,190,"Load Workspace Layout",MW_LOADWS); y+=38;
      note("Autosave runs every 60 seconds to AppData\\AURVSTUDIO\\autosave.aurv.",DIM);
      note("Language: English. Project format: .aurv (text, audio embedded).",DIM);
      break;
    case 1: // Appearance
      setBtn(dc,x,y,190,g_lightTheme?"Theme: Light":"Theme: Dark",B_THEME);
      setBtn(dc,x+198,y,170,g_showToolbar?"Toolbar: ON":"Toolbar: OFF",MV_TOOLBAR);
      setBtn(dc,x+376,y,190,g_showRuler?"Ruler/Markers: ON":"Ruler/Markers: OFF",MV_RULER); y+=38;
      snprintf(buf,256,"Zoom %d%%", (int)(zoomScale()*100));
      setBtn(dc,x,y,110,"Zoom -",MV_ZOOMOUT); setBtn(dc,x+118,y,110,"Zoom +",MV_ZOOMIN);
      text(dc,x+238,y+6,buf,TXT,12,true); y+=38;
      snprintf(buf,256,"Grid %d",g_grid); setBtn(dc,x,y,130,buf,MV_GRID);
      snprintf(buf,256,"Snap %d/16",g_snap); setBtn(dc,x+138,y,130,buf,MV_SNAP);
      setBtn(dc,x+276,y,190,g_scaleHighlight?"Scale Highlight: ON":"Scale Highlight: OFF",B_SCALE); y+=38;
      setBtn(dc,x,y,170,"Fullscreen (F11)",MV_FULLSCREEN);
      setBtn(dc,x+178,y,190,"Reset Workspace",MW_RESETWS); y+=38;
      note("Dark theme: near-black panels, one orange accent. Light theme stays available.",DIM);
      break;
    case 2: // Audio
      note(g_audioName,TXT);
      snprintf(buf,256,"Buffer: %d frames",g_bufferFrames);
      setBtn(dc,x,y,190,buf,B_BUFFER); setBtn(dc,x+198,y,170,"Restart Audio",MA_DEVICE); y+=38;
      setBtn(dc,x,y,190,g_proj.metronome?"Metronome: ON":"Metronome: OFF",B_METRO);
      setBtn(dc,x+198,y,190,g_monitoring?"Monitoring: ON":"Monitoring: OFF",B_SET_MONITOR); y+=38;
      note("Sample rate: 44100 Hz (fixed in this build).",DIM);
      note("ASIO: not included (needs ASIO SDK/driver) - using Windows waveOut/waveIn.",RGB(255,170,90));
      note("Smaller buffer = lower latency, more CPU. Restart applies the new buffer.",DIM);
      break;
    case 3: // MIDI
      note(g_midiName,TXT);
      setBtn(dc,x,y,170,"Open Piano Roll",MM_PIANOROLL);
      setBtn(dc,x+178,y,150,"Import MIDI",MM_IMPORT);
      setBtn(dc,x+336,y,150,"Export MIDI",MM_EXPORT); y+=38;
      setBtn(dc,x,y,150,g_proj.arpOn?"Arp: ON":"Arp: OFF",B_ARP_ON,g_proj.arpOn!=0);
      setBtn(dc,x+158,y,150,"Arp Mode",B_ARP_MODE);
      setBtn(dc,x+316,y,150,"Arp Rate",B_ARP_RATE);
      setBtn(dc,x+474,y,120,"Arp Octave",B_ARP_OCT); y+=38;
      setBtn(dc,x,y,150,"Quantize",MM_QUANTIZE); setBtn(dc,x+158,y,150,"Humanize",MM_HUMANIZE); y+=38;
      note("MIDI output to external gear: not routed in this build - use Export MIDI.",RGB(255,170,90));
      break;
    case 4: // Recording
      setBtn(dc,x,y,190,inputRecording()?"Stop Input Rec":"Record Input",B_RECIN,inputRecording());
      setBtn(dc,x+198,y,190,g_countdown?"Countdown: ON":"Countdown: OFF",B_COUNT); y+=38;
      snprintf(buf,256,"Punch: bars %d-%d",g_punchIn,g_punchOut);
      setBtn(dc,x,y,90,"In-",B_PUNCHIN_D); setBtn(dc,x+98,y,90,"In+",B_PUNCHIN_U);
      setBtn(dc,x+196,y,90,"Out-",B_PUNCHOUT_D); setBtn(dc,x+294,y,90,"Out+",B_PUNCHOUT_U);
      text(dc,x+394,y+6,buf,TXT,12,true); y+=38;
      setBtn(dc,x,y,240,g_proj.ch[11].arm?"Armed Lane: Audio 2":"Armed Lane: Audio 1",B_SET_ARM);
      setBtn(dc,x+248,y,190,g_monitoring?"Monitoring: ON":"Monitoring: OFF",B_SET_MONITOR); y+=38;
      note("Takes are kept per lane; comp per bar in Audio / Rec view.",DIM);
      break;
    case 5: // Plugins
      note("Built-in instruments: drums, bass, lead, pad, pluck, piano, sampler,",TXT);
      note("808, E.Piano, MultiSampler, percussion + full FX rack with de-esser.",TXT);
      setBtn(dc,x,y,220,"Open FX Rack",MV_FX);
      setBtn(dc,x+228,y,220,g_proj.fx.deessOn?"De-esser: ON":"De-esser: OFF",B_DEESS_ON,g_proj.fx.deessOn!=0); y+=38;
      note("VST3 hosting: not included in this build (needs JUCE/VST3 SDK).",RGB(255,170,90));
      note("External instruments: record them as audio in Audio / Rec view.",DIM);
      break;
    case 6: // Files
      { const char* fmts[6]={"WAV","AIFF","FLAC","MIDI","MP3 (disabled)","OGG (disabled)"};
        setBtn(dc,x,y,200,std::string("Export Format: ")+fmts[g_exportFmt],B_FMT);
        snprintf(buf,256,"Bits: %d",g_exportBits); setBtn(dc,x+208,y,110,buf,B_BITS);
        setBtn(dc,x+326,y,130,g_exportMono?"Mono":"Stereo",B_MONO); y+=38; }
      setBtn(dc,x,y,190,"Save a Copy",MF_SAVECOPY);
      setBtn(dc,x+198,y,210,"Collect Project Files",MF_COLLECT);
      setBtn(dc,x+416,y,170,"Export Stems",MF_EXP_STEMS); y+=38;
      snprintf(buf,256,"Recent projects remembered: %d", (int)g_recent.size()); note(buf,DIM);
      note("MP3/OGG export disabled: no codec bundled - use WAV/AIFF/FLAC.",RGB(255,170,90));
      break;
    case 7: // Project
      snprintf(buf,256,"%s - %d BPM, %d/%d",g_proj.title.c_str(),g_proj.bpm,
        g_proj.timeSigNum,g_proj.timeSigDen); note(buf,TXT);
      setBtn(dc,x,y,90,"Tempo-",MTR_TEMPO_DN); setBtn(dc,x+98,y,90,"Tempo+",MTR_TEMPO_UP);
      snprintf(buf,256,"Time Sig %d/%d",g_proj.timeSigNum,g_proj.timeSigDen);
      setBtn(dc,x+196,y,150,buf,MTR_TIMESIG); y+=38;
      g_sliders.push_back({{x,y+6,240,12},&g_proj.swing,0,0.6f,"Swing",0,false});
      drawSlider(dc,g_sliders.back()); y+=40;
      setBtn(dc,x,y,190,"Project Info",MF_INFO);
      setBtn(dc,x+198,y,190,"Freeze Selected Track",MT_FREEZE); y+=38;
      snprintf(buf,256,"Markers: %d   CC points: %d   Notes: %d",
        (int)g_proj.markers.size(),(int)g_proj.cc.size(),(int)g_proj.notes.size()); note(buf,DIM);
      break;
    case 8: // Shortcuts
      note("Space Play/Pause    Home Return to start    L Loop    M Metronome",TXT);
      note("Ctrl+S Save   Ctrl+Shift+S Save As   Ctrl+O Open   Ctrl+N New   Ctrl+E Export",TXT);
      note("Ctrl+Z Undo   Ctrl+Shift+Z / Ctrl+Y Redo   Ctrl+C/X/V Copy/Cut/Paste",TXT);
      note("Ctrl+A Select all   Ctrl+D Duplicate   Delete Delete selection",TXT);
      note("F11 Fullscreen   + / - Zoom   Tab Next view   X Mixer   1-4 Patterns",TXT);
      note("A-K play notes (selected melodic channel)   R Record arm   Z Octave down",TXT);
      setBtn(dc,x,y,220,"Full Shortcut List",MH_SHORTCUTS); y+=38;
      break;
    case 9: // Performance
      snprintf(buf,256,"Audio CPU: %d%%   Buffer: %d frames",g_eng.cpuPermille/10,g_bufferFrames);
      note(buf,TXT);
      setBtn(dc,x,y,190,"Cycle Buffer Size",B_BUFFER);
      setBtn(dc,x+198,y,220,"Freeze Selected Track",MT_FREEZE); y+=38;
      note("Frozen tracks are muted in render (FRZ) - bounce/render to bake them.",DIM);
      note("If audio crackles, raise the buffer; if keys feel late, lower it.",DIM);
      break;
    case 10: // Updates
      note("AURVSTUDIO 3.0 - this build works fully offline.",TXT);
      setBtn(dc,x,y,220,"Check for Updates",MH_UPDATES);
      setBtn(dc,x+228,y,190,"What's New",MH_WHATSNEW); y+=38;
      note("Update check needs an internet connection and is not bundled here.",RGB(255,170,90));
      break;
    default: // Advanced
      setBtn(dc,x,y,220,"Reset Workspace Layout",MW_RESETWS);
      setBtn(dc,x+228,y,220,"Collect Project Files",MF_COLLECT); y+=38;
      setBtn(dc,x,y,220,"Clear Pattern",B_CLEARPAT);
      setBtn(dc,x+228,y,220,"Clear Automation Lane",B_AUTOCLEAR); y+=38;
      note("Control surfaces: not included (no Mackie/HUI protocol in this build).",RGB(255,170,90));
      note("Workspace layout file: AppData\\AURVSTUDIO\\workspace.txt",DIM);
      break;
  }
  (void)W;
}
void paint(HWND hwnd){
  palette();
  PAINTSTRUCT ps; HDC dc0=BeginPaint(hwnd,&ps); RECT rc; GetClientRect(hwnd,&rc);
  int W=rc.right,H=rc.bottom; HDC dc=CreateCompatibleDC(dc0);
  HBITMAP bmp=CreateCompatibleBitmap(dc0,W,H); HGDIOBJ ob=SelectObject(dc,bmp);
  fill(dc,{0,0,W,H},BG);
  EnterCriticalSection(&g_lock);
  drawTransport(dc,W);
  if(g_view==0)drawRack(dc,W,H); else if(g_view==1)drawPiano(dc,W,H);
  else if(g_view==2)drawPlaylist(dc,W,H); else if(g_view==3)drawMixer(dc,W,H);
  else if(g_view==4)drawFx(dc,W,H); else if(g_view==5)drawAudio(dc,W,H);
  else if(g_view==6)drawBrowser(dc,W,H); else drawSettings(dc,W,H);
  LeaveCriticalSection(&g_lock);
  fill(dc,{0,H-28,W,28},g_lightTheme?RGB(225,227,234):RGB(13,14,17));
  char st[640]; snprintf(st,640,"%s   |   %s   CPU %d%%   Bar %d Step %d   %s",
    g_status.c_str(),kWorkspaces[g_workspace],g_eng.cpuPermille/10,
    g_eng.currentBar()+1,g_eng.currentStep()+1,g_currentPath.c_str());
  text(dc,12,H-22,st,CYAN,12);
  // hover help for toolbar items, right-aligned in status bar
  for(auto&t:kToolbar) if(t.id==g_hoverId) text(dc,W-320,H-22,t.full,DIM,11);
  BitBlt(dc0,0,0,W,H,dc,0,0,SRCCOPY); SelectObject(dc,ob); DeleteObject(bmp); DeleteDC(dc);
  EndPaint(hwnd,&ps);
}
void tick(){
  if(g_fade>0)g_fade--;
  for(int c=0;c<NCH;c++){ float p=g_eng.chanPeak[c];
    g_meterSmooth[c]=std::max(p,g_meterSmooth[c]*0.86f); }
  g_masterSmooth[0]=std::max(g_eng.peakL,g_masterSmooth[0]*0.86f);
  g_masterSmooth[1]=std::max(g_eng.peakR,g_masterSmooth[1]*0.86f);
}
static void applyFxPreset(int p){ FxParams&f=g_proj.fx; f=FxParams();
  if(p==1){ f.reverbMix=0.32f;f.delayMix=0.28f;f.widener=0.6f;f.compThresh=-16;f.saturation=0.3f; }
  else if(p==2){ f.filterOn=1;f.filterCut=4800;f.saturation=0.55f;f.reverbMix=0.38f;f.chorusMix=0.25f; }
  else if(p==3){ f.reverbMix=0.65f;f.reverbSize=0.95f;f.delayMix=0.3f; }
  else if(p==4){ f.distortion=0.65f;f.saturation=0.5f;f.eqMid=3; }
  setStatus("FX preset applied"); }

// ---------- buttons ----------
static void onButton(int id){
  if(id>=1000){ menuCommand(id); return; }
  if(id==B_SAVE){ doSave(); return; } if(id==B_LOAD){ doLoad(); return; }
  if(id==B_EXPORT){ doExport(); return; } if(id==B_STEMS){ doExportStems(); return; }
  if(id==B_UNDO){ doUndo(); return; } if(id==B_REDO){ doRedo(); return; }
  if(id==B_IMP_SAMPLER){ doImportAudio(0); return; }
  if(id==B_IMP_A1){ doImportAudio(1); return; }
  if(id==B_IMP_A2){ doImportAudio(2); return; }
  if(id==B_IMP_MIDI){ doImportMidi(); return; }
  if(id>=B_TEMPL0&&id<B_TEMPL0+5){ doNew(id-B_TEMPL0); return; }
  if(id>=B_RECENT0&&id<B_RECENT0+6){
    if(id-B_RECENT0<(int)g_recent.size()) doLoad(g_recent[id-B_RECENT0].c_str());
    return; }
  if(id==B_RECIN){ if(inputRecording()) stopInputRecording(); else startInputRecording(); return; }
  if(id==B_BUFFER){ g_bufferFrames=g_bufferFrames==512?1024:(g_bufferFrames==1024?2048:512);
    restartAudio(); return; }
  EnterCriticalSection(&g_lock);
  bool edit=true;
  switch(id){
    case B_PLAY: g_eng.playing=!g_eng.playing; edit=false; break;
    case B_STOP: g_eng.stop(); edit=false; break;
    case B_BPM_D: g_proj.bpm=std::max(40,g_proj.bpm-1); break;
    case B_BPM_U: g_proj.bpm=std::min(240,g_proj.bpm+1); break;
    case B_MODE: g_eng.songMode=!g_eng.songMode; g_eng.stop(); edit=false;
      setStatus(g_eng.songMode?"Song mode":"Pattern mode"); break;
    case B_REC: g_recording=!g_recording; edit=false;
      setStatus(g_recording?"MIDI record armed - play keys while playing":"Record off"); break;
    case B_LOOP: g_proj.loopOn=!g_proj.loopOn; break;
    case B_METRO: g_proj.metronome=!g_proj.metronome; break;
    case B_NEW: LeaveCriticalSection(&g_lock); doNew(0); return;
    case B_QUANT: quantizeNotes(); break;
    case B_CHORD: { int iv[3]={0, g_proj.scaleMode==0?4:3, 7};
        for(int i=1;i<3;i++) g_proj.notes.push_back({g_selChan,g_pattern,g_lastNoteStep,4,g_lastNotePitch+iv[i],90});
        setStatus("Chord added at last note"); break; }
    case B_SCALE: g_scaleHighlight=!g_scaleHighlight; edit=false; break;
    case B_ROOT: g_proj.scaleRoot=(g_proj.scaleRoot+1)%12; break;
    case B_MODE_SCALE: g_proj.scaleMode=(g_proj.scaleMode+1)%4; break;
    case B_DUPPAT: duplicatePatternTo((g_pattern+1)%NPAT);
        setStatus("Pattern duplicated to next"); break;
    case B_CLEARPAT: for(int c=0;c<NCH;c++) for(int s=0;s<STEPS;s++) g_proj.ch[c].steps[g_pattern][s]=false;
        g_proj.notes.erase(std::remove_if(g_proj.notes.begin(),g_proj.notes.end(),
          [&](Note&n){return n.pattern==g_pattern;}),g_proj.notes.end());
        setStatus("Pattern cleared"); break;
    case B_AUTOTGT: g_autoTarget=(g_autoTarget+1)%6; edit=false; break;
    case B_AUTOCLEAR: g_proj.automation.erase(std::remove_if(g_proj.automation.begin(),
        g_proj.automation.end(),[&](AutoPoint&a){return a.target==g_autoTarget;}),
        g_proj.automation.end()); setStatus("Automation lane cleared"); break;
    case B_TEMPO_ADD: case B_TEMPO_DEL: { int bar=g_eng.currentBar(); int cur=g_proj.bpmAtBar(bar);
        g_proj.tempoMap.erase(std::remove_if(g_proj.tempoMap.begin(),g_proj.tempoMap.end(),
          [&](TempoPoint&t){return t.bar==bar;}),g_proj.tempoMap.end());
        int nb=std::max(40,std::min(240,cur+(id==B_TEMPO_ADD?5:-5)));
        g_proj.tempoMap.push_back({bar,nb});
        char b[64]; snprintf(b,64,"Tempo at bar %d = %d",bar+1,nb); setStatus(b); break; }
    case B_FXPRESET: g_fxPreset=(g_fxPreset+1)%5; applyFxPreset(g_fxPreset); break;
    case B_THEME: g_lightTheme=!g_lightTheme; edit=false;
        setStatus(g_lightTheme?"Light theme":"Dark theme"); break;
    case B_FMT: g_exportFmt=(g_exportFmt+1)%6; edit=false;
        if(g_exportFmt>=4) setStatus("MP3/OGG export disabled: no codec bundled - use WAV/AIFF/FLAC");
        break;
    case B_BITS: g_exportBits=g_exportBits==16?24:(g_exportBits==24?32:16); edit=false; break;
    case B_MONO: g_exportMono=!g_exportMono; edit=false; break;
    case B_COUNT: g_countdown=!g_countdown; edit=false;
        setStatus(g_countdown?"Countdown on (1 bar before recording)":"Countdown off"); break;
    case B_PUNCHIN_D: g_punchIn=std::max(0,g_punchIn-1); edit=false; break;
    case B_PUNCHIN_U: g_punchIn=std::min(BARS-1,g_punchIn+1); edit=false; break;
    case B_PUNCHOUT_D: g_punchOut=std::max(1,g_punchOut-1); edit=false; break;
    case B_PUNCHOUT_U: g_punchOut=std::min(BARS,g_punchOut+1); edit=false; break;
    case B_TAKEDEL: { int lane=g_proj.ch[11].arm?1:0;
        if(!g_proj.takes[lane].empty()){ g_proj.takes[lane].pop_back(); setStatus("Last take deleted"); }
        else setStatus("No take to delete"); break; }
    case B_CLIPADD: { int lane=g_proj.ch[11].arm?1:0;
        if(!g_proj.takes[lane].empty()){ g_proj.clips.push_back({10+lane,0,4,(int)g_proj.takes[lane].size()-1,1,0});
          g_proj.playlist[10+lane][0]=0; setStatus("Clip added at bar 1"); }
        else setStatus("No take to clip - record or import audio first"); break; }
    case B_AI_STYLE: g_aiStyle=(g_aiStyle+1)%4; edit=false; break;
    case B_AI_SONG: setStatus(ai::generateSong(g_proj,g_aiStyle,(uint32_t)GetTickCount())); break;
    case B_AI_CHORDS: setStatus(ai::generateChords(g_proj,g_pattern,g_aiStyle,(uint32_t)GetTickCount())); break;
    case B_AI_MELODY: setStatus(ai::generateMelody(g_proj,isMelodic(g_selChan)?g_selChan:5,g_pattern,g_aiStyle,(uint32_t)GetTickCount())); break;
    case B_AI_BEAT: setStatus(ai::generateBeat(g_proj,g_pattern,g_aiStyle,(uint32_t)GetTickCount())); break;
    case B_AI_BASS: setStatus(ai::generateBassline(g_proj,g_pattern,g_aiStyle,(uint32_t)GetTickCount())); break;
    case B_AI_QUANT: setStatus(ai::smartQuantize(g_proj,isMelodic(g_selChan)?g_selChan:5,g_pattern,1.0f)); break;
    case B_AI_MIX: setStatus(ai::autoMix(g_proj)); break;
    case B_AI_MASTER: setStatus(ai::autoMaster(g_proj)); break;
    case B_TB_WS: LeaveCriticalSection(&g_lock); applyWorkspace((g_workspace+1)%8); return;
    case B_ARP_ON: g_proj.arpOn=!g_proj.arpOn;
        setStatus(g_proj.arpOn?"Arpeggiator on (held/recorded notes arpeggiate)":"Arpeggiator off"); break;
    case B_ARP_MODE: g_proj.arpMode=(g_proj.arpMode+1)&3; edit=false;
        { const char* m[4]={"Up","Down","UpDown","Random"};
          setStatus(std::string("Arp mode: ")+m[g_proj.arpMode]); } break;
    case B_ARP_RATE: g_proj.arpRate=g_proj.arpRate<=1?2:(g_proj.arpRate==2?4:(g_proj.arpRate==4?8:1));
        edit=false;
        { const char* r=g_proj.arpRate<=1?"1/16":(g_proj.arpRate==2?"1/8":(g_proj.arpRate==4?"1/4":"1/2"));
          setStatus(std::string("Arp rate: ")+r); } break;
    case B_ARP_OCT: g_proj.arpOct=std::max(1,g_proj.arpOct)%4+1; edit=false;
        setStatus("Arp octaves: "+std::to_string(g_proj.arpOct)); break;
    case B_CCLANE: g_ccLane=!g_ccLane; edit=false;
        setStatus(g_ccLane?"CC1 lane shown - click to add points":"Velocity lane shown"); break;
    case B_AUD_LANE: g_selTakeLane^=1; edit=false; break;
    case B_AUD_REV: edit=audioEdit(0,g_selTakeLane); break;
    case B_AUD_NORM: edit=audioEdit(1,g_selTakeLane); break;
    case B_AUD_FIN: edit=audioEdit(2,g_selTakeLane); break;
    case B_AUD_FOUT: edit=audioEdit(3,g_selTakeLane); break;
    case B_AUD_TRIM: edit=audioEdit(4,g_selTakeLane); break;
    case B_AUD_STRETCH: edit=audioEdit(5,g_selTakeLane); break;
    case B_AUD_PITCH: edit=audioEdit(6,g_selTakeLane); break;
    case B_DEESS_ON: g_proj.fx.deessOn=g_proj.fx.deessOn?0:1;
        setStatus(g_proj.fx.deessOn?"De-esser on":"De-esser off"); break;
    case B_SET_WS: LeaveCriticalSection(&g_lock); applyWorkspace((g_workspace+1)%8); return;
    case B_SET_MONITOR: g_monitoring=!g_monitoring; edit=false;
        setStatus(g_monitoring?"Input monitoring on":"Input monitoring off"); break;
    case B_SET_ARM: g_proj.ch[10].arm=!g_proj.ch[11].arm; g_proj.ch[11].arm=!g_proj.ch[10].arm;
        setStatus(g_proj.ch[11].arm?"Audio 2 armed for recording":"Audio 1 armed for recording"); break;
    default:
      if(id>=B_TAB0&&id<B_TAB0+8){ g_view=id-B_TAB0; g_fade=6; edit=false; }
      else if(id>=B_PAT0&&id<B_PAT0+NPAT){ g_pattern=id-B_PAT0; edit=false; }
      else if(id>=B_CHAN0&&id<B_CHAN0+9){ g_selChan=kMelodic[id-B_CHAN0]; edit=false; }
      else if(id>=B_TOOL0&&id<B_TOOL0+7){ g_tool=id-B_TOOL0; edit=false;
        setStatus(std::string("Tool: ")+kTools[g_tool]);
        if(g_tool==6){ g_view=2; setStatus("Automation tool - click the automation lane in Playlist"); } }
      else if(id>=B_SETCAT0&&id<B_SETCAT0+12){ g_settingsCat=id-B_SETCAT0; edit=false; }
      else if(id>=B_MUTE0&&id<B_MUTE0+NCH) g_proj.ch[id-B_MUTE0].mute=!g_proj.ch[id-B_MUTE0].mute;
      else if(id>=B_SOLO0&&id<B_SOLO0+NCH) g_proj.ch[id-B_SOLO0].solo=!g_proj.ch[id-B_SOLO0].solo;
      else if(id>=B_ARM0&&id<B_ARM0+NCH) g_proj.ch[id-B_ARM0].arm=!g_proj.ch[id-B_ARM0].arm;
      else if(id>=B_BUS0&&id<B_BUS0+NCH) g_proj.ch[id-B_BUS0].bus=(g_proj.ch[id-B_BUS0].bus+1)%3;
      else edit=false;
      break;
  }
  LeaveCriticalSection(&g_lock);
  if(edit) pushUndo();
}

// ---------- menu commands (every native menu item does something real) ----------
void menuCommand(int id){
  if(id>=MV_WS0&&id<MV_WS0+8){ applyWorkspace(id-MV_WS0); return; }
  if(id>=MF_RECENT0&&id<MF_RECENT0+6){
    if(id-MF_RECENT0<(int)g_recent.size()) doLoad(g_recent[id-MF_RECENT0].c_str());
    else { g_view=6; setStatus("No recent project in that slot - Browser shows recent projects"); }
    return; }
  // actions that run outside the lock (file dialogs, threads, windows)
  switch(id){
    case MF_NEW: doNew(1); return;
    case MF_TPL_DEMO: doNew(0); return;
    case MF_TPL_EMPTY: doNew(1); return;
    case MF_TPL_EDM: doNew(2); return;
    case MF_TPL_LOFI: doNew(3); return;
    case MF_TPL_PIANO: doNew(4); return;
    case MF_OPEN: case MF_IMP_PROJECT: doLoad(); return;
    case MF_SAVE: doSave(); return;
    case MF_SAVEAS: doSave(true); return;
    case MF_SAVECOPY: doSaveCopy(); return;
    case MF_COLLECT: doCollect(); return;
    case MF_IMP_SAMPLER: doImportAudio(0); return;
    case MF_IMP_A1: doImportAudio(1); return;
    case MF_IMP_A2: doImportAudio(2); return;
    case MF_IMP_MIDI: case MM_IMPORT: doImportMidi(); return;
    case MF_EXP_WAV: g_exportFmt=0; doExport(); return;
    case MF_EXP_AIFF: g_exportFmt=1; doExport(); return;
    case MF_EXP_FLAC: g_exportFmt=2; doExport(); return;
    case MF_EXP_MIDI: case MM_EXPORT: g_exportFmt=3; doExport(); return;
    case MF_EXP_MP3: g_exportFmt=4;
      setStatus("MP3 export disabled: no MP3 codec bundled - export WAV/AIFF/FLAC instead"); return;
    case MF_EXP_OGG: g_exportFmt=5;
      setStatus("OGG export disabled: no OGG codec bundled - export WAV/AIFF/FLAC instead"); return;
    case MF_EXP_STEMS: doExportStems(); return;
    case MF_EXIT: PostMessageA(g_hwnd,WM_CLOSE,0,0); return;
    case ME_UNDO: doUndo(); return;
    case ME_REDO: doRedo(); return;
    case ME_SHORTCUTS: case MH_SHORTCUTS: showShortcuts(); return;
    case MV_FULLSCREEN: toggleFullscreen();
      setStatus(isFullscreen()?"Fullscreen on (F11 to exit)":"Fullscreen off"); return;
    case MA_BUFFER: g_bufferFrames=g_bufferFrames==512?1024:(g_bufferFrames==1024?2048:512);
      restartAudio(); return;
    case MA_DEVICE: restartAudio(); return;
    case MT_BOUNCE: setStatus("Bounce: exporting one WAV per used channel (stems)");
      doExportStems(); return;
    case MT_RENDER: g_exportFmt=0; setStatus("Render: exporting full mix as WAV");
      doExport(); return;
    case MW_MIN: ShowWindow(g_hwnd,SW_MINIMIZE); return;
    case MW_MAX: ShowWindow(g_hwnd,IsZoomed(g_hwnd)?SW_RESTORE:SW_MAXIMIZE); return;
    case MW_SAVEWS: saveWorkspaceLayout(); return;
    case MW_LOADWS: loadWorkspaceLayout(); return;
    case MW_RESETWS: resetWorkspaceLayout(); return;
    case MH_MANUAL: case MH_DOCS: showManual(); return;
    case MH_ABOUT: showAbout(); return;
    case MH_WHATSNEW: showWhatsNew(); return;
    case MH_TUTORIALS:
      MessageBoxA(g_hwnd,"Quick start:\n\n1. Beat Making workspace: paint drum steps in the Channel Rack.\n"
        "2. MIDI Composition: click notes into the Piano Roll (808/E.Piano included).\n"
        "3. Production: arrange patterns A-D and markers in the Playlist.\n"
        "4. Recording: arm Audio 1/2 and Record Input; edit takes with Reverse/Normalize/Fades.\n"
        "5. Mixing/Mastering: faders, buses, FX rack with de-esser.\n"
        "6. File > Export WAV/AIFF/FLAC/MIDI or Export Stems.",
        "AURVSTUDIO Tutorials",MB_OK|MB_ICONINFORMATION); return;
    case MH_BUG:
      MessageBoxA(g_hwnd,"Report a bug:\n\nNote the AURVSTUDIO version (3.0), what you clicked, "
        "and what happened.\nYour autosave is at AppData\\AURVSTUDIO\\autosave.aurv - "
        "attach the .aurv project if the bug is in a song.\n"
        "No data is sent automatically; this build works fully offline.",
        "Report Bug",MB_OK|MB_ICONINFORMATION); return;
    case MH_UPDATES: g_view=7; g_settingsCat=10;
      setStatus("Update check unavailable: this build is offline and bundles no updater"); return;
    case MF_CLOSE: { int r=MessageBoxA(g_hwnd,"Close this project? Unsaved changes are kept "
        "in the autosave file.","AURVSTUDIO",MB_YESNOCANCEL|MB_ICONQUESTION);
      if(r==IDYES){ doSave(); doNew(1); } else if(r==IDNO) doNew(1);
      return; }
    case MF_INFO: { EnterCriticalSection(&g_lock); std::string s=projectInfo();
      LeaveCriticalSection(&g_lock);
      MessageBoxA(g_hwnd,s.c_str(),"Project Info",MB_OK|MB_ICONINFORMATION); return; }
    case MT_PROPS: case MEV_PROPS: { EnterCriticalSection(&g_lock);
      Channel&k=g_proj.ch[g_selChan]; char b[640];
      int n=0; for(auto&nt:g_proj.notes) if(nt.channel==g_selChan)n++;
      snprintf(b,640,"Track: %s (channel %d)\nKind: %s   Notes: %d\nVolume %.0f%%  Pan %.2f  "
        "Cutoff %.0f Hz\nMute %s  Solo %s  Arm %s  Frozen %s  Bus %s\n"
        "Reverb send %.0f%%  Delay send %.0f%%",
        k.name,g_selChan+1,isDrum(g_selChan)?"Drum":(isAudio(g_selChan)?"Audio":"Instrument"),n,
        k.vol*100,k.pan,k.cutoff,k.mute?"on":"off",k.solo?"on":"off",k.arm?"on":"off",
        isFrozen(g_selChan)?"yes":"no",k.bus==0?"Master":(k.bus==1?"Bus A":"Bus B"),
        k.sendRev*100,k.sendDelay*100);
      LeaveCriticalSection(&g_lock);
      MessageBoxA(g_hwnd,b,"Track Properties",MB_OK|MB_ICONINFORMATION);
      g_view=3; return; }
  }
  // everything else: direct state edits under the lock
  EnterCriticalSection(&g_lock);
  bool edit=true; char buf[256];
  switch(id){
    case MF_SETTINGS: g_view=7; g_settingsCat=0; edit=false; setStatus("Settings"); break;
    case MF_PREFS: g_view=7; g_settingsCat=1; edit=false; setStatus("Preferences (Appearance)"); break;
    case ME_CUT: copySelection(); deleteSelection(); break;
    case ME_COPY: copySelection(); edit=false; break;
    case ME_PASTE: pasteSelection(); break;
    case ME_DELETE: deleteSelection(); break;
    case ME_DUPLICATE: duplicatePatternTo((g_pattern+1)%NPAT);
      setStatus("Duplicated pattern to next slot"); break;
    case ME_SELECTALL: g_selectAll=true; edit=false;
      setStatus("All channels selected for quantize/humanize/transpose/delete"); break;
    case ME_DESELECT: g_selectAll=false; edit=false; setStatus("Selection cleared"); break;
    case ME_QUANTIZE: case MEV_QUANTIZE: case MM_QUANTIZE: quantizeNotes(); break;
    case ME_HUMANIZE: case MM_HUMANIZE: humanizeNotes(); break;
    case ME_TRANSPOSE_UP: case MM_TRANSPOSE: transposeNotes(1); break;
    case ME_TRANSPOSE_DN: transposeNotes(-1); break;
    case MV_RACK: g_view=0; edit=false; break;
    case MV_PIANO: g_view=1; edit=false; break;
    case MV_PLAYLIST: g_view=2; edit=false; break;
    case MV_MIXER: g_view=3; edit=false; break;
    case MV_FX: g_view=4; edit=false; break;
    case MV_AUDIO: g_view=5; edit=false; break;
    case MV_BROWSER: g_view=6; edit=false; break;
    case MV_SETTINGS: g_view=7; edit=false; break;
    case MV_ZOOMIN: g_zoom=std::min(4,g_zoom+1); edit=false;
      snprintf(buf,256,"Zoom %d%%",(int)(zoomScale()*100)); setStatus(buf); break;
    case MV_ZOOMOUT: g_zoom=std::max(0,g_zoom-1); edit=false;
      snprintf(buf,256,"Zoom %d%%",(int)(zoomScale()*100)); setStatus(buf); break;
    case MV_ZOOMRESET: g_zoom=1; edit=false; setStatus("Zoom 100%"); break;
    case MV_GRID: g_grid=g_grid==4?8:(g_grid==8?16:4); edit=false;
      snprintf(buf,256,"Grid emphasis every %d steps",g_grid); setStatus(buf); break;
    case MV_SNAP: g_snap=g_snap==1?2:(g_snap==2?4:(g_snap==4?8:1)); edit=false;
      snprintf(buf,256,"Snap %d/16",g_snap); setStatus(buf); break;
    case MV_RULER: g_showRuler=!g_showRuler; edit=false;
      setStatus(g_showRuler?"Ruler/markers shown":"Ruler/markers hidden"); break;
    case MV_TOOLBAR: g_showToolbar=!g_showToolbar; edit=false;
      setStatus(g_showToolbar?"Toolbar shown":"Toolbar hidden (View > Toolbar to restore)"); break;
    case MV_CUSTOMIZE: g_view=7; g_settingsCat=1; edit=false;
      setStatus("Customize: toolbar, ruler, zoom, grid, snap and theme live in Settings > Appearance"); break;
    // ---- Track (fixed 16-channel architecture: add = enable/select a free slot)
    case MT_ADD_AUDIO: { int c=g_proj.takes[0].empty()?10:11; g_selChan=c;
      g_proj.ch[c].mute=false; g_proj.playlist[c][0]=0; g_view=5;
      setStatus(std::string("Audio track ready: ")+g_proj.ch[c].name+" (record or import)"); break; }
    case MT_ADD_MIDI: g_selChan=5; g_view=1; g_tool=1;
      setStatus("MIDI track: Lead selected in Piano Roll"); break;
    case MT_ADD_INST: { int c=13; for(int i=0;i<9;i++){ bool used=false;
        for(auto&n:g_proj.notes) if(n.channel==kMelodic[i]) used=true;
        if(!used){ c=kMelodic[i]; break; } }
      g_selChan=c; g_view=1; g_proj.playlist[c][0]=0;
      setStatus(std::string("Instrument track: ")+g_proj.ch[c].name); break; }
    case MT_ADD_GROUP: g_proj.ch[g_selChan].bus=1; g_view=3;
      setStatus(std::string(g_proj.ch[g_selChan].name)+" grouped to Bus A (group fader in Mixer)"); break;
    case MT_ADD_BUS: g_proj.busVol[0]=0.9f; g_view=3;
      setStatus("Bus A active at 90% - route tracks with the bus button in Mixer"); break;
    case MT_ADD_AUTO: g_view=2; g_tool=6;
      setStatus("Automation track: click the automation lane in Playlist"); break;
    case MT_ADD_FOLDER: { int c2=std::min(NCH-1,g_selChan+1);
      g_proj.ch[g_selChan].bus=1; g_proj.ch[c2].bus=1;
      g_proj.trackColor[c2]=g_proj.trackColor[g_selChan];
      setStatus("Folder group: selected track + next share Bus A and colour"); break; }
    case MT_DUPLICATE: { int dst=-1;
      for(int c=0;c<NCH;c++) if(c!=g_selChan&&isDrum(c)==isDrum(g_selChan)&&
          isAudio(c)==isAudio(g_selChan)){ dst=c; break; }
      if(dst<0){ setStatus("No free channel of this type to duplicate into"); edit=false; break; }
      Channel keep=g_proj.ch[dst]; (void)keep;
      g_proj.ch[dst].vol=g_proj.ch[g_selChan].vol; g_proj.ch[dst].pan=g_proj.ch[g_selChan].pan;
      for(int p=0;p<NPAT;p++) for(int s=0;s<STEPS;s++){
        g_proj.ch[dst].steps[p][s]=g_proj.ch[g_selChan].steps[p][s];
        g_proj.ch[dst].stepVel[p][s]=g_proj.ch[g_selChan].stepVel[p][s]; }
      std::vector<Note> add;
      for(auto&n:g_proj.notes) if(n.channel==g_selChan){ Note m=n; m.channel=dst; add.push_back(m); }
      g_proj.notes.erase(std::remove_if(g_proj.notes.begin(),g_proj.notes.end(),
        [&](Note&n){return n.channel==dst;}),g_proj.notes.end());
      for(auto&n:add) g_proj.notes.push_back(n);
      snprintf(buf,256,"Track duplicated: %s -> %s",g_proj.ch[g_selChan].name,g_proj.ch[dst].name);
      setStatus(buf); break; }
    case MT_DELETE: { int c=g_selChan;
      g_proj.notes.erase(std::remove_if(g_proj.notes.begin(),g_proj.notes.end(),
        [&](Note&n){return n.channel==c;}),g_proj.notes.end());
      for(int p=0;p<NPAT;p++) for(int s=0;s<STEPS;s++) g_proj.ch[c].steps[p][s]=false;
      for(int b=0;b<BARS;b++) g_proj.playlist[c][b]=-1;
      g_proj.ch[c].mute=true;
      setStatus(std::string("Track cleared and muted: ")+g_proj.ch[c].name); break; }
    case MT_RENAME: { Channel&k=g_proj.ch[g_selChan]; std::string nm=k.name;
      size_t sp=nm.rfind(' '); int num=1;
      if(sp!=std::string::npos&&sp+1<nm.size()&&isdigit((unsigned char)nm[sp+1])){
        num=atoi(nm.c_str()+sp+1)+1; nm=nm.substr(0,sp); }
      snprintf(k.name,20,"%s %d",nm.c_str(),num);
      setStatus(std::string("Track renamed to ")+k.name); break; }
    case MT_GROUP: g_proj.ch[g_selChan].bus=1;
      setStatus(std::string(g_proj.ch[g_selChan].name)+" grouped (Bus A)"); break;
    case MT_UNGROUP: g_proj.ch[g_selChan].bus=0;
      setStatus(std::string(g_proj.ch[g_selChan].name)+" ungrouped (Master)"); break;
    case MT_FREEZE: g_proj.frozen[g_selChan]=!g_proj.frozen[g_selChan];
      setStatus(std::string(g_proj.ch[g_selChan].name)+(isFrozen(g_selChan)?
        " frozen (FRZ, muted in render - bounce/render to bake it)":" unfrozen")); break;
    // ---- Event
    case MEV_SPLIT: { int at=g_eng.currentStep(); bool done=false;
      for(size_t i=0;i<g_proj.notes.size()&&!done;i++){ Note&n=g_proj.notes[i];
        if(n.channel==g_selChan&&n.pattern==g_pattern&&at>n.start&&at<n.start+n.len){
          Note m=n; m.start=at; m.len=n.start+n.len-at; n.len=at-n.start;
          g_proj.notes.push_back(m); done=true; } }
      if(!done) for(size_t i=0;i<g_proj.notes.size()&&!done;i++){ Note&n=g_proj.notes[i];
        if(n.channel==g_selChan&&n.pattern==g_pattern&&n.len>=2){
          Note m=n; m.start=n.start+n.len/2; m.len=n.len-n.len/2; n.len=n.len/2;
          g_proj.notes.push_back(m); done=true; } }
      setStatus(done?"Note split":"No note to split on selected channel/pattern");
      edit=done; break; }
    case MEV_JOIN: case MEV_CONSOLIDATE: { int joined=0;
      std::sort(g_proj.notes.begin(),g_proj.notes.end(),
        [](const Note&a,const Note&b){ return a.channel!=b.channel?a.channel<b.channel:
          (a.pattern!=b.pattern?a.pattern<b.pattern:
          (a.pitch!=b.pitch?a.pitch<b.pitch:a.start<b.start)); });
      for(size_t i=0;i+1<g_proj.notes.size();){ Note&a=g_proj.notes[i]; Note&b=g_proj.notes[i+1];
        if(a.channel==b.channel&&a.pattern==b.pattern&&a.pitch==b.pitch&&
           b.start<=a.start+a.len){ a.len=std::max(a.len,b.start+b.len-a.start);
          g_proj.notes.erase(g_proj.notes.begin()+i+1); joined++; }
        else i++; }
      snprintf(buf,256,"%s: merged %d notes",id==MEV_JOIN?"Join":"Consolidate",joined);
      setStatus(buf); break; }
    case MEV_CROP: { int keep=std::max(16,std::min(STEPS,(g_proj.loopEnd-g_proj.loopStart)*16));
      int before=(int)g_proj.notes.size();
      g_proj.notes.erase(std::remove_if(g_proj.notes.begin(),g_proj.notes.end(),
        [&](Note&n){return n.channel==g_selChan&&n.pattern==g_pattern&&n.start>=keep;}),
        g_proj.notes.end());
      snprintf(buf,256,"Cropped to first %d steps, removed %d notes",keep,
        before-(int)g_proj.notes.size()); setStatus(buf); break; }
    case MEV_TRIM: if(isAudio(g_selChan)) edit=audioEdit(4,g_selChan-10);
      else { int n=0; for(auto&nt:g_proj.notes)
          if(nt.channel==g_selChan&&nt.pattern==g_pattern&&nt.len>1){ nt.len--; n++; }
        snprintf(buf,256,"Trimmed %d notes by 1 step",n); setStatus(buf); } break;
    case MEV_REVERSE: if(isAudio(g_selChan)) edit=audioEdit(0,g_selChan-10);
      else { int n=0; for(auto&nt:g_proj.notes)
          if(nt.channel==g_selChan&&nt.pattern==g_pattern){
            nt.start=std::max(0,STEPS-nt.start-nt.len); n++; }
        snprintf(buf,256,"Reversed %d notes (retrograde)",n); setStatus(buf); } break;
    case MEV_NORMALIZE: if(isAudio(g_selChan)) edit=audioEdit(1,g_selChan-10);
      else { int mx=1; for(auto&nt:g_proj.notes)
          if(nt.channel==g_selChan&&nt.pattern==g_pattern) mx=std::max(mx,nt.vel);
        for(auto&nt:g_proj.notes) if(nt.channel==g_selChan&&nt.pattern==g_pattern)
          nt.vel=std::max(1,std::min(127,nt.vel*115/mx));
        setStatus("Velocities normalized (peak 115)"); } break;
    case MEV_FADEIN: if(isAudio(g_selChan)) edit=audioEdit(2,g_selChan-10);
      else { for(auto&nt:g_proj.notes) if(nt.channel==g_selChan&&nt.pattern==g_pattern)
          nt.vel=std::max(1,std::min(127,30+nt.start*97/STEPS));
        setStatus("Velocity fade-in across pattern"); } break;
    case MEV_FADEOUT: if(isAudio(g_selChan)) edit=audioEdit(3,g_selChan-10);
      else { for(auto&nt:g_proj.notes) if(nt.channel==g_selChan&&nt.pattern==g_pattern)
          nt.vel=std::max(1,std::min(127,127-nt.start*97/STEPS));
        setStatus("Velocity fade-out across pattern"); } break;
    case MEV_TRANSPOSE: transposeNotes(12); break;
    case MEV_STRETCH: if(isAudio(g_selChan)) edit=audioEdit(5,g_selChan-10);
      else { for(auto&nt:g_proj.notes) if(nt.channel==g_selChan&&nt.pattern==g_pattern){
          nt.start=std::min(STEPS-1,(int)(nt.start*1.25f));
          nt.len=std::max(1,std::min(STEPS-nt.start,(int)(nt.len*1.25f))); }
        setStatus("Notes time-stretched x1.25"); } break;
    case MEV_PITCH: if(isAudio(g_selChan)) edit=audioEdit(6,g_selChan-10);
      else transposeNotes(2); break;
    case MEV_DUPLICATE: duplicatePatternTo((g_pattern+1)%NPAT);
      setStatus("Event duplicated to next pattern"); break;
    // ---- Audio
    case MA_CONNECTIONS: g_view=7; g_settingsCat=2; edit=false;
      setStatus(g_audioName+" | Input: waveIn (arm a lane to record)"); break;
    case MA_INPUT: g_view=5; g_proj.ch[10].arm=true; edit=false;
      setStatus("Input: Audio 1 armed - Record Input captures mic/line"); break;
    case MA_OUTPUT: g_view=7; g_settingsCat=2; edit=false; setStatus(g_audioName); break;
    case MA_SAMPLERATE: g_view=7; g_settingsCat=2; edit=false;
      setStatus("Sample rate 44100 Hz fixed in this build (export can be 16/24/32-bit)"); break;
    case MA_PROCESSING: g_view=4; edit=false;
      setStatus("Processing: FX rack (EQ/comp/de-esser/reverb/delay/...)"); break;
    case MA_RECORDING: g_view=5; edit=false;
      setStatus("Recording view - arm a lane, optional countdown/punch"); break;
    case MA_MONITORING: g_monitoring=!g_monitoring; edit=false;
      setStatus(g_monitoring?"Input monitoring on":"Input monitoring off"); break;
    case MA_ANALYSIS: { AudioData*au=latestTake(g_selTakeLane); edit=false;
      if(au&&!au->lr.empty()){ double peak=0,sum=0;
        for(float s:au->lr){ peak=std::max(peak,(double)fabsf(s)); sum+=s*s; }
        double rms=sqrt(sum/au->lr.size());
        snprintf(buf,256,"Analysis Audio %d take: %.1fs peak %.2f dB RMS %.2f dB",
          g_selTakeLane+1,au->seconds(),20*log10(std::max(1e-6,peak)),
          20*log10(std::max(1e-6,rms))); setStatus(buf); }
      else setStatus("Analysis: no take yet - record/import audio, or check master meters"); break; }
    // ---- MIDI
    case MM_INPUT: g_view=7; g_settingsCat=3; edit=false; setStatus(g_midiName); break;
    case MM_OUTPUT: edit=false;
      setStatus("MIDI output to external gear not routed in this build - File > Export MIDI instead"); break;
    case MM_EDITOR: case MM_PIANOROLL: g_view=1; edit=false;
      if(!isMelodic(g_selChan)) g_selChan=5; break;
    case MM_VELOCITY: { static int step=0; float f=(step++%3==0)?1.15f:0.87f; int n=0;
      for(auto&nt:g_proj.notes) if(nt.channel==g_selChan&&nt.pattern==g_pattern){
        nt.vel=std::max(1,std::min(127,(int)(nt.vel*f))); n++; }
      snprintf(buf,256,"Velocity scaled x%.2f on %d notes",f,n); setStatus(buf); break; }
    case MM_TRANSFORM: { int n=0;
      for(auto&nt:g_proj.notes) if(nt.channel==g_selChan&&nt.pattern==g_pattern){
        nt.pitch=std::max(12,std::min(108,120-nt.pitch)); n++; }
      snprintf(buf,256,"Transform: inverted %d notes around middle C",n); setStatus(buf); break; }
    // ---- Studio
    case MS_PLUGINS: g_view=7; g_settingsCat=5; edit=false;
      setStatus("Plugin manager: built-in instruments/FX only - VST3 hosting not included"); break;
    case MS_INSTRUMENTS: g_view=0; g_selChan=13; edit=false;
      setStatus("Instrument library: 808, E.Piano, MultiSampler, Percussion + synths in Channel Rack"); break;
    case MS_EFFECTS: g_view=4; edit=false; setStatus("Effect library: FX Rack"); break;
    case MS_SOUNDS: g_view=6; edit=false;
      setStatus("Sound library: templates + import audio to Sampler in Browser"); break;
    case MS_PRESETS: g_fxPreset=(g_fxPreset+1)%5; applyFxPreset(g_fxPreset); g_view=4; break;
    case MS_AUDIOLIB: g_view=6; edit=false;
      setStatus("Audio library: import WAV/AIFF/FLAC to Sampler or lanes in Browser"); break;
    case MS_MIDILIB: g_view=6; edit=false;
      setStatus("MIDI library: Import MIDI in Browser (MP3/OGG not supported)"); break;
    case MS_SURFACES: g_view=7; g_settingsCat=11; edit=false;
      setStatus("Control surfaces not included: no Mackie/HUI protocol in this build"); break;
    case MS_EXTERNAL: g_view=5; edit=false;
      setStatus("External instruments: record them as audio (arm lane + Record Input)"); break;
    // ---- Transport
    case MTR_PLAY: g_eng.playing=true; edit=false; setStatus("Playing"); break;
    case MTR_PAUSE: g_eng.playing=false; edit=false; setStatus("Paused"); break;
    case MTR_STOP: g_eng.stop(); edit=false; setStatus("Stopped"); break;
    case MTR_RECORD: g_recording=!g_recording; edit=false;
      setStatus(g_recording?"Record armed":"Record off"); break;
    case MTR_LOOP: g_proj.loopOn=!g_proj.loopOn;
      setStatus(g_proj.loopOn?"Loop on":"Loop off"); break;
    case MTR_METRO: g_proj.metronome=!g_proj.metronome;
      setStatus(g_proj.metronome?"Metronome on":"Metronome off"); break;
    case MTR_COUNTDOWN: g_countdown=!g_countdown; edit=false;
      setStatus(g_countdown?"Countdown on":"Countdown off"); break;
    case MTR_PUNCH: g_punchOn=!g_punchOn;
      if(g_punchOn){ g_proj.loopStart=g_punchIn; g_proj.loopEnd=g_punchOut; g_proj.loopOn=true; }
      snprintf(buf,256,"Punch %s: bars %d-%d",g_punchOn?"on":"off",g_punchIn,g_punchOut);
      setStatus(buf); break;
    case MTR_RETURN: g_eng.seekBar(0); edit=false; setStatus("Returned to start"); break;
    case MTR_GOTOMARKER: { int cur=g_eng.currentBar(),best=-1;
      for(auto&m:g_proj.markers) if(m.bar>cur&&(best<0||m.bar<best)) best=m.bar;
      if(best<0&&!g_proj.markers.empty()) best=g_proj.markers[0].bar;
      if(best>=0){ g_eng.seekBar(best);
        snprintf(buf,256,"Playhead to marker at bar %d",best+1); setStatus(buf); }
      else setStatus("No markers - click the markers row in Playlist to add one");
      edit=false; break; }
    case MTR_TEMPO_UP: g_proj.bpm=std::min(240,g_proj.bpm+1);
      snprintf(buf,256,"Tempo %d BPM",g_proj.bpm); setStatus(buf); break;
    case MTR_TEMPO_DN: g_proj.bpm=std::max(40,g_proj.bpm-1);
      snprintf(buf,256,"Tempo %d BPM",g_proj.bpm); setStatus(buf); break;
    case MTR_TIMESIG: { static const int sigs[6][2]={{4,4},{3,4},{6,8},{2,4},{5,4},{7,8}};
      int cur=0; for(int i=0;i<6;i++)
        if(g_proj.timeSigNum==sigs[i][0]&&g_proj.timeSigDen==sigs[i][1]) cur=i;
      cur=(cur+1)%6; g_proj.timeSigNum=sigs[cur][0]; g_proj.timeSigDen=sigs[cur][1];
      snprintf(buf,256,"Time signature %d/%d",g_proj.timeSigNum,g_proj.timeSigDen);
      setStatus(buf); break; }
    // ---- Window
    case MW_NEW: edit=false;
      setStatus("Single-window app: cycling workspace layout instead of a second window");
      LeaveCriticalSection(&g_lock); applyWorkspace((g_workspace+1)%8); return;
    case MW_CLOSE: g_view=6; edit=false;
      setStatus("View closed to Browser (project stays open; File > Close Project to close it)"); break;
    case MW_ARRANGE: g_zoom=1; g_showToolbar=true; g_showRuler=true; g_view=2; edit=false;
      setStatus("Arranged: Playlist, toolbar+ruler shown, zoom 100%"); break;
    default: edit=false;
      setStatus("Command not available in this build"); break;
  }
  LeaveCriticalSection(&g_lock);
  if(edit) pushUndo();
}

// ---------- mouse / keys ----------
static int g_dragNote=-1, g_dragMode=0; //1 move 2 resize
static void rackStepAction(int c,int s,bool right,bool dragPaint){
  Channel&k=g_proj.ch[c];
  if(g_tool==6){ g_view=2; setStatus("Automation tool - click the automation lane in Playlist"); return; }
  if(g_tool==5){ if(!dragPaint){ k.mute=!k.mute;
      setStatus(std::string(k.name)+(k.mute?" muted":" unmuted")); } return; }
  if(isDrum(c)){
    if(right){ k.steps[g_pattern][s]=true;
      k.stepVel[g_pattern][s]=k.stepVel[g_pattern][s]>90?70:120; }
    else if(g_tool==3) k.steps[g_pattern][s]=false;                    // eraser
    else if(g_tool==2){ k.steps[g_pattern][s]=true; }                  // paint
    else if(g_tool==4){ k.steps[g_pattern][s]=true;                    // split = flam pair
      k.stepVel[g_pattern][s]=120;
      if(s+1<STEPS){ k.steps[g_pattern][s+1]=true; k.stepVel[g_pattern][s+1]=70; } }
    else { k.steps[g_pattern][s]=!k.steps[g_pattern][s];               // select/draw toggle
      if(k.steps[g_pattern][s]) g_eng.trigger(c,60,k.stepVel[g_pattern][s],2); }
  } else if(isMelodic(c)){
    int pitch=(c==12)?36+(s*36)/STEPS:60; // 808: pitch preview across the row
    if(g_tool==3){ int before=(int)g_proj.notes.size();
      g_proj.notes.erase(std::remove_if(g_proj.notes.begin(),g_proj.notes.end(),
        [&](Note&n){return n.channel==c&&n.pattern==g_pattern&&s>=n.start&&s<n.start+n.len;}),
        g_proj.notes.end());
      if((int)g_proj.notes.size()!=before) setStatus("Note erased"); }
    else if(g_tool==4){ for(size_t i=0;i<g_proj.notes.size();i++){ Note&n=g_proj.notes[i];
        if(n.channel==c&&n.pattern==g_pattern&&s>n.start&&s<n.start+n.len){
          Note m=n; m.start=s; m.len=n.start+n.len-s; n.len=s-n.start;
          g_proj.notes.push_back(m); setStatus("Note split"); break; } } }
    else { g_eng.liveNoteOn(c,pitch,105);
      if(g_tool==1||g_tool==2){ bool exists=false;
        for(auto&n:g_proj.notes) if(n.channel==c&&n.pattern==g_pattern&&
            n.pitch==pitch&&s>=n.start&&s<n.start+n.len) exists=true;
        if(!exists){ g_proj.notes.push_back({c,g_pattern,snapStep(s),g_tool==2?2:4,pitch,105});
          g_lastNoteStep=s; g_lastNotePitch=pitch; } }
      else if(!dragPaint){ char b[96];
        snprintf(b,96,"%s preview pitch %d - Draw tool adds notes, header opens Piano Roll",
          k.name,pitch); setStatus(b); } }
  }
}
void onClick(int mx,int my,bool right,int W,int H){
  g_mouseX=mx; g_mouseY=my; if(!right) g_mouseDown=true;
  for(auto&b:g_btns) if(b.r.hit(mx,my)){ if(!right&&!b.disabled) onButton(b.id); return; }
  EnterCriticalSection(&g_lock);
  bool edit=false;
  for(auto&s:g_sliders){ Rect hit=s.track; hit.x-=8;hit.y-=10;hit.w+=16;hit.h+=22;
    if(hit.hit(mx,my)){ g_drag=&s;
      float t=s.vert?1.0f-(my-s.track.y)/(float)s.track.h:(mx-s.track.x)/(float)s.track.w;
      *s.val=s.lo+std::max(0.0f,std::min(1.0f,t))*(s.hi-s.lo);
      if(s.val==&g_proj.fx.gateThresh) g_proj.fx.gateOn=1;
      if(s.val==&g_proj.fx.filterCut) g_proj.fx.filterOn=1;
      if(s.val==&g_proj.fx.deessFreq||s.val==&g_proj.fx.deessThresh) g_proj.fx.deessOn=1;
      edit=true; goto done; } }
  if(g_view==0){ int x0,y0,rowH,sw; rackGeom(W,H,x0,y0,rowH,sw);
    int c=(my-y0)/rowH,s=(mx-x0)/sw;
    if(mx>=x0&&my>=y0&&c>=0&&c<NCH&&s>=0&&s<STEPS){ g_selChan=c;
      rackStepAction(c,s,right,false); edit=true; }
    else if(mx<208&&my>=y0&&c>=0&&c<NCH){ g_selChan=c;
      if(right){ g_proj.ch[c].mute=!g_proj.ch[c].mute; edit=true; }
      else if(g_tool==5){ g_proj.ch[c].mute=!g_proj.ch[c].mute; edit=true; }
      else if(c==12){ g_eng.liveNoteOn(12,36,110);
        setStatus("808 preview C2 - click its row for pitch preview, Piano Roll tab to edit"); }
      else if(isMelodic(c)) g_view=1;
      else g_eng.trigger(c,60,110,2); } }
  else if(g_view==1){ int x0,y0,sw,rows,rh,velH; pianoGeom(W,H,x0,y0,sw,rows,rh,velH);
    int vy=y0+rows*rh+8;
    if(my>=vy&&my<vy+velH&&mx>=x0){ int s=(mx-x0)/sw;
      if(s<0||s>=STEPS) goto done;
      if(g_ccLane){
        if(right){ int bi=-1; float best=1e9;
          for(size_t i=0;i<g_proj.cc.size();i++){ auto&p=g_proj.cc[i];
            if(p.channel==g_selChan&&p.pattern==g_pattern&&p.cc==1){
              float d=fabsf((float)p.start-s); if(d<best){best=d;bi=(int)i;} } }
          if(bi>=0){ g_proj.cc.erase(g_proj.cc.begin()+bi); setStatus("CC1 point removed"); } }
        else { int val=std::max(0,std::min(127,(int)(127.0*(vy+velH-16-my)/(velH-20))));
          bool found=false;
          for(auto&p:g_proj.cc) if(p.channel==g_selChan&&p.pattern==g_pattern&&
              p.cc==1&&p.start==s){ p.value=val; found=true; }
          if(!found){ typename decltype(g_proj.cc)::value_type p; p.channel=g_selChan; p.pattern=g_pattern;
            p.start=s; p.cc=1; p.value=val; g_proj.cc.push_back(p); }
          char b[80]; snprintf(b,80,"CC1 point step %d value %d",s+1,val); setStatus(b); }
        edit=true; goto done; }
      for(auto&n:g_proj.notes) if(n.channel==g_selChan&&n.pattern==g_pattern&&s>=n.start&&s<n.start+n.len){
        n.vel=std::max(1,std::min(127,(int)(127.0*(vy+velH-16-my)/(velH-20)))); edit=true; }
      goto done; }
    if(mx>=12&&mx<82&&my>=y0){ int r=(my-y0)/rh;
      if(r>=0&&r<rows) g_eng.liveNoteOn(g_selChan,g_pianoTop-r,100); goto done; }
    if(mx>=x0&&my>=y0){ int s=(mx-x0)/sw,r=(my-y0)/rh;
      if(s>=0&&s<STEPS&&r>=0&&r<rows){ int pitch=g_pianoTop-r; int found=-1;
        for(size_t i=0;i<g_proj.notes.size();i++){ Note&n=g_proj.notes[i];
          if(n.channel==g_selChan&&n.pattern==g_pattern&&n.pitch==pitch&&s>=n.start&&s<n.start+n.len) found=(int)i; }
        if(g_tool==6){ g_view=2; setStatus("Automation tool - click the automation lane in Playlist"); }
        else if(g_tool==5){ g_proj.ch[g_selChan].mute=!g_proj.ch[g_selChan].mute;
          setStatus(std::string(g_proj.ch[g_selChan].name)+
            (g_proj.ch[g_selChan].mute?" muted":" unmuted")); edit=true; }
        else if(found>=0){ Note&n=g_proj.notes[found];
          if(right||g_tool==3){ g_proj.notes.erase(g_proj.notes.begin()+found);
            setStatus("Note erased"); edit=true; }
          else if(g_tool==4){ if(s>n.start&&s<n.start+n.len){
              Note m=n; m.start=s; m.len=n.start+n.len-s; n.len=s-n.start;
              g_proj.notes.push_back(m); setStatus("Note split at click"); edit=true; }
            else setStatus("Split: click inside a note, not on its first step"); }
          else { g_dragNote=found; g_dragMode=(s>=n.start+n.len-1)?2:1; } }
        else if(!right){ if(g_tool==0) setStatus("Select tool: drag an existing note, or switch to Draw to add");
          else if(g_tool==3||g_tool==4) setStatus("Nothing to erase/split here");
          else { int st=snapStep(s);
            g_proj.notes.push_back({g_selChan,g_pattern,st,g_tool==2?2:4,pitch,100});
            g_lastNoteStep=st; g_lastNotePitch=pitch;
            g_eng.liveNoteOn(g_selChan,pitch,100); edit=true; } } } } }
  else if(g_view==2){ int x0,y0,rowH,bw; playlistGeom(W,H,x0,y0,rowH,bw);
    int ay=y0+NCH*rowH+12;
    if(g_showRuler&&my>=y0-52&&my<y0-38&&mx>=x0){ int b=(mx-x0)/bw;
      if(b>=0&&b<BARS){
        if(right){ int before=(int)g_proj.markers.size();
          g_proj.markers.erase(std::remove_if(g_proj.markers.begin(),g_proj.markers.end(),
            [&](const auto&m){return m.bar==b;}),g_proj.markers.end());
          setStatus((int)g_proj.markers.size()!=before?"Marker removed":"No marker at this bar"); }
        else { bool exists=false;
          for(auto&m:g_proj.markers) if(m.bar==b) exists=true;
          if(!exists){ static const char* secs[6]={"Intro","Verse","Chorus","Drop","Bridge","Outro"};
            typename decltype(g_proj.markers)::value_type m; m.bar=b;
            snprintf(m.name,24,"%s",secs[g_proj.markers.size()%6]);
            g_proj.markers.push_back(m);
            char bb[80]; snprintf(bb,80,"Marker '%s' at bar %d",m.name,b+1); setStatus(bb); }
          else g_eng.seekBar(b); }
        edit=true; } goto done; }
    if(g_showRuler&&my>=y0-38&&my<y0&&mx>=x0){ int b=(mx-x0)/bw;
      if(b>=0&&b<BARS){ g_eng.seekBar(b); setStatus("Playhead to bar "+std::to_string(b+1)); } goto done; }
    if(my>=ay+34&&my<ay+34+56&&mx>=x0){ float bar=(mx-x0)/(float)bw;
      float val=1.0f-(my-(ay+34))/56.0f; val=std::max(0.0f,std::min(1.0f,val));
      if(right){ float best=1e9; int bi=-1;
        for(size_t i=0;i<g_proj.automation.size();i++) if(g_proj.automation[i].target==g_autoTarget){
          float d=fabsf(g_proj.automation[i].bar-bar); if(d<best){best=d;bi=(int)i;} }
        if(bi>=0) g_proj.automation.erase(g_proj.automation.begin()+bi); }
      else g_proj.automation.push_back({g_autoTarget,bar,val});
      edit=true; goto done; }
    int c=(my-y0)/rowH,b=(mx-x0)/bw;
    if(my>=y0&&c>=0&&c<NCH&&mx>=12&&mx<138){ g_selChan=c;
      if(right){ int tc=g_proj.trackColor[c];
        g_proj.trackColor[c]=(tc>=0&&tc<16)?(tc+1)%16:(c+1)%16;
        setStatus(std::string(g_proj.ch[c].name)+" colour changed"); edit=true; }
      else if(mx>=112){ g_proj.frozen[c]=!g_proj.frozen[c];
        setStatus(std::string(g_proj.ch[c].name)+(isFrozen(c)?" frozen":" unfrozen")); edit=true; }
      else if(g_tool==5){ g_proj.ch[c].mute=!g_proj.ch[c].mute; edit=true; }
      goto done; }
    if(mx>=x0&&my>=y0&&c>=0&&c<NCH&&b>=0&&b<BARS){ g_selChan=c;
      if(g_tool==6){ setStatus("Automation tool - click the automation lane below"); }
      else if(g_tool==5){ g_proj.ch[c].mute=!g_proj.ch[c].mute;
        setStatus(std::string(g_proj.ch[c].name)+(g_proj.ch[c].mute?" muted":" unmuted")); }
      else if(right||g_tool==3) g_proj.playlist[c][b]=-1;
      else if(g_tool==2||g_tool==1) g_proj.playlist[c][b]=g_pattern;
      else if(g_tool==4){ g_proj.playlist[c][b]=g_pattern;
        if(b+1<BARS) g_proj.playlist[c][b+1]=g_pattern;
        setStatus("Clip split across two bars"); }
      else g_proj.playlist[c][b]= g_proj.playlist[c][b]>=NPAT-1?-1:g_proj.playlist[c][b]+1;
      edit=true; } }
  else if(g_view==5){ int y=contentY()+28;
    for(int lane=0;lane<2;lane++){ int ly=y+140+lane*184;
      if(my>=ly&&my<ly+176&&mx>=12) g_selTakeLane=lane;
      if(my>=ly+126&&my<ly+156&&mx>=24){ int bw=std::max(22,(W-48)/BARS);
        int bar=(mx-24)/bw;
        if(bar>=0&&bar<BARS&&!g_proj.takes[lane].empty()){
          g_proj.compTake[lane][bar]=(g_proj.compTake[lane][bar]+1)%(int)g_proj.takes[lane].size();
          g_proj.playlist[10+lane][bar]=0; edit=true; } } } }
done:
  LeaveCriticalSection(&g_lock);
  if(edit) pushUndo();
}
void onMouseMove(int mx,int my){
  g_mouseX=mx; g_mouseY=my; g_hoverId=-1;
  for(auto&b:g_btns) if(b.r.hit(mx,my)) g_hoverId=b.id;
  EnterCriticalSection(&g_lock);
  if(g_drag){ Slider*s=g_drag;
    float t=s->vert?1.0f-(my-s->track.y)/(float)s->track.h:(mx-s->track.x)/(float)s->track.w;
    *s->val=s->lo+std::max(0.0f,std::min(1.0f,t))*(s->hi-s->lo); }
  else if(g_mouseDown&&(g_tool==2||g_tool==3)&&g_view==0){
    RECT rc; GetClientRect(g_hwnd,&rc);
    int x0,y0,rowH,sw; rackGeom(rc.right,rc.bottom,x0,y0,rowH,sw);
    int c=(my-y0)/rowH,s=(mx-x0)/sw;
    if(mx>=x0&&my>=y0&&c>=0&&c<NCH&&s>=0&&s<STEPS){ g_selChan=c;
      rackStepAction(c,s,false,true); } }
  else if(g_dragNote>=0&&g_dragNote<(int)g_proj.notes.size()&&g_view==1){
    RECT rc; GetClientRect(g_hwnd,&rc);
    int x0,y0,sw,rows,rh,velH; pianoGeom(rc.right,rc.bottom,x0,y0,sw,rows,rh,velH);
    Note&n=g_proj.notes[g_dragNote]; int s=(mx-x0)/sw,r=(my-y0)/rh;
    if(g_dragMode==1){ n.start=snapStep(std::max(0,std::min(STEPS-1,s)));
      n.pitch=std::max(12,std::min(108,g_pianoTop-r)); }
    else if(g_dragMode==2){ n.len=std::max(1,std::min(STEPS-n.start,s-n.start+1)); } }
  LeaveCriticalSection(&g_lock);
}
void onMouseUp(){ if(g_drag||g_dragNote>=0||(g_mouseDown&&(g_tool==2||g_tool==3)&&g_view==0))
    pushUndo();
  g_drag=nullptr; g_dragNote=-1; g_dragMode=0; g_mouseDown=false; }
void onWheel(int delta){ if(g_view==1){ g_pianoTop+=delta>0?3:-3;
  g_pianoTop=std::max(48,std::min(108,g_pianoTop)); } }
static int keyPitch(WPARAM k){ const char* keys="AWSEDFTGYHUJK";
  const int semis[13]={0,1,2,3,4,5,6,7,8,9,10,11,12};
  for(int i=0;i<13;i++) if(k==(WPARAM)keys[i]) return (g_octave+1)*12+semis[i]; return -1; }
void onKey(WPARAM wp,LPARAM lp,bool down){
  bool ctrl=(GetKeyState(VK_CONTROL)&0x8000)!=0;
  bool shift=(GetKeyState(VK_SHIFT)&0x8000)!=0;
  if(down){
    if(ctrl&&shift&&wp=='S') doSave(true);                    // Ctrl+Shift+S Save As
    else if(ctrl&&wp=='S') doSave();
    else if(ctrl&&shift&&wp=='Z') doRedo();                   // Ctrl+Shift+Z redo
    else if(ctrl&&wp=='O') doLoad();
    else if(ctrl&&wp=='E') doExport();
    else if(ctrl&&wp=='N') doNew(1);
    else if(ctrl&&wp=='Z') doUndo();
    else if(ctrl&&wp=='Y') doRedo();
    else if(ctrl&&wp=='C') menuCommand(ME_COPY);
    else if(ctrl&&wp=='X') menuCommand(ME_CUT);
    else if(ctrl&&wp=='V') menuCommand(ME_PASTE);
    else if(ctrl&&wp=='A') menuCommand(ME_SELECTALL);
    else if(ctrl&&wp=='D') menuCommand(ME_DUPLICATE);
    else if(wp==VK_F11) menuCommand(MV_FULLSCREEN);
    else if(wp==VK_OEM_PLUS||wp==VK_ADD) menuCommand(MV_ZOOMIN);
    else if(wp==VK_OEM_MINUS||wp==VK_SUBTRACT) menuCommand(MV_ZOOMOUT);
    else if(wp==VK_HOME) menuCommand(MTR_RETURN);
    else if(wp=='L'&&!ctrl) menuCommand(MTR_LOOP);            // L not a note key
    else if(wp=='M'&&!ctrl) menuCommand(MTR_METRO);           // M not a note key
    else if(wp==VK_SPACE) onButton(B_PLAY);
    else if(wp=='R'&&!ctrl) onButton(B_REC);
    else if(wp=='X'&&!ctrl) g_view=3;
    else if(wp==VK_TAB) g_view=(g_view+1)%8;
    else if(wp>='1'&&wp<='4'){ g_pattern=wp-'1'; }
    else if(wp=='Z'&&!ctrl) g_octave=std::max(1,g_octave-1);
    else if(wp==VK_DELETE) menuCommand(ME_DELETE);
    else { int p=keyPitch(wp); if(p>=0&&!(lp&0x40000000)){
      EnterCriticalSection(&g_lock); int ch=isMelodic(g_selChan)?g_selChan:5;
      g_eng.liveNoteOn(ch,p,105);
      if(g_recording&&g_eng.playing){ g_proj.notes.push_back({ch,g_pattern,g_eng.currentStep(),4,p,105});
        g_lastNoteStep=g_eng.currentStep(); g_lastNotePitch=p; }
      LeaveCriticalSection(&g_lock); } }
  } else { int p=keyPitch(wp); if(p>=0){ EnterCriticalSection(&g_lock);
      g_eng.liveNoteOff(isMelodic(g_selChan)?g_selChan:5,p); LeaveCriticalSection(&g_lock); } }
}
} // namespace app
