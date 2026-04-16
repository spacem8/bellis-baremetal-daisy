/*
 * MOM gren A + B — én .cpp (mindre FLASH end to separate enheder med samme stubs).
 * Brug hal_conf_extra.h til at slå grene fra (0 = stub, ingen buffer i den gren).
 */
#include "BellisMomBranches.h"
#include "BellisMomBranchA.h"
#include "BellisMomBranchB.h"

#ifndef BELLIS_MOM_BRANCH_A
#define BELLIS_MOM_BRANCH_A 1
#endif
#ifndef BELLIS_MOM_BRANCH_B
#define BELLIS_MOM_BRANCH_B 1
#endif

#include <cstring>

#if BELLIS_MOM_BRANCH_A || BELLIS_MOM_BRANCH_B
#include "BellisPlayEncoders.h"
#include "main.h"
#include <cstdint>
#include <cmath>
extern uint8_t bellis_perf_tier;
enum { BELLIS_PERF_TIER_NORMAL = 0, BELLIS_PERF_TIER_HIGH = 1, BELLIS_PERF_TIER_CRITICAL = 2 };
#ifndef DSY_SDRAM_BSS
#define DSY_SDRAM_BSS
#endif
#endif

#if !BELLIS_MOM_BRANCH_A
void bellisMomBranchAInit(float) {}
float bellisMomBranchAProcess(float x) { return x; }
#else

enum { kMomADelayN = 8192 };
static float DSY_SDRAM_BSS s_buf[kMomADelayN];
static uint16_t s_wr = 0;
static float s_sr = 48000.0f;
static float s_particle_phase = 0.0f;
/** Glattet read-længde (ms) → mindre zipper når wow/flutter trækker d_samp. */
static float s_d_eff_a = -1.0f;
static float s_d_smooth_c_a = 0.012f;
static float s_fb_sm_a = 0.0f;
static float s_wet_sm_a = 0.0f;
static uint8_t s_mod_div_a = 0;

void bellisMomBranchAInit(float sample_rate_hz) {
  s_sr = (sample_rate_hz > 1000.0f) ? sample_rate_hz : 48000.0f;
  std::memset(s_buf, 0, sizeof(s_buf));
  s_wr = 0;
  s_particle_phase = 0.0f;
  s_d_eff_a = -1.0f;
  s_fb_sm_a = 0.0f;
  s_wet_sm_a = 0.0f;
  s_mod_div_a = 0;
  const float tau = 0.0045f;
  s_d_smooth_c_a = 1.0f - expf(-1.0f / (tau * fmaxf(s_sr, 1000.0f)));
}

