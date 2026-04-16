#include "BellisStems.h"
#include "BellisFreeze.h"
#include "BellisPlayEncoders.h"
#include "BellisRhythmSection.h"
#include "BellisDrumSynth.h"
#include "main.h"
#include <cstdint>
#include <cmath>

#ifndef PI
#define PI 3.14159265f
#endif

static float kick_env = 0.0f, kick_pitch_env = 0.0f, kick_phase = 0.0f;
static float snare_env = 0.0f, snare_noise_env = 0.0f, snare_phase = 0.0f;
static float hh_env = 0.0f;
static float hh_tss_env = 0.0f;
static float perc_env = 0.0f, perc_pitch_env = 0.0f, perc_phase = 0.0f;
static float last_hh_raw = 0.0f;

static float env_v1 = 0.0f, env_v2 = 0.0f, env_v3 = 0.0f, env_v4 = 0.0f;
static float env_sm_v1 = 0.0f, env_sm_v2 = 0.0f, env_sm_v3 = 0.0f, env_sm_v4 = 0.0f;
static int current_seq_semitone = 0;
static float speed_v1 = 1.0f, speed_v2 = 1.0f, speed_v3 = 1.0f, speed_v4 = 1.0f;
static float speed_tgt_v1 = 1.0f, speed_tgt_v2 = 1.0f, speed_tgt_v3 = 1.0f, speed_tgt_v4 = 1.0f;

/* TES efter freeze: lette sinus pr. stem — pitch = bellisFreezeTesPitchHz() × speed_v (ingen granular + SVF). */
static float tes_ph1 = 0.0f, tes_ph2 = 0.0f, tes_ph3 = 0.0f, tes_ph4 = 0.0f;

static float sr_saved = 48000.0f;
static float seq_raw_sm = 0.0f;

static inline int wrapColtrane(int semitones) {
  while (semitones > 12) semitones -= 24;
  while (semitones < -12) semitones += 24;
  return semitones;
}

static inline int tesTierToSemitone(int tier) {
  if (tier > 12) tier = 12;
  if (tier < -12) tier = -12;
  return tier;
}

static inline uint32_t rotatedStep(uint32_t step, int rot, int steps) {
  if (steps <= 0) return step;
  int m = rot % steps;
  if (m < 0) m += steps;
  return step + (uint32_t)m;
}

static inline void tesOscStepPhase(float& ph, float delta) {
  ph += delta;
  if (ph > 2.0f * PI) ph = fmodf(ph, 2.0f * PI);
}

void bellisStemsInit(float sr) {
  sr_saved = sr;
  bellisDrumSynthInit(sr);
  kick_env = kick_pitch_env = kick_phase = 0.0f;
  snare_env = snare_noise_env = snare_phase = 0.0f;
  hh_env = perc_env = perc_pitch_env = perc_phase = 0.0f;
  hh_tss_env = 0.0f;
  last_hh_raw = 0.0f;
  env_v1 = env_v2 = env_v3 = env_v4 = 0.0f;
  env_sm_v1 = env_sm_v2 = env_sm_v3 = env_sm_v4 = 0.0f;
  current_seq_semitone = 0;
  speed_v1 = speed_v2 = speed_v3 = speed_v4 = 1.0f;
  speed_tgt_v1 = speed_tgt_v2 = speed_tgt_v3 = speed_tgt_v4 = 1.0f;
  tes_ph1 = tes_ph2 = tes_ph3 = tes_ph4 = 0.0f;
  seq_raw_sm = 0.0f;
}

void bellisStemsOnFreezeSnapshot() {
  tes_ph1 = tes_ph2 = tes_ph3 = tes_ph4 = 0.0f;
}

