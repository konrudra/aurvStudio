// AURVSTUDIO v3 offline AI music assistant (rule/statistical models, no cloud, no fake AI)
// Generators also write the v3 channels: 808 follows bass roots, electric
// piano doubles chords, percussion joins the beat.
#pragma once
#include "../core/model.h"
namespace aurv { namespace ai {
// All generators are deterministic for a given seed and respect project scale/tempo.
// style: 0 pop 1 edm 2 lofi 3 cinematic
std::string generateChords(Project&p,int pattern,int style,uint32_t seed);
std::string generateMelody(Project&p,int channel,int pattern,int style,uint32_t seed);
std::string generateBeat(Project&p,int pattern,int style,uint32_t seed);
std::string generateBassline(Project&p,int pattern,int style,uint32_t seed);
// Snap notes to grid (strength 0..1) and into scale; returns summary.
std::string smartQuantize(Project&p,int channel,int pattern,float strength);
// Analyze channel activity/spectrum role -> set vol/pan/sends/bus. Returns explanation.
std::string autoMix(Project&p);
// Analyze density/roles -> set master FX (EQ/comp/limiter/reverb/widener). Returns explanation.
std::string autoMaster(Project&p);
// Full arrangement: chords+melody+bass+beat across patterns + playlist layout.
std::string generateSong(Project&p,int style,uint32_t seed);
}} // namespace aurv::ai
