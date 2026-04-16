#include "BellisMomFx.h"
#include "BellisMomBranchA.h"
#include "BellisPlayEncoders.h"
#include "main.h"
#include <cstdint>
#include <cmath>
#ifndef DSY_SDRAM_BSS
#define DSY_SDRAM_BSS
#endif
uint8_t bellis_perf_tier __attribute__((weak)) = 0;
enum { BELLIS_PERF_TIER_NORMAL = 0, BELLIS_PERF_TIER_HIGH = 1, BELLIS_PERF_TIER_CRITICAL = 2 };

namespace {
enum { kRvNComb = 4, kRvNAp = 2 };
enum { kRvCombL1 = 1557, kRvCombL2 = 1617, kRvCombL3 = 1491, kRvCombL4 = 1422 };
enum { kRvCombR1 = 1583, kRvCombR2 = 1639, kRvCombR3 = 1511, kRvCombR4 = 1447 };
enum { kRvApL1 = 225, kRvApL2 = 341, kRvApR1 = 248, kRvApR2 = 364 };

static float DSY_SDRAM_BSS s_comb_l_1[kRvCombL1];
static float DSY_SDRAM_BSS s_comb_l_2[kRvCombL2];
static float DSY_SDRAM_BSS s_comb_l_3[kRvCombL3];
static float DSY_SDRAM_BSS s_comb_l_4[kRvCombL4];
static float DSY_SDRAM_BSS s_comb_r_1[kRvCombR1];
static float DSY_SDRAM_BSS s_comb_r_2[kRvCombR2];
static float DSY_SDRAM_BSS s_comb_r_3[kRvCombR3];
static float DSY_SDRAM_BSS s_comb_r_4[kRvCombR4];
static float DSY_SDRAM_BSS s_ap_l_1[kRvApL1];
static float DSY_SDRAM_BSS s_ap_l_2[kRvApL2];
static float DSY_SDRAM_BSS s_ap_r_1[kRvApR1];
static float DSY_SDRAM_BSS s_ap_r_2[kRvApR2];
static int s_cwi_l_1 = 0, s_cwi_l_2 = 0, s_cwi_l_3 = 0, s_cwi_l_4 = 0;
static int s_cwi_r_1 = 0, s_cwi_r_2 = 0, s_cwi_r_3 = 0, s_cwi_r_4 = 0;
static int s_awi_l_1 = 0, s_awi_l_2 = 0, s_awi_r_1 = 0, s_awi_r_2 = 0;
static float s_lpf_l[kRvNComb] = {0.0f, 0.0f, 0.0f, 0.0f};
static float s_lpf_r[kRvNComb] = {0.0f, 0.0f, 0.0f, 0.0f};
static float s_sr = 48000.0f;
static float s_shim_lp_slow = 0.0f;
static float s_shim_lp_mid = 0.0f;
static float s_shim_osc_ph = 0.0f;
static float s_particle_ph = 0.0f;
static float s_part_scatter_ph = 0.0f;
static float s_size_sm = 0.0f;
static float s_mod_sm = 0.0f;
static float s_mod_lfo_ph = 0.0f;
static float s_shim_sm = 0.0f;
static float s_part_sm = 0.0f;
static float s_fb_filt = 0.75f;
static float s_apg_filt = 0.58f;
static float s_fb_ap_c = 0.002f;
static float s_fb_l_rv = 0.72f;
static float s_fb_r_rv = 0.72f;
enum { kRvStereoDelay = 173 };
static float s_rv_wide[kRvStereoDelay];
static int s_rv_wi = 0;
static uint8_t s_rv_decim_phase = 0;
static float s_rv_in_acc = 0.0f;
static float s_rv_l_hold = 0.0f;
static float s_rv_r_hold = 0.0f;
static float s_rv_l_smooth = 0.0f;
static float s_rv_r_smooth = 0.0f;

/** momS2e1: room → hall → large hall → cathedral (MOM REVERB ENC1). */
static void bellisMomReverbZones(float size01, float& fb_out, float& damp_coef_out, float& ap_g_out, float& wet_out) {
  static const float kFb[4] = {0.71f, 0.77f, 0.83f, 0.88f};
  static const float kDamp[4] = {0.33f, 0.26f, 0.20f, 0.14f};
  static const float kAp[4] = {0.54f, 0.61f, 0.67f, 0.73f};
  static const float kWet[4] = {0.28f, 0.43f, 0.58f, 0.72f};
  float seg = size01 * 3.0f;
  if (seg < 0.0f) seg = 0.0f;
  if (seg > 2.999f) seg = 2.999f;
  int si = (int)seg;
  float sf = seg - (float)si;
  fb_out = kFb[si] + sf * (kFb[si + 1] - kFb[si]);
  damp_coef_out = kDamp[si] + sf * (kDamp[si + 1] - kDamp[si]);
  ap_g_out = kAp[si] + sf * (kAp[si + 1] - kAp[si]);
  wet_out = kWet[si] + sf * (kWet[si + 1] - kWet[si]);
  if (fb_out > 0.92f) fb_out = 0.92f;
}

static inline float bellisAllpass(float x, float* buf, int n, int& wi, float g) {
  float d = buf[wi];
  float y = -g * x + d;
  buf[wi] = x + g * y;
  wi++;
  if (wi >= n) wi = 0;
  return y;
}

static inline float bellisSoftSat(float x) {
  if (x > 0.95f) {
    x = 0.95f + 0.05f * tanhf((x - 0.95f) * 6.0f);
  } else if (x < -0.95f) {
    x = -0.95f + 0.05f * tanhf((x + 0.95f) * 6.0f);
  }
  return x;
}
}  // namespace