void bellisStemsOnStepBoundary() {
  int s_steps[4], s_pulses[4];
  bellisRhythmSectionComputeTesSteps(s_steps, s_pulses);
  int d_steps[4] = {BELLIS_TDM_EUCLID_STEPS, 16, BELLIS_TDM_EUCLID_STEPS, BELLIS_TDM_EUCLID_STEPS};
  int d_pulses[4];
  for (int j = 0; j < 4; j++) {
    d_pulses[j] = (int)(tdmDens[j].value * (float)d_steps[j]);
    if (d_pulses[j] > d_steps[j]) d_pulses[j] = d_steps[j];
  }

  if (seq_active) {
    if (isEuclideanHit(rotatedStep(global_step, tesRot[0].value, s_steps[0]), s_pulses[0], s_steps[0])) {
      env_v1 = 1.0f;
      current_seq_semitone = wrapColtrane(current_seq_semitone + 12);
    }
    int s1 = current_seq_semitone;
    int s2 = s1, s3 = s1, s4 = s1;
    int semi1 = tesTierToSemitone(tesPitchShift[0].value);
    int semi2 = tesTierToSemitone(tesPitchShift[1].value);
    int semi3 = tesTierToSemitone(tesPitchShift[2].value);
    int semi4 = tesTierToSemitone(tesPitchShift[3].value);
    speed_tgt_v1 = powf(2.0f, (float)(s1 - 24 + semi1) / 12.0f);
    speed_tgt_v2 = powf(2.0f, (float)(s2 - 12 + semi2) / 12.0f);
    speed_tgt_v3 = powf(2.0f, (float)(s3 + semi3) / 12.0f);
    speed_tgt_v4 = powf(2.0f, (float)(s4 + 12 + semi4) / 12.0f);
    if (isEuclideanHit(rotatedStep(global_step, tesRot[1].value, s_steps[1]), s_pulses[1], s_steps[1])) env_v2 = 1.0f;
    if (isEuclideanHit(rotatedStep(global_step, tesRot[2].value, s_steps[2]), s_pulses[2], s_steps[2])) env_v3 = 1.0f;
    if (isEuclideanHit(rotatedStep(global_step, tesRot[3].value, s_steps[3]), s_pulses[3], s_steps[3])) env_v4 = 1.0f;
  }

  if (drum_active) {
    if (isEuclideanHit(rotatedStep(global_step, tdmRot[0].value, BELLIS_TDM_EUCLID_STEPS), d_pulses[0],
                       BELLIS_TDM_EUCLID_STEPS)) {
      kick_env = 1.0f;
      kick_pitch_env = 1.0f;
      bellisDrumSynthTrig(0);
    }
    if (isEuclideanHit(rotatedStep(global_step, tdmRot[1].value, 16), d_pulses[1], 16)) {
      snare_env = 1.0f;
      snare_noise_env = 1.0f;
      bellisDrumSynthTrig(1);
    }
    if (isEuclideanHit(rotatedStep(global_step, tdmRot[2].value, BELLIS_TDM_EUCLID_STEPS), d_pulses[2],
                       BELLIS_TDM_EUCLID_STEPS)) {
      hh_env = 1.0f;
      hh_tss_env = 1.0f;
      bellisDrumSynthTrig(2);
    }
    if (isEuclideanHit(rotatedStep(global_step, tdmRot[3].value, BELLIS_TDM_EUCLID_STEPS), d_pulses[3],
                       BELLIS_TDM_EUCLID_STEPS)) {
      perc_env = 1.0f;
      perc_pitch_env = 1.0f;
      bellisDrumSynthTrig(3);
    }
  }
}

float bellisStemsDrumMixSample() {
  if (drum_active) {
    float k_sd = bellisDrumSynthStepLane(0);
    float s_sd = bellisDrumSynthStepLane(1);
    float h_sd = bellisDrumSynthStepLane(2);
    float p_sd = bellisDrumSynthStepLane(3);

    return k_sd + s_sd + h_sd + p_sd;
  }
  return 0.0f;
}