float bellisMomBranchAProcess(float x) {
  float bpm = encTempo.value;
  if (bpm < encTempo.min_val) bpm = encTempo.min_val;
  if (bpm > encTempo.max_val) bpm = encTempo.max_val;

  /* MOM layer 1 = DELAY: ENC1 vol, ENC2 time, ENC3 feedback, ENC4 flutter. */
  float t01 = momS1e1.value;
  if (t01 < 0.0f) t01 = 0.0f;
  if (t01 > 1.0f) t01 = 1.0f;
  /* Før: fast min. wet (0,18) + mindst 1 dotted-8th → aldrig helt væk. Nu: ægte bypass under lille tærskel. */
  static const float kDelayOffEps = 0.004f;
  if (t01 < kDelayOffEps) return x;

  /* Punkteret ottendedel: 1.5 × ren ottendedel → (60/bpm) × 0.75 × sr pr. enhed. */
  const float dotted_eighth_samples = (60.0f / bpm) * 0.75f * s_sr;
  float es = dotted_eighth_samples;
  if (es < 1.0f) es = 1.0f;
  int n_max = (int)((float)(kMomADelayN - 2) / es);
  if (n_max < 1) n_max = 1;
  if (n_max > 64) n_max = 64;
  float time01 = momS1e2.value;
  if (time01 < 0.0f) time01 = 0.0f;
  if (time01 > 1.0f) time01 = 1.0f;
  int n_units = 1 + (int)(time01 * (float)(n_max - 1) + 0.5f);
  if (n_units < 1) n_units = 1;
  if (n_units > n_max) n_units = n_max;
  float d_samp = (float)n_units * dotted_eighth_samples;

  float p_amt = momS1e4.value;
  if (p_amt < 0.0f) p_amt = 0.0f;
  if (p_amt > 1.0f) p_amt = 1.0f;
  float tri = 0.0f;
  uint8_t upd_div = (bellis_perf_tier == BELLIS_PERF_TIER_CRITICAL) ? 4 : (bellis_perf_tier == BELLIS_PERF_TIER_HIGH ? 2 : 1);
  if (s_mod_div_a == 0) {
    s_particle_phase += (0.25f + 2.75f * p_amt) * (float)upd_div / s_sr;
    if (s_particle_phase >= 1.0f) s_particle_phase -= floorf(s_particle_phase);
  }
  s_mod_div_a++;
  if (s_mod_div_a >= upd_div) s_mod_div_a = 0;
  tri = (s_particle_phase < 0.5f) ? (s_particle_phase * 4.0f - 1.0f) : (3.0f - 4.0f * s_particle_phase);
  float mod_depth_a = (bellis_perf_tier == BELLIS_PERF_TIER_CRITICAL) ? 0.45f : (bellis_perf_tier == BELLIS_PERF_TIER_HIGH ? 0.72f : 1.0f);
  d_samp += tri * (2.5f + 14.0f * p_amt) * mod_depth_a;
  if (d_samp < 2.0f) d_samp = 2.0f;
  if (d_samp > (float)(kMomADelayN - 2)) d_samp = (float)(kMomADelayN - 2);

  if (s_d_eff_a < 0.0f) s_d_eff_a = d_samp;
  s_d_eff_a += s_d_smooth_c_a * (d_samp - s_d_eff_a);
  float d_read = s_d_eff_a;
  if (d_read < 2.0f) d_read = 2.0f;
  if (d_read > (float)(kMomADelayN - 2)) d_read = (float)(kMomADelayN - 2);

  float len01 = momS1e3.value;
  if (len01 < 0.0f) len01 = 0.0f;
  if (len01 > 1.0f) len01 = 1.0f;
  float fb_tgt = 0.05f + 0.82f * len01;
  s_fb_sm_a += 0.0025f * (fb_tgt - s_fb_sm_a);
  float fb = s_fb_sm_a;
  /* Wet 0 ved t01→0 (efter eps), fuld ved 1 — ingen skjult min. mix. */
  float wet_tgt = t01 * (0.08f + 0.92f * t01);
  s_wet_sm_a += 0.0035f * (wet_tgt - s_wet_sm_a);
  float wet = s_wet_sm_a;

  int di = (int)d_read;
  if (di < 1) di = 1;
  if (di >= kMomADelayN - 2) di = kMomADelayN - 2;
  float frac = d_read - (float)di;
  int ri0 = (int)s_wr - di;
  while (ri0 < 0) ri0 += kMomADelayN;
  int ri1 = ri0 - 1;
  if (ri1 < 0) ri1 += kMomADelayN;
  float d0v = s_buf[ri0];
  float d1v = s_buf[ri1];
  float d = d0v + frac * (d1v - d0v);
  float fb_sig = fb * d;
  if (fb_sig > 0.94f) fb_sig = 0.94f;
  if (fb_sig < -0.94f) fb_sig = -0.94f;
  float wr = x + fb_sig;
  if (wr > 0.98f) wr = 0.98f;
  if (wr < -0.98f) wr = -0.98f;
  s_buf[s_wr] = wr;
  s_wr++;
  if (s_wr >= kMomADelayN) s_wr = 0;

  float y = x * (1.0f - wet) + d * wet;
  if (y > 0.98f) return 0.98f;
  if (y < -0.98f) return -0.98f;
  return y;
}

#endif

#if !BELLIS_MOM_BRANCH_B
void bellisMomBranchBInit(float) {}
float bellisMomBranchBProcess(float x) { return x; }
#else

enum { kMomBDelayN = 4096 };
static float DSY_SDRAM_BSS s_bbuf[kMomBDelayN];
static uint16_t s_bwr = 0;
static float s_bsr = 48000.0f;
static float s_wow_ph = 0.0f;
static float s_lp = 0.0f;
static float s_d_eff_b = -1.0f;
static float s_d_smooth_c_b = 0.012f;
static float s_wow_amt_sm_b = 0.0f;
static float s_wet_sm_b = 0.0f;