void bellisMomFxInit(float sample_rate_hz) {
  s_sr = (sample_rate_hz > 1000.0f) ? sample_rate_hz : 48000.0f;
  bellisMomBranchAInit(sample_rate_hz);
  for (int i = 0; i < kRvCombL1; ++i) s_comb_l_1[i] = 0.0f;
  for (int i = 0; i < kRvCombL2; ++i) s_comb_l_2[i] = 0.0f;
  for (int i = 0; i < kRvCombL3; ++i) s_comb_l_3[i] = 0.0f;
  for (int i = 0; i < kRvCombL4; ++i) s_comb_l_4[i] = 0.0f;
  for (int i = 0; i < kRvCombR1; ++i) s_comb_r_1[i] = 0.0f;
  for (int i = 0; i < kRvCombR2; ++i) s_comb_r_2[i] = 0.0f;
  for (int i = 0; i < kRvCombR3; ++i) s_comb_r_3[i] = 0.0f;
  for (int i = 0; i < kRvCombR4; ++i) s_comb_r_4[i] = 0.0f;
  for (int i = 0; i < kRvApL1; ++i) s_ap_l_1[i] = 0.0f;
  for (int i = 0; i < kRvApL2; ++i) s_ap_l_2[i] = 0.0f;
  for (int i = 0; i < kRvApR1; ++i) s_ap_r_1[i] = 0.0f;
  for (int i = 0; i < kRvApR2; ++i) s_ap_r_2[i] = 0.0f;
  s_cwi_l_1 = s_cwi_l_2 = s_cwi_l_3 = s_cwi_l_4 = 0;
  s_cwi_r_1 = s_cwi_r_2 = s_cwi_r_3 = s_cwi_r_4 = 0;
  s_awi_l_1 = s_awi_l_2 = s_awi_r_1 = s_awi_r_2 = 0;
  for (int i = 0; i < kRvNComb; ++i) {
    s_lpf_l[i] = 0.0f;
    s_lpf_r[i] = 0.0f;
  }
  s_shim_lp_slow = 0.0f;
  s_shim_lp_mid = 0.0f;
  s_shim_osc_ph = 0.0f;
  s_particle_ph = 0.0f;
  s_part_scatter_ph = 0.0f;
  s_size_sm = 0.0f;
  s_mod_sm = 0.0f;
  s_mod_lfo_ph = 0.0f;
  s_shim_sm = 0.0f;
  s_part_sm = 0.0f;
  s_fb_filt = 0.75f;
  s_apg_filt = 0.58f;
  s_fb_ap_c = 1.0f - expf(-1.0f / (0.012f * fmaxf(s_sr, 1000.0f)));
  s_fb_l_rv = s_fb_filt;
  s_fb_r_rv = s_fb_filt;
  for (int i = 0; i < kRvStereoDelay; ++i) s_rv_wide[i] = 0.0f;
  s_rv_wi = 0;
  s_rv_decim_phase = 0;
  s_rv_in_acc = 0.0f;
  s_rv_l_hold = 0.0f;
  s_rv_r_hold = 0.0f;
  s_rv_l_smooth = 0.0f;
  s_rv_r_smooth = 0.0f;
}