float bellisStemsSeqRawSample() {
  static const float kSeqEnvAttack = 0.010f;
  static const float kSpeedSmooth = 0.012f;
  float sq = 0.0f;
  if (seq_active) {
    env_sm_v1 += kSeqEnvAttack * (env_v1 - env_sm_v1);
    env_sm_v2 += kSeqEnvAttack * (env_v2 - env_sm_v2);
    env_sm_v3 += kSeqEnvAttack * (env_v3 - env_sm_v3);
    env_sm_v4 += kSeqEnvAttack * (env_v4 - env_sm_v4);

    speed_v1 += kSpeedSmooth * (speed_tgt_v1 - speed_v1);
    speed_v2 += kSpeedSmooth * (speed_tgt_v2 - speed_v2);
    speed_v3 += kSpeedSmooth * (speed_tgt_v3 - speed_v3);
    speed_v4 += kSpeedSmooth * (speed_tgt_v4 - speed_v4);

    /* Før første freeze er play_buffer 0. Resonante filtre (SVF/sub) på uendeligt nul kan drive
     * subnormale floats → meget dyr FPU og CPU-sult for USB/Serial (IDE monitor timeout). */
    if (!bellisFreezeIsActive()) {
      sq = 0.0f;
      seq_raw_sm += 0.05f * (sq - seq_raw_sm);
      sq = seq_raw_sm;
      env_v1 *= (0.996f + tesDecay[0].value * 0.0039f);
      env_v2 *= (0.996f + tesDecay[1].value * 0.0039f);
      env_v3 *= (0.996f + tesDecay[2].value * 0.0039f);
      env_v4 *= (0.996f + tesDecay[3].value * 0.0039f);
      return sq;
    }

    const float f0 = bellisFreezeTesPitchHz();
    const float dph0 = 2.0f * PI * f0 / sr_saved;
    tesOscStepPhase(tes_ph1, speed_v1 * dph0);
    tesOscStepPhase(tes_ph2, speed_v2 * dph0);
    tesOscStepPhase(tes_ph3, speed_v3 * dph0);
    tesOscStepPhase(tes_ph4, speed_v4 * dph0);
    /* ~samme lane-vægte som mar20b; kOsc dæmper sinuspids vs. gamle granular-niveau. */
    const float kOsc = 0.16f;
    float l_v1 = sinf(tes_ph1) * kOsc * 1.85f * env_sm_v1;
    float l_v2 = sinf(tes_ph2) * kOsc * 0.95f * env_sm_v2;
    float l_v3 = sinf(tes_ph3) * kOsc * 0.42f * env_sm_v3;
    float l_v4 = sinf(tes_ph4) * kOsc * 0.24f * env_sm_v4;

    sq = (l_v1 + l_v2 + l_v3 + l_v4) * 0.82f;

    seq_raw_sm += 0.05f * (sq - seq_raw_sm);
    sq = seq_raw_sm;

    env_v1 *= (0.996f + tesDecay[0].value * 0.0039f);
    env_v2 *= (0.996f + tesDecay[1].value * 0.0039f);
    env_v3 *= (0.996f + tesDecay[2].value * 0.0039f);
    env_v4 *= (0.996f + tesDecay[3].value * 0.0039f);
  } else {
    env_v1 *= 0.88f;
    env_v2 *= 0.88f;
    env_v3 *= 0.88f;
    env_v4 *= 0.88f;
    env_sm_v1 *= 0.90f;
    env_sm_v2 *= 0.90f;
    env_sm_v3 *= 0.90f;
    env_sm_v4 *= 0.90f;
    seq_raw_sm *= 0.94f;
  }
  return sq;
}

void bellisStemsProcessFrame(float* drum_mix_out, float* seq_raw_out) {
  if (drum_mix_out) *drum_mix_out = bellisStemsDrumMixSample();
  if (seq_raw_out) *seq_raw_out = bellisStemsSeqRawSample();
}

void bellisStemsProcessBlock(float* drum_mix_out, float* seq_raw_out, size_t frames) {
  if (!drum_mix_out || !seq_raw_out) return;
  for (size_t i = 0; i < frames; ++i) {
    bellisStemsProcessFrame(&drum_mix_out[i], &seq_raw_out[i]);
  }
}
