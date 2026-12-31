// AURVSTUDIO app/UI shared state
#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string>
#include <vector>
#include "../core/model.h"
#include "../audio/engine.h"
#include "../io/io.h"

namespace app {
extern aurv::Project g_proj;
extern aurv::Engine g_eng;
extern CRITICAL_SECTION g_lock;
extern HWND g_hwnd;
extern std::string g_status, g_midiName, g_audioName, g_currentPath;
extern bool g_recording, g_lightTheme, g_scaleHighlight;
extern int g_view, g_selChan, g_pattern, g_octave, g_pianoTop;
extern int g_bufferFrames;
extern std::vector<std::string> g_recent;
// v3 UI state
extern int g_workspace;   // 0 Production 1 Beat 2 Recording 3 MIDI 4 AudioEdit 5 Mixing 6 Mastering 7 SoundDesign
extern int g_tool;        // 0 Select 1 Draw 2 Paint 3 Eraser 4 Split 5 Mute 6 Automation
extern int g_snap;        // snap step size in 16ths: 1,2,4,8
extern int g_grid;        // grid emphasis divisor: 4,8,16 steps
extern int g_zoom;        // 0..4 (1 = 100%)
extern int g_settingsCat; // 0..11 Settings view category
extern bool g_showToolbar, g_showRuler, g_monitoring, g_selectAll, g_ccLane;

// Menu command IDs (native menu bar in main.cpp -> menuCommand in ui.cpp)
enum MenuId {
  MF_NEW=1000,MF_OPEN,MF_CLOSE,MF_SAVE,MF_SAVEAS,MF_SAVECOPY,MF_COLLECT,MF_INFO,
  MF_SETTINGS,MF_PREFS,MF_EXIT,
  MF_TPL_DEMO=1020,MF_TPL_EMPTY,MF_TPL_EDM,MF_TPL_LOFI,MF_TPL_PIANO,
  MF_RECENT0=1030, // +0..5 dynamic recent projects
  MF_IMP_SAMPLER=1040,MF_IMP_A1,MF_IMP_A2,MF_IMP_MIDI,MF_IMP_PROJECT,
  MF_EXP_WAV=1050,MF_EXP_AIFF,MF_EXP_FLAC,MF_EXP_MIDI,MF_EXP_MP3,MF_EXP_OGG,MF_EXP_STEMS,
  ME_UNDO=1100,ME_REDO,ME_CUT,ME_COPY,ME_PASTE,ME_DELETE,ME_DUPLICATE,
  ME_SELECTALL,ME_DESELECT,ME_QUANTIZE,ME_HUMANIZE,ME_TRANSPOSE_UP,ME_TRANSPOSE_DN,ME_SHORTCUTS,
  MV_RACK=1200,MV_PIANO,MV_PLAYLIST,MV_MIXER,MV_FX,MV_AUDIO,MV_BROWSER,MV_SETTINGS,
  MV_FULLSCREEN,MV_ZOOMIN,MV_ZOOMOUT,MV_ZOOMRESET,MV_GRID,MV_SNAP,MV_RULER,MV_TOOLBAR,MV_CUSTOMIZE,
  MV_WS0=1220, // +0..7 workspaces (also reused in Window menu)
  MT_ADD_AUDIO=1300,MT_ADD_MIDI,MT_ADD_INST,MT_ADD_GROUP,MT_ADD_BUS,MT_ADD_AUTO,MT_ADD_FOLDER,
  MT_DUPLICATE,MT_DELETE,MT_RENAME,MT_GROUP,MT_UNGROUP,MT_FREEZE,MT_BOUNCE,MT_RENDER,MT_PROPS,
  MEV_SPLIT=1400,MEV_JOIN,MEV_CROP,MEV_TRIM,MEV_REVERSE,MEV_NORMALIZE,MEV_FADEIN,MEV_FADEOUT,
  MEV_QUANTIZE,MEV_TRANSPOSE,MEV_STRETCH,MEV_PITCH,MEV_CONSOLIDATE,MEV_DUPLICATE,MEV_PROPS,
  MA_CONNECTIONS=1500,MA_DEVICE,MA_INPUT,MA_OUTPUT,MA_BUFFER,MA_SAMPLERATE,
  MA_PROCESSING,MA_RECORDING,MA_MONITORING,MA_ANALYSIS,
  MM_INPUT=1600,MM_OUTPUT,MM_EDITOR,MM_PIANOROLL,MM_QUANTIZE,MM_HUMANIZE,
  MM_VELOCITY,MM_TRANSPOSE,MM_TRANSFORM,MM_IMPORT,MM_EXPORT,
  MS_PLUGINS=1700,MS_INSTRUMENTS,MS_EFFECTS,MS_SOUNDS,MS_PRESETS,
  MS_AUDIOLIB,MS_MIDILIB,MS_SURFACES,MS_EXTERNAL,
  MTR_PLAY=1800,MTR_PAUSE,MTR_STOP,MTR_RECORD,MTR_LOOP,MTR_METRO,MTR_COUNTDOWN,
  MTR_PUNCH,MTR_RETURN,MTR_GOTOMARKER,MTR_TEMPO_UP,MTR_TEMPO_DN,MTR_TIMESIG,
  MW_NEW=1900,MW_CLOSE,MW_MIN,MW_MAX,MW_ARRANGE,MW_RESETWS,MW_SAVEWS,MW_LOADWS,
  MH_MANUAL=2000,MH_DOCS,MH_SHORTCUTS,MH_TUTORIALS,MH_WHATSNEW,MH_UPDATES,MH_BUG,MH_ABOUT
};

// platform / file actions (main.cpp)
void setStatus(const std::string&s);
void pushUndo();
void doUndo(); void doRedo();
void doSave(bool saveAs=false);
void doSaveCopy();
void doCollect();
void doLoad(const char*preset=nullptr);
void doExport(); void doExportStems();
void doImportAudio(int dest); //0 sampler 1 audio1 2 audio2
void doImportMidi();
void doNew(int templ);
void restartAudio();
void startInputRecording(); void stopInputRecording();
bool inputRecording();
void toggleFullscreen();
bool isFullscreen();
void showAbout(); void showManual(); void showShortcuts(); void showWhatsNew();
void saveWorkspaceLayout(); void loadWorkspaceLayout(); void resetWorkspaceLayout();
void rebuildMenu(); // refresh native menu (recent projects)
// ui (ui.cpp)
void paint(HWND hwnd);
void onClick(int mx,int my,bool right,int W,int H);
void onMouseMove(int mx,int my);
void onMouseUp();
void onWheel(int delta);
void onKey(WPARAM wp,LPARAM lp,bool down);
void tick(); // animation/autosave housekeeping, called ~30fps
void menuCommand(int id);
void applyWorkspace(int ws);
extern int g_exportFmt; //0 wav 1 aiff 2 flac 3 midi 4 mp3(disabled) 5 ogg(disabled)
extern int g_exportBits; extern bool g_exportMono;
} // namespace app