void bellisMomFxStereoProcess(float& l, float& r) {
  float m_in = 0.5f * (l + r);
  /* Single-delay architecture: kun Branch A delay (MOM layer 1). */
  float m_del = bellisMomBranchAProcess(m_in);
  float delay_char = momS1e4.value;
  if (delay_char < 0.0f) delay_char = 0.0f;
  if (delay_char > 1.0f) delay_char = 1.0f;
  float delay_wet = momS1e1.value;
  if (delay_wet < 0.0f) delay_wet = 0.0f;
  if (delay_wet > 1.0f) delay_wet = 1.0f;
  float d_side = (m_del - m_in) * (0.10f + 0.28f * delay_char) * (0.20f + 0.80f * delay_wet);
  float d_l = m_del + d_side;
  float d_r = m_del - d_side;

  /* MOM layer 2 = REVERB: ENC1 room/hall(+length), ENC2 modulation, ENC3 shimmer, ENC4 particle. */
  float size_tgt = momS2e1.value;
  if (size_tgt < 0.0f) size_tgt = 0.0f;
  if (size_tgt > 1.0f) size_tgt = 1.0f;
  float mod_tgt = momS2e2.value;
  if (mod_tgt < 0.0f) mod_tgt = 0.0f;
  if (mod_tgt > 1.0f) mod_tgt = 1.0f;
  float shimmer_tgt = momS2e3.value;
  if (shimmer_tgt < 0.0f) shimmer_tgt = 0.0f;
  if (shimmer_tgt > 1.0f) shimmer_tgt = 1.0f;
  float particle_tgt = momS2e4.value;
  if (particle_tgt < 0.0f) particle_tgt = 0.0f;
  if (particle_tgt > 1.0f) particle_tgt = 1.0f;
  s_size_sm += 0.0028f * (size_tgt - s_size_sm);
  s_mod_sm += 0.0022f * (mod_tgt - s_mod_sm);
  s_shim_sm += 0.0022f * (shimmer_tgt - s_shim_sm);
  s_part_sm += 0.0022f * (particle_tgt - s_part_sm);
  float size = s_size_sm;
  float mod = s_mod_sm;
  float shimmer = s_shim_sm;
  float particle = s_part_sm;

  /* Hall size drives both reverb amount and tail length. */
  float wet_eff = 0.32f;
  if (bellis_perf_tier == BELLIS_PERF_TIER_HIGH) wet_eff *= 0.72f;
  if (bellis_perf_tier == BELLIS_PERF_TIER_CRITICAL) wet_eff *= 0.40f;

  float fb = 0.58f;
  float damp_c = 0.15f;
  float ap_g = 0.50f;
  bellisMomReverbZones(size, fb, damp_c, ap_g, wet_eff);
  if (fb > 0.92f) fb = 0.92f;
  if (bellis_perf_tier == BELLIS_PERF_TIER_HIGH) {
    fb *= 0.88f;
    ap_g *= 0.92f;
  } else if (bellis_perf_tier == BELLIS_PERF_TIER_CRITICAL) {
    fb *= 0.76f;
    ap_g *= 0.84f;
  }
  /* Glat fb/ap_g — undgå zipper/buzz når room eller perf tier ændrer sig. */
  s_fb_filt += s_fb_ap_c * (fb - s_fb_filt);
  s_apg_filt += s_fb_ap_c * (ap_g - s_apg_filt);
  float ap_use = s_apg_filt;
  if (ap_use < 0.30f) ap_use = 0.30f;
  if (ap_use > 0.78f) ap_use = 0.78f;

  s_rv_in_acc += m_del;
  /* Modulation opdateres kun på reverb-tick (hver 2. sample) → halv sinf-rate. */
  const uint8_t prev_rv_ph = s_rv_decim_phase;
  s_rv_decim_phase ^= 1u;
  if (prev_rv_ph == 1u) {
    s_mod_lfo_ph += 2.0f * (0.35f + 2.65f * mod) / s_sr;
    if (s_mod_lfo_ph >= 1.0f) s_mod_lfo_ph -= floorf(s_mod_lfo_ph);
    float ms = sinf(6.2831853f * s_mod_lfo_ph);
    float mod_dep = mod * (0.10f + 0.22f * size);
    s_fb_l_rv = s_fb_filt * (1.0f + mod_dep * ms);
    s_fb_r_rv = s_fb_filt * (1.0f - mod_dep * ms);
    if (s_fb_l_rv > 0.93f) s_fb_l_rv = 0.93f;
    if (s_fb_r_rv > 0.93f) s_fb_r_rv = 0.93f;
    if (s_fb_l_rv < 0.50f) s_fb_l_rv = 0.50f;
    if (s_fb_r_rv < 0.50f) s_fb_r_rv = 0.50f;
  }
  float fb_l = s_fb_l_rv;
  float fb_r = s_fb_r_rv;

  if (s_rv_decim_phase == 0u) {
    float m_proc = 0.5f * s_rv_in_acc;
    s_rv_in_acc = 0.0f;
    float out_l = 0.0f;
    float out_r = 0.0f;
    {
      float y = s_comb_l_1[s_cwi_l_1];
      s_lpf_l[0] += damp_c * (y - s_lpf_l[0]);
      s_comb_l_1[s_cwi_l_1] = m_proc + fb_l * s_lpf_l[0];
      s_cwi_l_1++;
      if (s_cwi_l_1 >= kRvCombL1) s_cwi_l_1 = 0;
      out_l += y;
    }
    {
      float y = s_comb_l_2[s_cwi_l_2];
      s_lpf_l[1] += damp_c * (y - s_lpf_l[1]);
      s_comb_l_2[s_cwi_l_2] = m_proc + fb_l * s_lpf_l[1];
      s_cwi_l_2++;
      if (s_cwi_l_2 >= kRvCombL2) s_cwi_l_2 = 0;
      out_l += y;
    }
    {
      float y = s_comb_l_3[s_cwi_l_3];
      s_lpf_l[2] += damp_c * (y - s_lpf_l[2]);
      s_comb_l_3[s_cwi_l_3] = m_proc + fb_l * s_lpf_l[2];
      s_cwi_l_3++;
      if (s_cwi_l_3 >= kRvCombL3) s_cwi_l_3 = 0;
      out_l += y;
    }
    {
      float y = s_comb_l_4[s_cwi_l_4];
      s_lpf_l[3] += damp_c * (y - s_lpf_l[3]);
      s_comb_l_4[s_cwi_l_4] = m_proc + fb_l * s_lpf_l[3];
      s_cwi_l_4++;
      if (s_cwi_l_4 >= kRvCombL4) s_cwi_l_4 = 0;
      out_l += y;
    }
    {
      float y = s_comb_r_1[s_cwi_r_1];
      s_lpf_r[0] += damp_c * (y - s_lpf_r[0]);
      s_comb_r_1[s_cwi_r_1] = m_proc + fb_r * s_lpf_r[0];
      s_cwi_r_1++;
      if (s_cwi_r_1 >= kRvCombR1) s_cwi_r_1 = 0;
      out_r += y;
    }
    {
      float y = s_comb_r_2[s_cwi_r_2];
      s_lpf_r[1] += damp_c * (y - s_lpf_r[1]);
      s_comb_r_2[s_cwi_r_2] = m_proc + fb_r * s_lpf_r[1];
      s_cwi_r_2++;
      if (s_cwi_r_2 >= kRvCombR2) s_cwi_r_2 = 0;
      out_r += y;
    }
    {
      float y = s_comb_r_3[s_cwi_r_3];
      s_lpf_r[2] += damp_c * (y - s_lpf_r[2]);
      s_comb_r_3[s_cwi_r_3] = m_proc + fb_r * s_lpf_r[2];
      s_cwi_r_3++;
      if (s_cwi_r_3 >= kRvCombR3) s_cwi_r_3 = 0;
      out_r += y;
    }
    {
      float y = s_comb_r_4[s_cwi_r_4];
      s_lpf_r[3] += damp_c * (y - s_lpf_r[3]);
      s_comb_r_4[s_cwi_r_4] = m_proc + fb_r * s_lpf_r[3];
      s_cwi_r_4++;
      if (s_cwi_r_4 >= kRvCombR4) s_cwi_r_4 = 0;
      out_r += y;
    }
    out_l *= 0.25f;
    out_r *= 0.25f;
    out_l = bellisAllpass(out_l, s_ap_l_1, kRvApL1, s_awi_l_1, ap_use);
    out_l = bellisAllpass(out_l, s_ap_l_2, kRvApL2, s_awi_l_2, ap_use);
    out_r = bellisAllpass(out_r, s_ap_r_1, kRvApR1, s_awi_r_1, ap_use);
    out_r = bellisAllpass(out_r, s_ap_r_2, kRvApR2, s_awi_r_2, ap_use);

    float rv_m = 0.5f * (out_l + out_r);
    /* Shimmer: langsom/mellem HP-split + svag oktav-tone — tydelig på alle kilder. */
    const float a_slow = 0.004f + 0.022f * shimmer;
    const float a_mid = 0.045f + 0.14f * shimmer;
    s_shim_lp_slow += a_slow * (rv_m - s_shim_lp_slow);
    s_shim_lp_mid += a_mid * (rv_m - s_shim_lp_mid);
    float air = (rv_m - s_shim_lp_slow) * (0.35f + 2.1f * shimmer);
    air += (s_shim_lp_mid - s_shim_lp_slow) * (0.5f + 1.6f * shimmer);
    s_shim_osc_ph += 2.0f * (4.2f + 16.0f * shimmer) / s_sr;
    if (s_shim_osc_ph >= 1.0f) s_shim_osc_ph -= floorf(s_shim_osc_ph);
    float shim_osc = sinf(6.2831853f * s_shim_osc_ph);
    air += shim_osc * (0.12f + 0.38f * shimmer) * (rv_m - s_shim_lp_slow);
    out_l += air;
    out_r += air;

    /* Particle: stærkere stereospredning + langsom “granular” bevægelse. */
    s_particle_ph += 2.0f * (0.08f + 1.1f * particle) / s_sr;
    if (s_particle_ph >= 1.0f) s_particle_ph -= floorf(s_particle_ph);
    float tri = (s_particle_ph < 0.5f) ? (s_particle_ph * 4.0f - 1.0f) : (3.0f - 4.0f * s_particle_ph);
    s_part_scatter_ph += 2.0f * (0.15f + 0.55f * particle) / s_sr;
    if (s_part_scatter_ph >= 1.0f) s_part_scatter_ph -= floorf(s_part_scatter_ph);
    float sc = sinf(6.2831853f * s_part_scatter_ph);
    float wid = tri * (0.52f * particle) + sc * (0.22f * particle);
    if (wid > 0.85f) wid = 0.85f;
    if (wid < -0.85f) wid = -0.85f;
    float tmp_l = out_l + wid * out_r;
    float tmp_r = out_r - wid * out_l;
    out_l = tmp_l;
    out_r = tmp_r;

    /* Reverb stereo decorrelation: kort intern tap giver diskret L/R forskel. */
    float rv_d = s_rv_wide[s_rv_wi];
    s_rv_wide[s_rv_wi] = 0.5f * (out_l + out_r);
    s_rv_wi++;
    if (s_rv_wi >= kRvStereoDelay) s_rv_wi = 0;
    float decor = 0.19f + 0.14f * particle;
    s_rv_l_hold = out_l + decor * rv_d;
    s_rv_r_hold = out_r - decor * rv_d;
  }

  const float rv_hold_smooth = 0.42f;
  s_rv_l_smooth += rv_hold_smooth * (s_rv_l_hold - s_rv_l_smooth);
  s_rv_r_smooth += rv_hold_smooth * (s_rv_r_hold - s_rv_r_smooth);
  float rv_l = s_rv_l_smooth;
  float rv_r = s_rv_r_smooth;

  float wet_mix = 0.92f * wet_eff;
  float mix_l = d_l * (1.0f - 0.58f * wet_eff) + rv_l * wet_mix;
  float mix_r = d_r * (1.0f - 0.58f * wet_eff) + rv_r * wet_mix;
  l = bellisSoftSat(mix_l);
  r = bellisSoftSat(mix_r);
}

void bellisMomFxStereoProcessBlock(float* l, float* r, size_t frames) {
  if (!l || !r) return;
  for (size_t i = 0; i < frames; ++i) {
    bellisMomFxStereoProcess(l[i], r[i]);
  }
}
