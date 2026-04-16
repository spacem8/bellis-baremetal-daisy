/*
 * Play-bus som mar20b: tre-led wet-merge (trommer / seq / freeze) → tanh → adaptiv headroom, dry-drive, bus tanh — nød-peak limiter.
 */
#ifndef BELLIS_PLAY_BUS_H
#define BELLIS_PLAY_BUS_H

#include "main.h"
#include <cstddef>
#include <cstdint>

#ifndef BELLIS_BUS_HEADROOM_SMOOTH_COEF
#define BELLIS_BUS_HEADROOM_SMOOTH_COEF 0.009f
#endif
#ifndef BELLIS_BUS_DRYDRIVE_SMOOTH_COEF
#define BELLIS_BUS_DRYDRIVE_SMOOTH_COEF 0.009f
#endif
#ifndef BELLIS_WET_MERGE_TANH_IN
#define BELLIS_WET_MERGE_TANH_IN 0.76f
#endif
#ifndef BELLIS_BUS_TANH_SOFTEN
#define BELLIS_BUS_TANH_SOFTEN 0.98f
#endif
#ifndef BELLIS_EMERG_THRESHOLD
#define BELLIS_EMERG_THRESHOLD 0.85f
#endif
#ifndef BELLIS_EMERG_LIMIT_ATTACK_COEF
#define BELLIS_EMERG_LIMIT_ATTACK_COEF 0.40f
#endif
#ifndef BELLIS_EMERG_LIMIT_RELEASE_COEF
#define BELLIS_EMERG_LIMIT_RELEASE_COEF 0.004f
#endif

/* Samme defaults som sketch_mar20b (undgå “forbedrede” højere gains → hårdere tanh/clip). */
#ifndef BELLIS_MIX_STEM_GAIN_DRUM
#define BELLIS_MIX_STEM_GAIN_DRUM 0.44f
#endif
#ifndef BELLIS_MIX_STEM_GAIN_SEQ
#define BELLIS_MIX_STEM_GAIN_SEQ 3.2f
#endif

/** 1 = trommer tæller ikke som “drum_stem_audible” → bus_gain 0.44 (som mar20b default); 0 = 0.33 når trommer kører. */
#ifndef BELLIS_DISABLE_TDM_AUDIO
#define BELLIS_DISABLE_TDM_AUDIO 0
#endif

void bellisPlayBusInit();
/** Efter Init: match glattere til nuværende mix (undgå første blok “zip”). */
void bellisPlayBusSyncTargets(float mix_drums, float mix_seq);
/** Kald start af audio-blok (før pr.-sample loop). */
void bellisPlayBusBlockBegin(size_t block_samples, float mix_drums_tgt, float mix_seq_tgt);
/**
 * wet_linear_freeze: wf * G_FREEZE * freeze_raw fra bellisFreezeWetLinear.
 * drum_mix / seq_raw: rå stems før mix-gain (som mar20b).
 */
void bellisPlayBusProcessMono(float& dry_io, float wet_linear_freeze, float wf, float enc_fuzz, float enc_swell,
                              float enc_trem, float enc_flanger, float drum_mix, float seq_raw,
                              bool drum_stem_audible, float guitar_duck_tgt);
/** DSP API consistency: block wrapper over mono play-bus processor. */
void bellisPlayBusProcessMonoBlock(float* io, const float* wet_linear_freeze, const float* wf, const float* enc_fuzz,
                                   const float* enc_swell, const float* enc_trem, const float* enc_flanger,
                                   const float* drum_mix, const float* seq_raw, bool drum_stem_audible,
                                   float guitar_duck_tgt, size_t frames);

#endif
