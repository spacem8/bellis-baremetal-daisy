#ifndef BELLIS_BASS_SYNTH_H
#define BELLIS_BASS_SYNTH_H

#include <cstddef>
#include <cstdint>

void bellisBassSynthInit(float sample_rate_hz);
/** Kald ved freeze snapshot: nulstil SVF (undgå pathologisk state + giver kendt start efter 0-input bypass). */
void bellisBassSynthReset();

/** Process a granular freeze slice through the TES Moog Ladder filter envelope */
float bellisBassSynthProcessLane(int lane, float raw_sig, float env_gate);
/** DSP API consistency: block wrapper over lane processor. */
void bellisBassSynthProcessLaneBlock(int lane, const float* in, const float* env_gate, float* out, size_t frames);

#endif
