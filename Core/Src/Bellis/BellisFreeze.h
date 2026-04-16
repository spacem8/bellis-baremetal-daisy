/*
 * BellisFreeze — FS1 (tip uden ring): samme kerne som sketch_mar20b
 * (ringbuffer → snapshot til play_buffer → 4 lag med readLoopSpeed + flanger + trem → wet-stem).
 */
#ifndef BELLIS_FREEZE_H
#define BELLIS_FREEZE_H

#include "main.h"
#include <stdint.h>

#ifndef BELLIS_MIX_STEM_GAIN_FREEZE
#define BELLIS_MIX_STEM_GAIN_FREEZE 3.4f
#endif
#ifndef BELLIS_WET_MERGE_TANH_IN
#define BELLIS_WET_MERGE_TANH_IN 0.76f
#endif
#ifndef BELLIS_LOOP_EQUAL_POWER_XFADE
#define BELLIS_LOOP_EQUAL_POWER_XFADE 0
#endif

/** Loop-længder til TES readLoopSpeed (samme som interne L1/L2 i BellisFreeze.cpp). */
#ifndef BELLIS_FREEZE_LOOP_L1
#define BELLIS_FREEZE_LOOP_L1 12011
#define BELLIS_FREEZE_LOOP_L2 10103
#define BELLIS_FREEZE_LOOP_L3 8231
#define BELLIS_FREEZE_LOOP_L4 6421
#endif

void bellisFreezeInit(float sample_rate);
/**
 * Start af audio callback: kopierer rec→play ved snapshot (som mar20b øverst i MyCallback).
 * block_samples = size; mix_blend_target = mixBlend.value; bpm = encTempo (clampes udefra).
 */
void bellisFreezeAudioBlockBegin(size_t block_samples, float mix_blend_target, float bpm);
/** Én gang pr. sample: skriv mono pre-fx (linje ind / testtone) i ring — som mar20b rec_buffer[rec_ptr]. */
void bellisFreezeWriteRec(float sig_pre_fx_mono);
/** Læs fra play_buffer som TES (samme readLoopSpeed som freeze/seq i sketch_mar20b). */
float bellisFreezeReadSeqLoop(float& ptr, int loop_len, float speed, float xfade_len);

/** True efter første freeze (FS1); play_buffer har da reel lyd. Bruges i TES til at undgå resonante filtre på ren nul (denormal/CPU-spike → USB timeout). */
bool bellisFreezeIsActive();

/**
 * Grundtone (Hz) for TES efter sidste freeze-snapshot — estimeret én gang fra play_buffer (TES kører ikke længere granular gennem samme buffer).
 */
float bellisFreezeTesPitchHz();

/**
 * Freeze-stem til play-bus: returnerer lineært bidrag (før fælles wet-tanh). sætter wf = glattet mixBlend.
 */
float bellisFreezeWetLinear(float& wf_out);
void bellisFreezeLoopPoll();

#endif
