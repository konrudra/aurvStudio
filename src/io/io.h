// AURVSTUDIO v3 file IO: project, WAV/AIFF/FLAC(verbatim)/MIDI import-export,
// audio edit operations
#pragma once
#include "../core/model.h"
namespace aurv {
// Project (.aurv AURVSTUDIO3 text; loads AURVWAVE2 and AURVWAVE1 too, with
// v3 fields defaulted). Audio takes/sampler embedded as base64 PCM16.
bool saveProject(const Project&p,const char*path);
bool loadProject(Project&p,const char*path);
std::string serializeProject(const Project&p);
bool deserializeProject(Project&p,const std::string&s);

struct ExportOpts{ int bits=16; bool mono=false; int sampleRate=44100;
    int startBar=0, endBar=16; bool songMode=true; int stemChannel=-1; };
struct IoResult{ bool ok=false; std::string message; };
// Render+write. format: "wav","aiff","flac","midi". mp3/ogg return ok=false with explanation.
IoResult exportAudio(Project&p,const char*path,const char*format,const ExportOpts&opt);
IoResult exportStems(Project&p,const char*dirPath,const ExportOpts&opt); // one WAV per used channel
// Import audio file into AudioData (wav/aiff/flac-verbatim). mp3/ogg/flac-compressed -> explanation.
IoResult importAudioFile(const char*path,AudioData&out);
// MIDI
IoResult exportMidi(Project&p,const char*path);
IoResult importMidi(Project&p,const char*path,int channel,int pattern);
// helpers exposed for tests
IoResult writeWavFile(const char*path,const std::vector<float>&lr,int sr,int bits,bool mono);
IoResult writeAiffFile(const char*path,const std::vector<float>&lr,int sr,int bits,bool mono);
IoResult writeFlacFile(const char*path,const std::vector<float>&lr,int sr,int bits,bool mono);
std::vector<float> renderProject(Project&p,const ExportOpts&opt,int&outSr);

// ---- v3 audio edit operations (in place, interleaved stereo AudioData) ----
// All are no-ops on empty audio; invalid parameters leave the audio unchanged
// (documented per function). Sample rate / name are preserved.
void reverseAudio(AudioData&a);                          // reverse frame order
void normalizeAudio(AudioData&a,float targetDb=-1.0f);   // peak -> targetDb (clamped -60..0)
void fadeAudio(AudioData&a,bool fadeIn,float seconds);   // linear fade at start/end
void trimAudio(AudioData&a,double startSec,double endSec); // keep [start,end), clamped
// Linear-resample time stretch: factor > 1 = longer/slower, pitch drops with
// it (factor clamped 0.1..8). This is varispeed, not pitch-preserving stretch.
void timeStretchAudio(AudioData&a,double factor);
// Pitch shift by semitones at (near-)constant length: granular overlap-add
// time-stretch followed by resampling. Simple quality: audible graininess on
// polyphonic material, fine for loops/vocals sketches. Semis clamped -24..24.
void pitchShiftAudio(AudioData&a,int semis);
} // namespace aurv
