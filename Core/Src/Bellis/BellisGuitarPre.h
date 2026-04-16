/*
 * Guitar-kæde: compressor → tube-style OD → pre-fuzz (før play-bus / freeze-optag).
 */
#ifndef BELLIS_GUITAR_PRE_H
#define BELLIS_GUITAR_PRE_H

#include "main.h"
#include <cstddef>
#include <cstdint>
#include <cmath>

class BellisOnePoleTone {
 public:
  void Init(float sr);
  void SetFreq(float hz);
  float Process(float x);

 private:
  float sr_ = 48000.0f;
  float a_ = 0.0f;
  float z_ = 0.0f;
};

class BellisGuitarCompressor {
 public:
  void Init(float sr);
  void Process(float& sig, float amt);

 private:
  float env_ = 0.0f;
  float sr_ = 48000.0f;
};

/** FTG ENC3: mild TS-lignende overdrive (encoder = drive + mix). */
class BellisTubeDriveEngine {
 public:
  void Init(float sr);
  void Process(float& sig, float amt);

 private:
  BellisOnePoleTone post_lpf_;
  float last_post_fc_ = -1.0f;
  float od_amt_sm_ = 0.0f;
};

class BellisPreFuzzEngine {
 public:
  void Init(float sr);
  void Process(float& sig, float fuzz_amt);

 private:
  static constexpr float kFuzzOffThreshold = 0.03f;
  static constexpr float kFuzzEncoderLevelFull = 0.6f;
  static constexpr float kFuzzLpHz = 2100.0f;
  static constexpr float kFuzzOutputTrim = 0.64f;
  static constexpr float kFuzzDryBoost = 1.00f;
  float dc_x1_ = 0.0f;
  float dc_y1_ = 0.0f;
  BellisOnePoleTone fuzz_lpf_;
  float sr_ = 48000.0f;
  float fuzz_amt_sm_ = 0.0f;
  float fuzz_on_sm_ = 0.0f;
  bool fuzz_reset_armed_ = false;
};

extern BellisGuitarCompressor bellisGuitarComp;
extern BellisTubeDriveEngine bellisTubeDrive;
extern BellisPreFuzzEngine bellisPreFuzz;

void bellisGuitarPreInit(float sample_rate);
/** DSP API consistency: per-sample in-place processor. */
void bellisGuitarPreProcessSample(float& sample);
/** DSP API consistency: block in-place processor. */
void bellisGuitarPreProcessBlock(float* io, size_t frames);

#endif
