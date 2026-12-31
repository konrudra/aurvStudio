// AURVSTUDIO 3.0 - Win32 platform: native menu bar, window, waveOut/waveIn, MIDI, file actions: window, waveOut/waveIn, MIDI, file actions
#include "../ui/app.h"
#include <mmsystem.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <thread>
#include <atomic>
#include <cstdio>
using namespace aurv;
namespace app {
Project g_proj; Engine g_eng; CRITICAL_SECTION g_lock; HWND g_hwnd=nullptr;
std::string g_status="Ready - demo song loaded. Space = Play";
std::string g_midiName="MIDI: none (A-K keys play)", g_audioName="Audio: waveOut", g_currentPath="";
bool g_recording=false; int g_bufferFrames=1024;
std::vector<std::string> g_recent;
static std::vector<std::string> g_undo,g_redo;
static HMIDIIN g_midi=nullptr;
static std::atomic<bool> g_audioRun{false}, g_inputRun{false};
static std::thread g_audioThread;
static int g_autosaveTick=0;

void setStatus(const std::string&s){ g_status=s; if(g_hwnd) InvalidateRect(g_hwnd,nullptr,FALSE); }
void pushUndo(){ EnterCriticalSection(&g_lock);
  g_undo.push_back(serializeProject(g_proj));
  if(g_undo.size()>50) g_undo.erase(g_undo.begin());
  LeaveCriticalSection(&g_lock); }
void doUndo(){ if(g_undo.size()<2){ setStatus("Nothing to undo"); return; }
  EnterCriticalSection(&g_lock);
  g_redo.push_back(g_undo.back()); g_undo.pop_back();
  deserializeProject(g_proj,g_undo.back()); g_eng.stop();
  LeaveCriticalSection(&g_lock); setStatus("Undo"); }
void doRedo(){ if(g_redo.empty()){ setStatus("Nothing to redo"); return; }
  EnterCriticalSection(&g_lock);
  g_undo.push_back(g_redo.back());
  deserializeProject(g_proj,g_redo.back()); g_redo.pop_back(); g_eng.stop();
  LeaveCriticalSection(&g_lock); setStatus("Redo"); }

static std::string appDataDir(){ char p[MAX_PATH]={0};
  if(SUCCEEDED(SHGetFolderPathA(nullptr,CSIDL_APPDATA,nullptr,0,p))){
    std::string d=std::string(p)+"\\AURVSTUDIO"; CreateDirectoryA(d.c_str(),nullptr); return d; }
  return "."; }
static void saveRecent(){ FILE*f=fopen((appDataDir()+"\\recent.txt").c_str(),"w"); if(!f)return;
  for(auto&r:g_recent) fprintf(f,"%s\n",r.c_str()); fclose(f); }
static void loadRecent(){ FILE*f=fopen((appDataDir()+"\\recent.txt").c_str(),"r");
  if(!f){ char p[MAX_PATH]={0}; // migrate from AURVWave 2.0 folder
    if(SUCCEEDED(SHGetFolderPathA(nullptr,CSIDL_APPDATA,nullptr,0,p)))
      f=fopen((std::string(p)+"\\AURVWave\\recent.txt").c_str(),"r"); }
  if(!f)return;
  char line[MAX_PATH]; while(fgets(line,sizeof line,f)){ std::string s=line;
    while(!s.empty()&&(s.back()=='\n'||s.back()=='\r'))s.pop_back();
    if(!s.empty())g_recent.push_back(s); } fclose(f); }
static void addRecent(const std::string&p){
  g_recent.erase(std::remove(g_recent.begin(),g_recent.end(),p),g_recent.end());
  g_recent.insert(g_recent.begin(),p); if(g_recent.size()>6)g_recent.resize(6); saveRecent(); }

static bool pickFile(bool save,const char*filter,const char*defExt,char*out,int outLen){
  OPENFILENAMEA ofn={}; ofn.lStructSize=sizeof ofn; ofn.hwndOwner=g_hwnd;
  ofn.lpstrFilter=filter; ofn.lpstrFile=out; ofn.nMaxFile=outLen; ofn.lpstrDefExt=defExt;
  ofn.Flags=OFN_PATHMUSTEXIST|(save?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
  out[0]=0; return save?GetSaveFileNameA(&ofn)!=0:GetOpenFileNameA(&ofn)!=0; }
void doSave(bool saveAs){ char path[MAX_PATH]={0};
  if(!saveAs&&!g_currentPath.empty()) lstrcpynA(path,g_currentPath.c_str(),MAX_PATH);
  else if(!pickFile(true,"AURVSTUDIO Project\0*.aurv\0All Files\0*.*\0","aurv",path,MAX_PATH)) return;
  EnterCriticalSection(&g_lock); bool ok=saveProject(g_proj,path); LeaveCriticalSection(&g_lock);
  if(ok){ g_currentPath=path; addRecent(path); rebuildMenu(); }
  setStatus(ok?std::string("Saved ")+path:"Save failed"); }
void doLoad(const char*preset){ char path[MAX_PATH]={0};
  if(preset) lstrcpynA(path,preset,MAX_PATH);
  else if(!pickFile(false,"AURVSTUDIO Project\0*.aurv\0All Files\0*.*\0","aurv",path,MAX_PATH)) return;
  EnterCriticalSection(&g_lock); bool ok=loadProject(g_proj,path); g_eng.stop();
  LeaveCriticalSection(&g_lock);
  if(ok){ g_currentPath=path; addRecent(path); rebuildMenu(); pushUndo(); }
  setStatus(ok?std::string("Loaded ")+path:"Load failed - not an AURVSTUDIO project"); }
void doNew(int templ){ EnterCriticalSection(&g_lock);
  g_eng.stop(); applyTemplate(g_proj,templ); g_currentPath="";
  LeaveCriticalSection(&g_lock); pushUndo();
  setStatus("New project from template"); }
static ExportOpts exportOpts(){ ExportOpts o; o.bits=g_exportBits; o.mono=g_exportMono;
  o.songMode=g_eng.songMode; o.startBar=0; o.endBar=16; return o; }
void doExport(){ static const char* fmts[6]={"wav","aiff","flac","midi","mp3","ogg"};
  const char* fmt=fmts[g_exportFmt];
  if(g_exportFmt>=4){ setStatus(std::string(fmt)+" export disabled: no codec bundled - choose WAV/AIFF/FLAC/MIDI in Browser"); return; }
  char path[MAX_PATH]={0};
  std::string f=std::string(fmt)+" File"; f.push_back(0); f+="*."; f+=fmt; f.push_back(0);
  f+="All Files"; f.push_back(0); f+="*.*"; f.push_back(0);
  if(!pickFile(true,f.c_str(),fmt,path,MAX_PATH)) return;
  setStatus("Exporting...");
  std::thread([p=std::string(path),fmt=std::string(fmt)]{
    Project copy; EnterCriticalSection(&g_lock); copy=g_proj; LeaveCriticalSection(&g_lock);
    IoResult r=exportAudio(copy,p.c_str(),fmt.c_str(),exportOpts());
    setStatus(r.ok?("Exported "+p):("Export failed: "+r.message)); }).detach(); }
void doExportStems(){ char path[MAX_PATH]={0};
  BROWSEINFOA bi={}; bi.hwndOwner=g_hwnd; bi.lpszTitle="Choose folder for stems";
  bi.ulFlags=BIF_RETURNONLYFSDIRS|BIF_NEWDIALOGSTYLE;
  LPITEMIDLIST pidl=SHBrowseForFolderA(&bi); if(!pidl) return;
  SHGetPathFromIDListA(pidl,path); CoTaskMemFree(pidl);
  setStatus("Exporting stems...");
  std::thread([p=std::string(path)]{
    Project copy; EnterCriticalSection(&g_lock); copy=g_proj; LeaveCriticalSection(&g_lock);
    IoResult r=exportStems(copy,p.c_str(),exportOpts());
    setStatus(r.ok?("Stems exported to "+p):("Stems failed: "+r.message)); }).detach(); }
void doImportAudio(int dest){ char path[MAX_PATH]={0};
  if(!pickFile(false,"Audio (WAV/AIFF/FLAC)\0*.wav;*.aiff;*.aif;*.flac\0All Files\0*.*\0","wav",path,MAX_PATH)) return;
  setStatus("Importing audio...");
  std::thread([p=std::string(path),dest]{
    AudioData au; IoResult r=importAudioFile(p.c_str(),au);
    if(!r.ok){ setStatus("Import failed: "+r.message); return; }
    EnterCriticalSection(&g_lock);
    if(dest==0){ g_proj.sampler=au; g_proj.playlist[9][0]=0;
      setStatus("Sampler loaded: "+au.name+" - play it from Piano Roll (Sampler)"); }
    else { int lane=dest-1; Take t; t.audio=au; t.startBar=0; g_proj.takes[lane].push_back(t);
      for(int b=0;b<16;b++) g_proj.playlist[10+lane][b]=0;
      setStatus("Audio imported to lane "+std::to_string(dest)+": "+au.name); }
    LeaveCriticalSection(&g_lock); pushUndo(); }).detach(); }
void doImportMidi(){ char path[MAX_PATH]={0};
  if(!pickFile(false,"MIDI File\0*.mid;*.midi\0All Files\0*.*\0","mid",path,MAX_PATH)) return;
  EnterCriticalSection(&g_lock);
  IoResult r=importMidi(g_proj,path,isMelodic(g_selChan)?g_selChan:5,g_pattern);
  LeaveCriticalSection(&g_lock);
  if(r.ok) pushUndo();
  setStatus(r.ok?("MIDI imported: "+r.message):("MIDI import failed: "+r.message)); }

// ---------- audio out ----------
static void audioLoop(){
  WAVEFORMATEX fmt={}; fmt.wFormatTag=WAVE_FORMAT_PCM; fmt.nChannels=2;
  fmt.nSamplesPerSec=SR; fmt.wBitsPerSample=16; fmt.nBlockAlign=4; fmt.nAvgBytesPerSec=SR*4;
  HWAVEOUT out=nullptr;
  if(waveOutOpen(&out,WAVE_MAPPER,&fmt,0,0,CALLBACK_NULL)!=MMSYSERR_NOERROR){
    setStatus("Audio device could not open - editing/export still work"); return; }
  WAVEOUTCAPSA caps={}; waveOutGetDevCapsA(WAVE_MAPPER,&caps,sizeof caps);
  g_audioName=std::string("Audio out: ")+caps.szPname+" (waveOut, buffer "+
    std::to_string(g_bufferFrames)+") - ASIO not included";
  const int NB=4; int FR=g_bufferFrames;
  std::vector<std::vector<int16_t>> bufs(NB,std::vector<int16_t>(FR*2));
  WAVEHDR hdr[4]={};
  for(int i=0;i<NB;i++){ hdr[i].lpData=(LPSTR)bufs[i].data(); hdr[i].dwBufferLength=FR*4;
    waveOutPrepareHeader(out,&hdr[i],sizeof(WAVEHDR)); hdr[i].dwFlags|=WHDR_DONE; }
  std::vector<float> tmp(FR*2); int cur=0;
  while(g_audioRun){ WAVEHDR&h=hdr[cur];
    if(!(h.dwFlags&WHDR_DONE)){ Sleep(2); continue; }
    EnterCriticalSection(&g_lock); g_eng.render(tmp.data(),FR); LeaveCriticalSection(&g_lock);
    for(int i=0;i<FR*2;i++){ float s=std::max(-1.0f,std::min(1.0f,tmp[i]));
      bufs[cur][i]=(int16_t)(s*32767); }
    h.dwFlags&=~WHDR_DONE; waveOutWrite(out,&h,sizeof(WAVEHDR)); cur=(cur+1)%NB; }
  waveOutReset(out);
  for(int i=0;i<NB;i++) waveOutUnprepareHeader(out,&hdr[i],sizeof(WAVEHDR));
  waveOutClose(out);
}
void restartAudio(){ g_audioRun=false; Sleep(120);
  g_audioRun=true; std::thread(audioLoop).detach();
  setStatus("Audio restarted, buffer "+std::to_string(g_bufferFrames)); }
// ---------- audio in (recording) ----------
static void inputLoop(){
  WAVEFORMATEX fmt={}; fmt.wFormatTag=WAVE_FORMAT_PCM; fmt.nChannels=2;
  fmt.nSamplesPerSec=SR; fmt.wBitsPerSample=16; fmt.nBlockAlign=4; fmt.nAvgBytesPerSec=SR*4;
  HWAVEIN in=nullptr;
  if(waveInOpen(&in,WAVE_MAPPER,&fmt,0,0,CALLBACK_NULL)!=MMSYSERR_NOERROR){
    setStatus("No input device - mic recording unavailable"); g_inputRun=false; return; }
  const int FR=1024,NB=4; static int16_t bufs[NB][FR*2]; WAVEHDR hdr[NB]={};
  for(int i=0;i<NB;i++){ hdr[i].lpData=(LPSTR)bufs[i]; hdr[i].dwBufferLength=FR*4;
    waveInPrepareHeader(in,&hdr[i],sizeof(WAVEHDR)); waveInAddBuffer(in,&hdr[i],sizeof(WAVEHDR)); }
  waveInStart(in);
  std::vector<float> tmp(FR*2); int cur=0;
  while(g_inputRun){ WAVEHDR&h=hdr[cur];
    if(!(h.dwFlags&WHDR_DONE)){ Sleep(2); continue; }
    int frames=h.dwBytesRecorded/4;
    for(int i=0;i<frames*2;i++) tmp[i]=bufs[cur][i]/32768.0f;
    EnterCriticalSection(&g_lock); g_eng.feedInput(tmp.data(),frames); LeaveCriticalSection(&g_lock);
    h.dwFlags&=~WHDR_DONE; h.dwBytesRecorded=0; waveInAddBuffer(in,&h,sizeof(WAVEHDR));
    cur=(cur+1)%NB; }
  waveInStop(in); waveInReset(in);
  for(int i=0;i<NB;i++) waveInUnprepareHeader(in,&hdr[i],sizeof(WAVEHDR));
  waveInClose(in);
}
bool inputRecording(){ return g_inputRun; }
void startInputRecording(){
  int lane=g_proj.ch[11].arm?1:0;
  EnterCriticalSection(&g_lock);
  g_eng.startCapture(g_eng.currentBar()); g_eng.recording=true;
  if(!g_eng.playing) g_eng.playing=true;
  LeaveCriticalSection(&g_lock);
  g_inputRun=true; std::thread(inputLoop).detach();
  setStatus("Recording input to Audio "+std::to_string(lane+1)+" - click Stop Input Rec when done"); }
void stopInputRecording(){ g_inputRun=false; Sleep(80);
  int lane=g_proj.ch[11].arm?1:0;
  EnterCriticalSection(&g_lock); g_eng.recording=false;
  bool ok=g_eng.finishCaptureToTake(lane);
  if(ok) for(int b=0;b<16;b++) g_proj.playlist[10+lane][b]=0;
  LeaveCriticalSection(&g_lock);
  if(ok) pushUndo();
  setStatus(ok?"Take recorded - comp it per bar below":"Nothing recorded (no input?)"); }
// ---------- MIDI in ----------
static void CALLBACK midiCb(HMIDIIN,UINT msg,DWORD_PTR,DWORD_PTR p1,DWORD_PTR){
  if(msg!=MIM_DATA) return; int status=p1&0xFF,note=(p1>>8)&0xFF,vel=(p1>>16)&0xFF;
  EnterCriticalSection(&g_lock); int ch=isMelodic(g_selChan)?g_selChan:5;
  if((status&0xF0)==0x90&&vel>0){ g_eng.liveNoteOn(ch,note,vel);
    if(g_recording&&g_eng.playing)
      g_proj.notes.push_back({ch,g_pattern,g_eng.currentStep(),4,note,vel}); }
  else if((status&0xF0)==0x80||((status&0xF0)==0x90&&vel==0)) g_eng.liveNoteOff(ch,note);
  LeaveCriticalSection(&g_lock); }
static void initMidi(){ if(midiInGetNumDevs()==0) return; MIDIINCAPS caps={};
  midiInGetDevCaps(0,&caps,sizeof caps);
  if(midiInOpen(&g_midi,0,(DWORD_PTR)midiCb,0,CALLBACK_FUNCTION)==MMSYSERR_NOERROR){
    midiInStart(g_midi); g_midiName=std::string("MIDI: ")+caps.szPname; } }

// ---------- v3: save copy / collect / fullscreen / dialogs / workspace layout ----------
void doSaveCopy(){ char path[MAX_PATH]={0};
  if(!pickFile(true,"AURVSTUDIO Project\0*.aurv\0All Files\0*.*\0","aurv",path,MAX_PATH)) return;
  EnterCriticalSection(&g_lock); bool ok=saveProject(g_proj,path); LeaveCriticalSection(&g_lock);
  setStatus(ok?std::string("Saved a copy to ")+path+" (current file unchanged)":"Save copy failed"); }
void doCollect(){ char path[MAX_PATH]={0};
  BROWSEINFOA bi={}; bi.hwndOwner=g_hwnd; bi.lpszTitle="Collect project files into folder";
  bi.ulFlags=BIF_RETURNONLYFSDIRS|BIF_NEWDIALOGSTYLE;
  LPITEMIDLIST pidl=SHBrowseForFolderA(&bi); if(!pidl) return;
  SHGetPathFromIDListA(pidl,path); CoTaskMemFree(pidl);
  std::string dir=path, proj=dir+"\\AURVSTUDIO-project.aurv";
  EnterCriticalSection(&g_lock); bool ok=saveProject(g_proj,proj.c_str());
  std::string title=g_proj.title; int takes=(int)g_proj.takes[0].size()+(int)g_proj.takes[1].size();
  bool hasSampler=!g_proj.sampler.lr.empty(); LeaveCriticalSection(&g_lock);
  FILE*f=fopen((dir+"\\collect.txt").c_str(),"w");
  if(f){ fprintf(f,"AURVSTUDIO 3.0 collected project\nTitle: %s\nProject file: AURVSTUDIO-project.aurv\n"
      "Audio takes embedded in project: %d\nSampler sample embedded: %s\n"
      "Source file: %s\n",title.c_str(),takes,hasSampler?"yes":"no",
      g_currentPath.empty()?"(unsaved)":g_currentPath.c_str()); fclose(f); }
  setStatus(ok?("Collected project + manifest into "+dir):"Collect failed"); }
static bool g_fullscreen=false; static RECT g_savedRect={}; static LONG g_savedStyle=0;
bool isFullscreen(){ return g_fullscreen; }
void toggleFullscreen(){ if(!g_hwnd) return;
  if(!g_fullscreen){ g_savedStyle=GetWindowLongA(g_hwnd,GWL_STYLE);
    GetWindowRect(g_hwnd,&g_savedRect);
    MONITORINFO mi={}; mi.cbSize=sizeof mi; GetMonitorInfoA(MonitorFromWindow(g_hwnd,MONITOR_DEFAULTTONEAREST),&mi);
    SetWindowLongA(g_hwnd,GWL_STYLE,WS_POPUP|WS_VISIBLE);
    SetWindowPos(g_hwnd,HWND_TOP,mi.rcMonitor.left,mi.rcMonitor.top,
      mi.rcMonitor.right-mi.rcMonitor.left,mi.rcMonitor.bottom-mi.rcMonitor.top,SWP_FRAMECHANGED);
    g_fullscreen=true;
  } else { SetWindowLongA(g_hwnd,GWL_STYLE,g_savedStyle);
    SetWindowPos(g_hwnd,nullptr,g_savedRect.left,g_savedRect.top,
      g_savedRect.right-g_savedRect.left,g_savedRect.bottom-g_savedRect.top,
      SWP_FRAMECHANGED|SWP_NOZORDER);
    g_fullscreen=false; } }
void showAbout(){ MessageBoxA(g_hwnd,
  "AURVSTUDIO 3.0\n\nA complete offline DAW in one Windows program: 16 channels "
  "(drums, bass, lead, pad, pluck, piano, sampler, 808, E.Piano, MultiSampler, "
  "percussion, 2 audio lanes), piano roll with arpeggiator and CC lane, playlist "
  "with markers and automation, mixer with buses, full FX rack with de-esser, "
  "audio recording/comping/editing, offline AI assistant, and WAV/AIFF/FLAC/MIDI export.\n\n"
  "Honest limits: no VST3 hosting, no ASIO, no MP3/OGG codecs in this build.",
  "About AURVSTUDIO",MB_OK|MB_ICONINFORMATION); }
void showManual(){ MessageBoxA(g_hwnd,
  "AURVSTUDIO 3.0 Manual (summary)\n\n"
  "Workspaces (toolbar/menu): Production, Beat Making, Recording, MIDI Composition, "
  "Audio Editing, Mixing, Mastering, Sound Design. Window > Save/Load Workspace Layout "
  "stores view+workspace+theme in AppData\\AURVSTUDIO\\workspace.txt.\n\n"
  "Tools: Select (drag notes), Draw (add), Paint (fill steps/notes, drag), Eraser "
  "(delete), Split (split note/clip at click), Mute (toggle channel mute), "
  "Automation (jumps to playlist automation lane).\n\n"
  "Channel Rack: 16 channels, drum steps + melodic note rows; click the 808 row to "
  "preview pitch. Piano Roll: arp controls, CC1 lane, humanize, transpose, scale "
  "highlight. Playlist: markers row (click add, right-click remove), track colour "
  "(header right-click), freeze (F box). Audio: reverse/normalize/fades/trim/stretch/"
  "pitch on the latest take. FX: de-esser frequency/threshold/on.\n\n"
  "Export WAV/AIFF/FLAC/MIDI + stems. MP3/OGG, VST3 and ASIO are not included.",
  "AURVSTUDIO Manual",MB_OK|MB_ICONINFORMATION); }
void showShortcuts(){ MessageBoxA(g_hwnd,
  "Keyboard shortcuts\n\n"
  "Space Play/Pause    Home Return to start    L Loop    M Metronome\n"
  "Ctrl+S Save    Ctrl+Shift+S Save As    Ctrl+O Open    Ctrl+N New    Ctrl+E Export\n"
  "Ctrl+Z Undo    Ctrl+Shift+Z / Ctrl+Y Redo\n"
  "Ctrl+C/X/V Copy/Cut/Paste    Ctrl+A Select all    Ctrl+D Duplicate    Delete Delete\n"
  "F11 Fullscreen    + / - Zoom    Tab Next view    X Mixer    1-4 Patterns A-D\n"
  "A-K Play notes    R Record arm    Z Octave down\n\n"
  "L and M are not piano keys, so they never clash with playing notes.",
  "AURVSTUDIO Shortcuts",MB_OK|MB_ICONINFORMATION); }
void showWhatsNew(){ MessageBoxA(g_hwnd,
  "What's new in AURVSTUDIO 3.0\n\n"
  "- Native menu bar (File..Help) and toolbar with tools + workspaces\n"
  "- 8 workspaces and a full Settings tab (12 categories)\n"
  "- 16 channels: 808, E.Piano, MultiSampler, Percussion added\n"
  "- Piano roll arpeggiator, CC1 lane, humanize/transpose\n"
  "- Playlist markers, track colours, freeze; mixer frozen indicator\n"
  "- Audio take editing: reverse, normalize, fades, trim, stretch, pitch\n"
  "- De-esser in the FX rack; black logo, professional dark theme\n"
  "- Shortcuts: Ctrl+Shift+S/Z, F11, +/-, Home, L, M",
  "What's New",MB_OK|MB_ICONINFORMATION); }
void saveWorkspaceLayout(){ FILE*f=fopen((appDataDir()+"\\workspace.txt").c_str(),"w");
  if(!f){ setStatus("Could not save workspace layout"); return; }
  fprintf(f,"%d %d %d %d %d %d %d %d %d\n",g_view,g_workspace,g_lightTheme?1:0,
    g_tool,g_snap,g_grid,g_zoom,g_showToolbar?1:0,g_showRuler?1:0); fclose(f);
  setStatus("Workspace layout saved (view, workspace, theme, tool, snap, grid, zoom)"); }
void loadWorkspaceLayout(){ FILE*f=fopen((appDataDir()+"\\workspace.txt").c_str(),"r");
  if(!f) return; int v=0,ws=0,th=0,tool=1,snap=1,grid=4,zoom=1,tb=1,rl=1;
  int n=fscanf(f,"%d %d %d %d %d %d %d %d %d",&v,&ws,&th,&tool,&snap,&grid,&zoom,&tb,&rl);
  fclose(f); if(n<3) return;
  g_view=std::max(0,std::min(7,v)); g_workspace=std::max(0,std::min(7,ws));
  g_lightTheme=th!=0; g_tool=std::max(0,std::min(6,tool));
  g_snap=(snap==2||snap==4||snap==8)?snap:1; g_grid=(grid==8||grid==16)?grid:4;
  g_zoom=std::max(0,std::min(4,zoom)); g_showToolbar=tb!=0; g_showRuler=rl!=0;
  setStatus("Workspace layout loaded from AppData\\AURVSTUDIO\\workspace.txt"); }
void resetWorkspaceLayout(){ g_lightTheme=false; g_tool=0; g_snap=1; g_grid=4; g_zoom=1;
  g_showToolbar=true; g_showRuler=true; applyWorkspace(0);
  setStatus("Workspace reset to Production defaults"); }

// ---------- native menu bar ----------
using MI=std::pair<const char*,int>;
static HMENU makeSub(std::initializer_list<MI> items){ HMENU m=CreatePopupMenu();
  for(auto&it:items){ if(it.second==0) AppendMenuA(m,MF_SEPARATOR,0,nullptr);
    else AppendMenuA(m,MF_STRING,(UINT_PTR)it.second,it.first); }
  return m; }
static void addTop(HMENU bar,const char*name,HMENU sub){
  AppendMenuA(bar,MF_POPUP,(UINT_PTR)sub,name); }
static HMENU buildMenu(){ HMENU bar=CreateMenu();
  { HMENU m=CreatePopupMenu();
    AppendMenuA(m,MF_STRING,MF_NEW,"New\tCtrl+N");
    addTop(m,"New from Template",makeSub({{"Demo Song",MF_TPL_DEMO},{"Empty",MF_TPL_EMPTY},
      {"EDM",MF_TPL_EDM},{"LoFi",MF_TPL_LOFI},{"Piano Ballad",MF_TPL_PIANO}}));
    AppendMenuA(m,MF_STRING,MF_OPEN,"Open...\tCtrl+O");
    HMENU rec=CreatePopupMenu();
    if(g_recent.empty()) AppendMenuA(rec,MF_STRING,MF_RECENT0,"(none yet)");
    for(size_t i=0;i<g_recent.size()&&i<6;i++)
      AppendMenuA(rec,MF_STRING,MF_RECENT0+(int)i,g_recent[i].c_str());
    addTop(m,"Recent Projects",rec);
    AppendMenuA(m,MF_STRING,MF_CLOSE,"Close Project");
    AppendMenuA(m,MF_SEPARATOR,0,nullptr);
    AppendMenuA(m,MF_STRING,MF_SAVE,"Save\tCtrl+S");
    AppendMenuA(m,MF_STRING,MF_SAVEAS,"Save As...\tCtrl+Shift+S");
    AppendMenuA(m,MF_STRING,MF_SAVECOPY,"Save a Copy...");
    AppendMenuA(m,MF_SEPARATOR,0,nullptr);
    addTop(m,"Import",makeSub({{"Audio to Sampler",MF_IMP_SAMPLER},{"Audio to Lane 1",MF_IMP_A1},
      {"Audio to Lane 2",MF_IMP_A2},{"MIDI File...",MF_IMP_MIDI},{"Project (.aurv)...",MF_IMP_PROJECT}}));
    addTop(m,"Export",makeSub({{"WAV...",MF_EXP_WAV},{"AIFF...",MF_EXP_AIFF},{"FLAC...",MF_EXP_FLAC},
      {"MIDI...",MF_EXP_MIDI},{"MP3 (no codec)",MF_EXP_MP3},{"OGG (no codec)",MF_EXP_OGG},
      {"Stems (folder)...",MF_EXP_STEMS}}));
    AppendMenuA(m,MF_STRING,MF_COLLECT,"Collect Project Files...");
    AppendMenuA(m,MF_SEPARATOR,0,nullptr);
    AppendMenuA(m,MF_STRING,MF_INFO,"Project Info");
    AppendMenuA(m,MF_STRING,MF_SETTINGS,"Settings");
    AppendMenuA(m,MF_STRING,MF_PREFS,"Preferences");
    AppendMenuA(m,MF_SEPARATOR,0,nullptr);
    AppendMenuA(m,MF_STRING,MF_EXIT,"Exit");
    addTop(bar,"File",m); }
  addTop(bar,"Edit",makeSub({{"Undo\tCtrl+Z",ME_UNDO},{"Redo\tCtrl+Shift+Z",ME_REDO},{"-",0},
    {"Cut\tCtrl+X",ME_CUT},{"Copy\tCtrl+C",ME_COPY},{"Paste\tCtrl+V",ME_PASTE},
    {"Delete\tDel",ME_DELETE},{"Duplicate\tCtrl+D",ME_DUPLICATE},{"-",0},
    {"Select All\tCtrl+A",ME_SELECTALL},{"Deselect",ME_DESELECT},{"-",0},
    {"Quantize",ME_QUANTIZE},{"Humanize",ME_HUMANIZE},
    {"Transpose +1",ME_TRANSPOSE_UP},{"Transpose -1",ME_TRANSPOSE_DN},{"-",0},
    {"Keyboard Shortcuts",ME_SHORTCUTS}}));
  { HMENU m=makeSub({{"Channel Rack",MV_RACK},{"Piano Roll",MV_PIANO},{"Playlist",MV_PLAYLIST},
      {"Mixer\tX",MV_MIXER},{"FX Rack",MV_FX},{"Audio / Recording",MV_AUDIO},
      {"Browser",MV_BROWSER},{"Settings",MV_SETTINGS},{"-",0},
      {"Fullscreen\tF11",MV_FULLSCREEN},{"Zoom In\t+",MV_ZOOMIN},{"Zoom Out\t-",MV_ZOOMOUT},
      {"Zoom Reset",MV_ZOOMRESET},{"Grid",MV_GRID},{"Snap",MV_SNAP},
      {"Ruler / Markers",MV_RULER},{"Toolbar",MV_TOOLBAR},{"-",0},
      {"Customize Toolbar...",MV_CUSTOMIZE}});
    HMENU ws=CreatePopupMenu();
    const char* wsn[8]={"Production","Beat Making","Recording","MIDI Composition",
      "Audio Editing","Mixing","Mastering","Sound Design"};
    for(int i=0;i<8;i++) AppendMenuA(ws,MF_STRING,MV_WS0+i,wsn[i]);
    addTop(m,"Workspaces",ws); addTop(bar,"View",m); }
  addTop(bar,"Track",makeSub({{"Add Audio Track",MT_ADD_AUDIO},{"Add MIDI Track",MT_ADD_MIDI},
    {"Add Instrument Track",MT_ADD_INST},{"Add Group Track",MT_ADD_GROUP},
    {"Add Bus",MT_ADD_BUS},{"Add Automation Track",MT_ADD_AUTO},
    {"Add Folder Track",MT_ADD_FOLDER},{"-",0},{"Duplicate Track",MT_DUPLICATE},
    {"Delete Track",MT_DELETE},{"Rename Track",MT_RENAME},{"-",0},
    {"Group Tracks",MT_GROUP},{"Ungroup Tracks",MT_UNGROUP},{"-",0},
    {"Freeze Track",MT_FREEZE},{"Bounce Track (stems)",MT_BOUNCE},
    {"Render Track (WAV mix)",MT_RENDER},{"Track Properties",MT_PROPS}}));
  addTop(bar,"Event",makeSub({{"Split",MEV_SPLIT},{"Join",MEV_JOIN},{"Crop",MEV_CROP},
    {"Trim",MEV_TRIM},{"Reverse",MEV_REVERSE},{"Normalize",MEV_NORMALIZE},
    {"Fade In",MEV_FADEIN},{"Fade Out",MEV_FADEOUT},{"-",0},{"Quantize",MEV_QUANTIZE},
    {"Transpose +12",MEV_TRANSPOSE},{"Time Stretch x1.25",MEV_STRETCH},
    {"Pitch Shift +2",MEV_PITCH},{"Consolidate",MEV_CONSOLIDATE},
    {"Duplicate",MEV_DUPLICATE},{"Properties",MEV_PROPS}}));
  addTop(bar,"Audio",makeSub({{"Audio Connections",MA_CONNECTIONS},
    {"Device Settings (restart)",MA_DEVICE},{"Input",MA_INPUT},{"Output",MA_OUTPUT},
    {"Buffer Size (cycle)",MA_BUFFER},{"Sample Rate",MA_SAMPLERATE},{"-",0},
    {"Processing (FX Rack)",MA_PROCESSING},{"Recording",MA_RECORDING},
    {"Monitoring",MA_MONITORING},{"Analysis (latest take)",MA_ANALYSIS}}));
  addTop(bar,"MIDI",makeSub({{"MIDI Input",MM_INPUT},{"MIDI Output",MM_OUTPUT},
    {"MIDI Editor",MM_EDITOR},{"Piano Roll",MM_PIANOROLL},{"-",0},
    {"Quantize",MM_QUANTIZE},{"Humanize",MM_HUMANIZE},{"Velocity Scale",MM_VELOCITY},
    {"Transpose +1",MM_TRANSPOSE},{"Transform (invert)",MM_TRANSFORM},{"-",0},
    {"Import MIDI...",MM_IMPORT},{"Export MIDI...",MM_EXPORT}}));
  addTop(bar,"Studio",makeSub({{"Plugin Manager",MS_PLUGINS},
    {"Instrument Library",MS_INSTRUMENTS},{"Effect Library",MS_EFFECTS},
    {"Sound Library",MS_SOUNDS},{"Preset Browser (FX)",MS_PRESETS},
    {"Audio Library",MS_AUDIOLIB},{"MIDI Library",MS_MIDILIB},{"-",0},
    {"Control Surfaces",MS_SURFACES},{"External Instruments",MS_EXTERNAL}}));
  addTop(bar,"Transport",makeSub({{"Play",MTR_PLAY},{"Pause\tSpace",MTR_PAUSE},
    {"Stop",MTR_STOP},{"Record\tR",MTR_RECORD},{"Loop\tL",MTR_LOOP},
    {"Metronome\tM",MTR_METRO},{"Countdown",MTR_COUNTDOWN},{"Punch In/Out",MTR_PUNCH},{"-",0},
    {"Return to Start\tHome",MTR_RETURN},{"Go to Next Marker",MTR_GOTOMARKER},{"-",0},
    {"Tempo +1",MTR_TEMPO_UP},{"Tempo -1",MTR_TEMPO_DN},{"Time Signature",MTR_TIMESIG}}));
  { HMENU m=makeSub({{"New Window (next workspace)",MW_NEW},{"Close View",MW_CLOSE},
      {"Minimize",MW_MIN},{"Maximize / Restore",MW_MAX},{"Arrange",MW_ARRANGE},{"-",0},
      {"Reset Workspace",MW_RESETWS},{"Save Workspace Layout",MW_SAVEWS},
      {"Load Workspace Layout",MW_LOADWS}});
    HMENU ws=CreatePopupMenu();
    const char* wsn[8]={"Production","Beat Making","Recording","MIDI Composition",
      "Audio Editing","Mixing","Mastering","Sound Design"};
    for(int i=0;i<8;i++) AppendMenuA(ws,MF_STRING,MV_WS0+i,wsn[i]);
    addTop(m,"Workspaces",ws); addTop(bar,"Window",m); }
  addTop(bar,"Help",makeSub({{"Manual",MH_MANUAL},{"Documentation",MH_DOCS},
    {"Keyboard Shortcuts",MH_SHORTCUTS},{"Tutorials",MH_TUTORIALS},
    {"What's New",MH_WHATSNEW},{"Check for Updates",MH_UPDATES},
    {"Report Bug",MH_BUG},{"-",0},{"About AURVSTUDIO",MH_ABOUT}}));
  return bar; }
void rebuildMenu(){ if(!g_hwnd) return; HMENU old=GetMenu(g_hwnd);
  SetMenu(g_hwnd,buildMenu()); DrawMenuBar(g_hwnd);
  if(old) DestroyMenu(old); }

static LRESULT CALLBACK wndProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
  RECT rc; GetClientRect(hwnd,&rc); int W=rc.right,H=rc.bottom;
  switch(msg){
    case WM_PAINT: paint(hwnd); return 0;
    case WM_COMMAND: menuCommand(LOWORD(wp)); InvalidateRect(hwnd,nullptr,FALSE); return 0;
    case WM_CLOSE: DestroyWindow(hwnd); return 0;
    case WM_TIMER: tick();
      if(++g_autosaveTick>=1800){ g_autosaveTick=0; // ~60s at 33ms
        EnterCriticalSection(&g_lock);
        saveProject(g_proj,(appDataDir()+"\\autosave.aurv").c_str());
        LeaveCriticalSection(&g_lock); }
      InvalidateRect(hwnd,nullptr,FALSE); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_LBUTTONDOWN: SetCapture(hwnd); onClick(LOWORD(lp),HIWORD(lp),false,W,H); break;
    case WM_RBUTTONDOWN: onClick(LOWORD(lp),HIWORD(lp),true,W,H); break;
    case WM_MOUSEMOVE: onMouseMove(LOWORD(lp),HIWORD(lp)); break;
    case WM_LBUTTONUP: onMouseUp(); ReleaseCapture(); break;
    case WM_MOUSEWHEEL: onWheel(GET_WHEEL_DELTA_WPARAM(wp)); break;
    case WM_DROPFILES:{ HDROP d=(HDROP)wp; char path[MAX_PATH]={0};
      if(DragQueryFileA(d,0,path,MAX_PATH)){
        std::string p=path;
        if(p.size()>5&&p.substr(p.size()-5)==".aurv") doLoad(path);
        else { /* audio drop -> sampler via import thread path */ 
          std::thread([p]{ AudioData au; IoResult r=importAudioFile(p.c_str(),au);
            if(r.ok){ EnterCriticalSection(&g_lock); g_proj.sampler=au;
              LeaveCriticalSection(&g_lock); setStatus("Sampler loaded: "+au.name); }
            else setStatus("Drop import failed: "+r.message); }).detach(); } }
      DragFinish(d); break; }
    case WM_KEYDOWN: onKey(wp,lp,true); break;
    case WM_KEYUP: onKey(wp,lp,false); break;
    case WM_DESTROY: g_audioRun=false; g_inputRun=false;
      if(g_midi){ midiInStop(g_midi); midiInClose(g_midi); }
      PostQuitMessage(0); return 0;
  }
  InvalidateRect(hwnd,nullptr,FALSE);
  return DefWindowProcA(hwnd,msg,wp,lp);
}
} // namespace app
int WINAPI WinMain(HINSTANCE inst,HINSTANCE,LPSTR cmd,int show){
  using namespace app;
  InitializeCriticalSection(&g_lock); g_eng.proj=&g_proj; g_eng.fx.p=&g_proj.fx;
  CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
  loadRecent(); loadWorkspaceLayout();
  bool autoPlay=false; std::string openPath;
  if(cmd){ std::string c=cmd;
    if(c.find("--play")!=std::string::npos)autoPlay=true;
    if(c.find("--piano")!=std::string::npos)g_view=1;
    if(c.find("--mixer")!=std::string::npos)g_view=3;
    size_t p=c.find(".aurv"); if(p!=std::string::npos){ size_t s=c.rfind(' ',p);
      openPath=c.substr(s==std::string::npos?0:s+1,p+5-(s==std::string::npos?0:s+1));
      if(!openPath.empty()&&openPath.front()=='"')openPath.erase(openPath.begin()); } }
  WNDCLASSA wc={}; wc.lpfnWndProc=wndProc; wc.hInstance=inst; wc.lpszClassName="AURVSTUDIO";
  wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
  wc.hIcon=LoadIconA(inst,MAKEINTRESOURCEA(1));
  wc.hbrBackground=(HBRUSH)GetStockObject(BLACK_BRUSH);
  RegisterClassA(&wc);
  g_hwnd=CreateWindowA("AURVSTUDIO","AURVSTUDIO 3.0",WS_OVERLAPPEDWINDOW,
    CW_USEDEFAULT,CW_USEDEFAULT,1560,920,nullptr,nullptr,inst,nullptr);
  DragAcceptFiles(g_hwnd,TRUE); rebuildMenu();
  ShowWindow(g_hwnd,show); UpdateWindow(g_hwnd);
  // autosave recovery
  { std::string as=appDataDir()+"\\autosave.aurv";
    if(openPath.empty()&&GetFileAttributesA(as.c_str())!=INVALID_FILE_ATTRIBUTES)
      setStatus("Autosave found in AppData\\AURVSTUDIO - open it from Browser/Recent if needed. Demo loaded."); }
  if(!openPath.empty()) doLoad(openPath.c_str());
  pushUndo();
  initMidi(); g_audioRun=true; std::thread(audioLoop).detach();
  if(autoPlay) g_eng.playing=true;
  SetTimer(g_hwnd,1,33,nullptr);
  MSG m; while(GetMessageA(&m,nullptr,0,0)>0){ TranslateMessage(&m); DispatchMessageA(&m); }
  return 0;
}
