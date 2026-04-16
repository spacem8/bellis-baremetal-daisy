#include "BellisGuitarPre.h"
#include "BellisPlayEncoders.h"
#include "main.h"
#include <cstdint>
#include <cmath>

void BellisOnePoleTone::Init(float sr) {
  sr_ = (sr > 1000.0f) ? sr : 48000.0f;
  z_ = 0.0f;
  SetFreq(2000.0f);
}

void BellisOnePoleTone::SetFreq(float hz) {
  if (hz < 20.0f) hz = 20.0f;
  float nyq = 0.45f * sr_;
  if (hz > nyq) hz = nyq;
  const float x = expf(-6.2831853f * hz / sr_);
  a_ = 1.0f - x;
}

float BellisOnePoleTone::Process(float x) {
  z_ += a_ * (x - z_);
  return z_;
}

static inline float bellisFastTanh(float x) {
  float x2 = x * x;
  float a = x * (135135.0f + x2 * (17325.0f + x2 * (378.0f + x2)));
  float b = 135135.0f + x2 * (62370.0f + x2 * (3150.0f + x2 * 28.0f));
  return a / b;
}

void BellisGuitarCompressor::Init(float sr) {
  sr_ = sr;
  env_ = 0.0f;
}

void BellisGuitarCompressor::Process(float& sig, float amt) {
  if (amt < 0.02f) return;
  float a = fabsf(sig);
  float atk = 0.0012f;
  float rel = 0.00012f;
  float coeff = (a > env_) ? atk : rel;
  env_ += coeff * (a - env_);
  float thresh = 0.05f + (1.0f - amt) * 0.38f;
  float ratio = 2.0f + amt * 14.0f;
  if (env_ > thresh + 1e-6f) {
    float compressed = thresh + (env_ - thresh) / ratio;
    float g = compressed / (env_ + 1e-6f);
    if (g < 0.15f) g = 0.15f;
    sig *= g;
  }
}

void BellisTubeDriveEngine::Init(float sr) {
  post_lpf_.Init(sr);
  float fc = 4200.0f;
  post_lpf_.SetFreq(fc);
  last_post_fc_ = -1.0f;
  od_amt_sm_ = 0.0f;
}

void BellisTubeDriveEngine::Process(float& sig, float amt) {
  if (amt < 0.0f) amt = 0.0f;
  if (amt > 1.0f) amt = 1.0f;
  od_amt_sm_ += 0.012f * (amt - od_amt_sm_);
  amt = od_amt_sm_;
  if (amt <= 0.001f) {
    return;
  }

  float dry = sig;
  /* Hårdere ind i knæet (tydelig saturation), lavere makeup så det ikke bare bliver “louder clean”. */
  float x = dry * (1.15f + amt * 11.0f);
  float knee = 2.45f + 0.65f * amt;
  float s = bellisFastTanh(x * knee);
  float asym = bellisFastTanh(x * knee + 0.15f) - s;
  float clipped = s + asym * (0.42f + 0.28f * amt);
  clipped = bellisFastTanh(clipped * 1.08f);
  /* Output-trim: fuld encoder ≈ sammenligneligt peak som dry, men med harmoniske. */
  clipped *= 0.26f + (1.0f - amt) * 0.20f;

  float fc = 5200.0f - amt * 1750.0f;
  if (fc < 3000.0f) fc = 3000.0f;
  if (last_post_fc_ < 0.0f || fabsf(fc - last_post_fc_) > 18.0f) {
    post_lpf_.SetFreq(fc);
    last_post_fc_ = fc;
  }
  clipped = post_lpf_.Process(clipped);

  float mix = 0.14f + 0.84f * amt;
  sig = dry * (1.0f - mix) + clipped * mix;
}

void BellisPreFuzzEngine::Init(float sr) {
  sr_ = sr;
  dc_x1_ = 0.0f;
  dc_y1_ = 0.0f;
  fuzz_lpf_.Init(sr);
  float fc = kFuzzLpHz;
  fuzz_lpf_.SetFreq(fc);
  fuzz_amt_sm_ = 0.0f;
  fuzz_on_sm_ = 0.0f;
  fuzz_reset_armed_ = false;
}