void bellisMomBranchBInit(float sample_rate_hz) {
  s_bsr = (sample_rate_hz > 1000.0f) ? sample_rate_hz : 48000.0f;
  std::memset(s_bbuf, 0, sizeof(s_bbuf));
  s_bwr = 0;
  s_wow_ph = 0.0f;
  s_lp = 0.0f;
  s_d_eff_b = -1.0f;
  s_wow_amt_sm_b = 0.0f;
  s_wet_sm_b = 0.0f;
  const float tau = 0.011f;
  s_d_smooth_c_b = 1.0f - expf(-1.0f / (tau * fmaxf(s_bsr, 1000.0f)));
}

float bellisMomBranchBProcess(float x) {
  float bpm = encTempo.value;
  if (bpm < encTempo.min_val) bpm = encTempo.min_val;
  if (bpm > encTempo.max_val) bpm = encTempo.max_val;

  float t01 = momS1e2.value;
  if (t01 < 0.0f) t01 = 0.0f;
  if (t01 > 1.0f) t01 = 1.0f;

  /* LAB core: tempo-synced fixed delay (1/16 grid), low CPU, stable read tap. */
  const float quarter_samples = (60.0f / bpm) * s_bsr;
  const float sixteenth_samples = quarter_samples * 0.25f;
  float es = sixteenth_samples;
  if (es < 2.0f) es = 2.0f;
  int n_max = (int)((float)(kMomBDelayN - 120) / es);
  if (n_max < 2) n_max = 2;
  if (n_max > 64) n_max = 64;
  int n16 = 1 + (int)(t01 * (float)(n_max - 1) + 0.5f);
  if (n16 < 1) n16 = 1;
  if (n16 > n_max) n16 = n_max;
  float d_target = (float)n16 * sixteenth_samples;
  if (d_target < 40.0f) d_target = 40.0f;
  if (d_target > (float)(kMomBDelayN - 3)) d_target = (float)(kMomBDelayN - 3);
  if (s_d_eff_b < 0.0f) s_d_eff_b = d_target;
  s_d_eff_b += s_d_smooth_c_b * (d_target - s_d_eff_b);
  float d_read = s_d_eff_b;
  if (d_read < 2.0f) d_read = 2.0f;
  if (d_read > (float)(kMomBDelayN - 2)) d_read = (float)(kMomBDelayN - 2);

  /* Keep ENC2 usable as subtle tape character (tone darkening), not time modulation. */
  float p_amt = momS2e2.value;
  if (p_amt < 0.0f) p_amt = 0.0f;
  if (p_amt > 1.0f) p_amt = 1.0f;
  s_wow_amt_sm_b += 0.0035f * (p_amt - s_wow_amt_sm_b);
  p_amt = s_wow_amt_sm_b;

  float len01 = momS3e2.value;
  if (len01 < 0.0f) len01 = 0.0f;
  if (len01 > 1.0f) len01 = 1.0f;
  float fb = 0.06f + 0.68f * len01;
  if (fb > 0.86f) fb = 0.86f;
  float lp_a = 0.18f + 0.10f * p_amt;
  if (lp_a > 0.40f) lp_a = 0.40f;
  float wet_tgt = t01 * (0.06f + 0.72f * t01);
  s_wet_sm_b += 0.0045f * (wet_tgt - s_wet_sm_b);
  float wet = s_wet_sm_b;

  int di = (int)d_read;
  if (di < 1) di = 1;
  if (di >= kMomBDelayN - 2) di = kMomBDelayN - 2;
  int ri0 = (int)s_bwr - di;
  while (ri0 < 0) ri0 += kMomBDelayN;
  int ri1 = ri0 - 1;
  if (ri1 < 0) ri1 += kMomBDelayN;
  float frac = d_read - (float)di;
  float d = s_bbuf[ri0] + frac * (s_bbuf[ri1] - s_bbuf[ri0]);
  s_lp += lp_a * (d - s_lp);
  float fb_sig = s_lp * fb;
  if (fb_sig > 0.95f) fb_sig = 0.95f;
  if (fb_sig < -0.95f) fb_sig = -0.95f;
  s_bbuf[s_bwr] = x + fb_sig;
  s_bwr++;
  if (s_bwr >= kMomBDelayN) s_bwr = 0;

  float y = x * (1.0f - wet) + d * wet;
  if (y > 0.98f) return 0.98f;
  if (y < -0.98f) return -0.98f;
  return y;
}

#endif
