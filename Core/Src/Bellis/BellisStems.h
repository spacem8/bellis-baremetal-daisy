/*
 * TDM (drums) + TES (sequencer) stems — sketch_mar20b parity.
 * Step clock: bellisRhythmSectionAdvanceOneSample(); on wrap call bellisStemsOnStepBoundary().
 */
#ifndef BELLIS_STEMS_H
#define BELLIS_STEMS_H

#include "main.h"
#include <cstddef>
#include <cstdint>

void bellisStemsInit(float sr);
/** After freeze snapshot copies rec → play_buffer: reset seq read pointers (mar20b). */
void bellisStemsOnFreezeSnapshot();
/** On step wrap only: Euclidean triggers, Coltrane / speed_v1..4 (mar20b). */
void bellisStemsOnStepBoundary();
/** Per-sample drum synth sum (0 if !drum_active, with env decay). */
float bellisStemsDrumMixSample();
/** Per-sample seq: efter freeze = fire sinus (pitch fra snapshot); før freeze = 0. + env decay. */
float bellisStemsSeqRawSample();
/** DSP API consistency: render drum/seq stems for one sample. */
void bellisStemsProcessFrame(float* drum_mix_out, float* seq_raw_out);
/** DSP API consistency: render drum/seq stems for a block. */
void bellisStemsProcessBlock(float* drum_mix_out, float* seq_raw_out, size_t frames);

#endif