void BellisPreFuzzEngine::Process(float& sig, float fuzz_amt) {
  if (fuzz_amt < 0.0f) fuzz_amt = 0.0f;
  if (fuzz_amt > 1.0f) fuzz_amt = 1.0f;
  fuzz_amt_sm_ += 0.010f * (fuzz_amt - fuzz_amt_sm_);
  float fuzz_tgt = (fuzz_amt_sm_ > kFuzzOffThreshold) ? 1.0f : 0.0f;
  fuzz_on_sm_ += 0.020f * (fuzz_tgt - fuzz_on_sm_);

  if (fuzz_tgt < 0.5f && fuzz_on_sm_ < 0.001f) {
    if (!fuzz_reset_armed_) {
      dc_x1_ = 0.0f;
      dc_y1_ = 0.0f;
      fuzz_lpf_.Init(sr_);
      float fc = kFuzzLpHz;
      fuzz_lpf_.SetFreq(fc);
      fuzz_reset_armed_ = true;
    }
    return;
  }
  fuzz_reset_armed_ = false;

  const float th = kFuzzOffThreshold;
  float blend = (fuzz_amt_sm_ - th) / (1.0f - th);
  if (blend > 1.0f) blend = 1.0f;
  if (blend < 0.0f) blend = 0.0f;
  float denom_lv = (kFuzzEncoderLevelFull - th);
  if (denom_lv < 1e-5f) denom_lv = 1e-5f;
  float mix_amt = (fuzz_amt_sm_ - th) / denom_lv;
  if (mix_amt > 0.62f) mix_amt = 0.62f;
  if (mix_amt < 0.0f) mix_amt = 0.0f;
  mix_amt *= fuzz_on_sm_;

  float dry = sig * kFuzzDryBoost;
  float x = dry * 0.30f;

  float od_drive = 1.15f + blend * 5.8f;
  float od_out = bellisFastTanh(x * od_drive);

  float u = od_out * (1.05f + blend * 2.8f);
  float fz_g = 2.2f + blend * 18.0f;
  float fz = bellisFastTanh(u * fz_g * 0.89f) + 0.13f * bellisFastTanh(u * fz_g * 1.17f + 0.038f);

  float fuzz_w = blend * blend * (2.0f - blend);
  if (fuzz_w > 1.0f) fuzz_w = 1.0f;
  float shaped = od_out * (1.0f - fuzz_w) + fz * fuzz_w;

  const float dc_r = 0.995f;
  float dc_y = shaped - dc_x1_ + dc_r * dc_y1_;
  dc_x1_ = shaped;
  dc_y1_ = dc_y;
  shaped = dc_y;
  float wet = fuzz_lpf_.Process(shaped);
  wet *= (0.52f + 0.12f * blend) * kFuzzOutputTrim;
  if (fuzz_amt_sm_ > kFuzzEncoderLevelFull) {
    float t = (fuzz_amt_sm_ - kFuzzEncoderLevelFull) / fmaxf(1.0f - kFuzzEncoderLevelFull, 1e-5f);
    wet *= 1.0f / (1.0f + 1.25f * t);
  }

  sig = dry * (1.0f - mix_amt) + wet * mix_amt;
  sig = bellisFastTanh(sig * 0.80f);
}

BellisGuitarCompressor bellisGuitarComp;
BellisTubeDriveEngine bellisTubeDrive;
BellisPreFuzzEngine bellisPreFuzz;

void bellisGuitarPreInit(float sample_rate) {
  bellisGuitarComp.Init(sample_rate);
  bellisTubeDrive.Init(sample_rate);
  bellisPreFuzz.Init(sample_rate);
}

void bellisGuitarPreProcessSample(float& sample) {
  bellisGuitarComp.Process(sample, encComp.value);
  bellisTubeDrive.Process(sample, encSwell.value);
  bellisPreFuzz.Process(sample, encFuzz.value);
}

void bellisGuitarPreProcessBlock(float* io, size_t frames) {
  if (!io) return;
  for (size_t i = 0; i < frames; ++i) {
    bellisGuitarPreProcessSample(io[i]);
  }
}
