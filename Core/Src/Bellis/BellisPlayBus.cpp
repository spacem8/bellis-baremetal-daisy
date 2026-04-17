#include "BellisPlayBus.h"
#include <cmath>

/** Padé-lignende tanh — billigere end tanhf i hot loop (× pr. sample). */
__attribute__((section(".itcmtext")))
static inline float bellisPlayFastTanh(float x) {
  float x2 = x * x;
  float a = x * (135135.0f + x2 * (17325.0f + x2 * (378.0f + x2)));
  float b = 135135.0f + x2 * (62370.0f + x2 * (3150.0f + x2 * 28.0f));
  return a / b;
}

static float s_headroom_sm = 1.0f;
static float s_drydrive_sm = 1.0f;
static float s_emerg_g = 1.0f;
static float s_guitar_duck_sm = 1.0f;

static float s_mix_drums_sm = 0.10f;
static float s_mix_seq_sm = 0.10f;
static float s_mix_drums_step = 0.0f;
static float s_mix_seq_step = 0.0f;

void bellisPlayBusInit() {
  s_headroom_sm = 1.0f;
  s_drydrive_sm = 1.0f;
  s_emerg_g = 1.0f;
  s_guitar_duck_sm = 1.0f;
  s_mix_drums_sm = 0.10f;
  s_mix_seq_sm = 0.10f;
  s_mix_drums_step = 0.0f;
  s_mix_seq_step = 0.0f;
}

void bellisPlayBusSyncTargets(float mix_drums, float mix_seq) {
  s_mix_drums_sm = mix_drums;
  s_mix_seq_sm = mix_seq;
}

void bellisPlayBusBlockBegin(size_t block_samples, float mix_drums_tgt, float mix_seq_tgt) {
  float inv = (block_samples > 0) ? (1.0f / (float)block_samples) : 1.0f;
  s_mix_drums_step = (mix_drums_tgt - s_mix_drums_sm) * inv;
  s_mix_seq_step = (mix_seq_tgt - s_mix_seq_sm) * inv;
}

__attribute__((section(".itcmtext")))
void bellisPlayBusProcessMono(float& dry_io, float wet_linear_freeze, float wf, float enc_fuzz, float enc_swell,
                              float enc_trem, float enc_flanger, float drum_mix, float seq_raw,
                              bool drum_stem_audible, float guitar_duck_tgt) {
  s_mix_drums_sm += s_mix_drums_step;
  s_mix_seq_sm += s_mix_seq_step;

  float wd = s_mix_drums_sm;
  float wd_above = fmaxf(wd - 0.01f, 0.0f);
  float wd_in = wd_above / 0.99f;
  /* Fast approximation of powf(x, 2.25f) using sqrtf. Much faster than standard powf. */
  float wd_shaped = wd_in * wd_in * sqrtf(sqrtf(wd_in));
  if (wd_shaped > 1.0f) wd_shaped = 1.0f;
  float ws = s_mix_seq_sm;
  if (wf < 0.0f) wf = 0.0f;
  if (wf > 1.0f) wf = 1.0f;

  /* TES: +2 dB i forhold til tidligere seq-niveau; bedre match til trommer. */
  static const float kSeqGainDb2 = 1.2589254f; /* powf(10, 2/20) */
  float wet_merge = (wd_shaped * BELLIS_MIX_STEM_GAIN_DRUM * drum_mix) +
                    (ws * BELLIS_MIX_STEM_GAIN_SEQ * seq_raw * kSeqGainDb2) + wet_linear_freeze;
  wet_merge = bellisPlayFastTanh(wet_merge * BELLIS_WET_MERGE_TANH_IN);

  /* Freeze skal ikke trække headroom ned lige så hårdt — ellers “forsvinder” stems vs. freeze-wet. */
  float fx_stress = wd_shaped * 0.60f + ws * 0.90f + wf * 0.18f + enc_fuzz * 0.85f + enc_swell * 0.70f +
                    enc_trem * 0.50f + enc_flanger * 0.52f;
  float headroom_tgt = 1.0f / (1.0f + 0.55f * fx_stress);
  if (headroom_tgt < 0.52f) headroom_tgt = 0.52f;
  s_headroom_sm += BELLIS_BUS_HEADROOM_SMOOTH_COEF * (headroom_tgt - s_headroom_sm);
  wet_merge *= s_headroom_sm;

  float dry_drive_tgt = 1.45f - 0.30f * fmaxf(enc_fuzz, enc_swell);
  if (dry_drive_tgt < 1.00f) dry_drive_tgt = 1.00f;
  s_drydrive_sm += BELLIS_BUS_DRYDRIVE_SMOOTH_COEF * (dry_drive_tgt - s_drydrive_sm);
  
  s_guitar_duck_sm += BELLIS_BUS_DRYDRIVE_SMOOTH_COEF * (guitar_duck_tgt - s_guitar_duck_sm);

  float bus = (dry_io * s_drydrive_sm * s_guitar_duck_sm) + wet_merge;
  bus += 1e-12f * (1.0f + 0.25f * fabsf(bus));
  const bool drum_audible = drum_stem_audible && !BELLIS_DISABLE_TDM_AUDIO;
  const float bus_gain = drum_audible ? 0.33f : 0.44f;
  float mix = bellisPlayFastTanh(bus * bus_gain * BELLIS_BUS_TANH_SOFTEN);
  dry_io = mix;

  float peak = fabsf(dry_io);
  float g_emerg_tgt = 1.0f;
  if (peak > BELLIS_EMERG_THRESHOLD) g_emerg_tgt = BELLIS_EMERG_THRESHOLD / (peak + 1e-6f);
  float emerg_coef =
      (g_emerg_tgt < s_emerg_g) ? BELLIS_EMERG_LIMIT_ATTACK_COEF : BELLIS_EMERG_LIMIT_RELEASE_COEF;
  s_emerg_g += emerg_coef * (g_emerg_tgt - s_emerg_g);
  if (s_emerg_g > 1.0f) s_emerg_g = 1.0f;
  if (s_emerg_g < 1e-6f) s_emerg_g = 1e-6f;
  dry_io *= s_emerg_g;
}

void bellisPlayBusProcessMonoBlock(float* io, const float* wet_linear_freeze, const float* wf, const float* enc_fuzz,
                                   const float* enc_swell, const float* enc_trem, const float* enc_flanger,
                                   const float* drum_mix, const float* seq_raw, bool drum_stem_audible,
                                   float guitar_duck_tgt, size_t frames) {
  if (!io || !wet_linear_freeze || !wf || !enc_fuzz || !enc_swell || !enc_trem || !enc_flanger || !drum_mix ||
      !seq_raw) {
    return;
  }
  for (size_t i = 0; i < frames; ++i) {
    bellisPlayBusProcessMono(io[i], wet_linear_freeze[i], wf[i], enc_fuzz[i], enc_swell[i], enc_trem[i],
                             enc_flanger[i], drum_mix[i], seq_raw[i], drum_stem_audible, guitar_duck_tgt);
  }
}
