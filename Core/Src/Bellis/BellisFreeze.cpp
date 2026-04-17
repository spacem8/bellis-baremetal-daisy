/*
 * BellisFreeze — port af sketch_mar20b freeze: ringbuffer, snapshot, 4×
 * readLoopSpeed, FreezeFlanger + FreezeModEngine (wow/flanger/trem defaulted
 * til 0 = som ren loop her).
 */
#include "BellisFreeze.h"
#include "BellisInputs.h"
#include "BellisPlayEncoders.h"
#include "daisysp.h"
#include "main.h"
#include <math.h>

// Optional hook from the stems module; weak no-op keeps freeze buildable
// standalone.
void __attribute__((weak)) bellisStemsOnFreezeSnapshot() {}
extern uint32_t bellis_suppress_focus_until_ms;

#ifndef PI
#define PI 3.14159265f
#endif

/* Fast Padé-like tanh for local use in Freeze hot loop */
static inline float freezeFastTanh(float x) {
  float x2 = x * x;
  float a = x * (135135.0f + x2 * (17325.0f + x2 * (378.0f + x2)));
  float b = 135135.0f + x2 * (62370.0f + x2 * (3150.0f + x2 * 28.0f));
  return a / b;
}

// --- mar20b: 🥶 FREEZE BUFFER ---
#define BUF_SIZE 12500
#define L1 12011
#define L2 10103
#define L3 8231
#define L4 6421

/* Move buffers out of DTCM and into the large 512KB AXI SRAM (D1 Domain). 
   This avoids overflowing the small 128KB DTCM RAM. */
__attribute__((section(".RAM_D1"))) static float rec_buffer[BUF_SIZE];
__attribute__((section(".RAM_D1"))) static float play_buffer[BUF_SIZE];
static int rec_ptr = 0;
static volatile bool trigger_snapshot = false;

static float p1 = 0, p2 = 0, p3 = 0, p4 = 0;
static float freeze_vol = 1.0f;
static bool freeze_active = false;
static float freeze_onset_gain = 1.0f;

static bool s_last_fs1 = false;

/** TES pitch: sat ved snapshot (én analyse af play_buffer). */
static float s_tes_pitch_hz = 130.0f;

static float bellisFreezeEstimatePitchHzFromBuffer(const float *buf, int n,
                                                   float sr) {
  if (n < 64 || sr < 8000.0f)
    return 110.0f;
  int win = n;
  if (win > 8000)
    win = 8000;
  float peak = 0.0f;
  for (int i = 0; i < win; i++) {
    float a = fabsf(buf[i]);
    if (a > peak)
      peak = a;
  }
  if (peak < 1e-6f)
    return 110.0f;
  int zc = 0;
  for (int i = 2; i < win; i++) {
    float a = buf[i - 1];
    float b = buf[i];
    if ((a <= 0.0f && b > 0.0f) || (a >= 0.0f && b < 0.0f))
      zc++;
  }
  if (zc < 4)
    return 110.0f;
  float dur = (float)(win - 2) / sr;
  float f = (float)zc / (2.0f * fmaxf(dur, 1e-6f));
  if (f < 45.0f)
    f = 45.0f;
  if (f > 900.0f)
    f = 900.0f;
  return f;
}

static inline float readLoopSpeed(float &ptr, int len, float speed,
                                  float xfade_len) {
  float safe_xfade = fminf(xfade_len, (float)len - 1.0f);
  int p = (int)ptr;
  float val = 0.0f;

  if (p < safe_xfade) {
    float fade = (float)p / safe_xfade;
    /* Use fast linear xfade instead of expensive sin/cos. */
    val = play_buffer[len - (int)safe_xfade + p] * (1.0f - fade) +
          play_buffer[p] * fade;
  } else {
    val = play_buffer[p];
  }

  ptr += speed;
  if (ptr >= (len - safe_xfade))
    ptr = 0.0f;
  return val;
}

float bellisFreezeReadSeqLoop(float &ptr, int len, float speed,
                              float xfade_len) {
  return readLoopSpeed(ptr, len, speed, xfade_len);
}

bool bellisFreezeIsActive() { return freeze_active; }

float bellisFreezeTesPitchHz() { return s_tes_pitch_hz; }

class FreezeFlanger {
private:
  daisysp::DelayLine<float, 4096> dl_;
  float phase_ = 0.0f;
  float sr_ = 48000.0f;
  float lfo_hold_ = 0.0f;
  float d_hold_ = 32.0f;
  int lfo_div_ = 0;
  static constexpr int kFlangerLfoDiv = 4;
  static constexpr float kPreTrim = 0.82f;
  static constexpr float kMixMax = 0.38f;
  static constexpr float kSpan = 0.92f;

public:
  void Init(float sr) {
    sr_ = sr;
    lfo_div_ = 0;
    lfo_hold_ = 0.0f;
    d_hold_ = 32.0f;
    dl_.Init();
  }
  void Process(float &sig, float amt, float bpm) {
    float x = sig * kPreTrim;
    dl_.Write(x);
    if (amt < 0.02f) {
      sig = x;
      return;
    }
    if (lfo_div_ == 0) {
      float hz = (bpm / 60.0f) * 2.0f;
      float step = 2.0f * PI * hz / sr_;
      phase_ += step * (float)kFlangerLfoDiv;
      if (phase_ > 2.0f * PI)
        phase_ -= 2.0f * PI;
      if (phase_ < 0.0f)
        phase_ += 2.0f * PI;
      lfo_hold_ = sinf(phase_);
      float min_d = 0.35f * (sr_ / 1000.0f);
      float span = amt * kSpan * (sr_ / 1000.0f);
      d_hold_ = min_d + (lfo_hold_ * 0.5f + 0.5f) * span;
      if (d_hold_ < 1.0f)
        d_hold_ = 1.0f;
      if (d_hold_ > 4000.0f)
        d_hold_ = 4000.0f;
    }
    lfo_div_++;
    if (lfo_div_ >= kFlangerLfoDiv)
      lfo_div_ = 0;
    float wet = dl_.Read(d_hold_);
    float mix = amt * kMixMax;
    float y = x * (1.0f - mix) + wet * mix;
    sig = freezeFastTanh(y * 0.88f);
  }
};
static FreezeFlanger masterFreezeFlanger;

class FreezeModEngine {
private:
  daisysp::Oscillator pitch_lfo;
  float trem_phase_ = 0.0f;
  float trem_tgt_ = 1.0f;
  float trem_applied_ = 1.0f;
  float trem_smooth_coef_ = 0.05f;
  int trem_lfo_div_ = 0;
  float sr_ = 48000.0f;
  static constexpr int kTremLfoDiv = 8;

public:
  void Init(float sr) {
    sr_ = sr;
    trem_tgt_ = 1.0f;
    trem_applied_ = 1.0f;
    trem_lfo_div_ = 0;
    const float tau = 0.0025f;
    trem_smooth_coef_ = 1.0f - expf(-1.0f / (sr_ * tau));
    pitch_lfo.Init(sr);
    pitch_lfo.SetWaveform(daisysp::Oscillator::WAVE_SIN);
    pitch_lfo.SetFreq(1.5f);
  }
  float GetPitchMod(float k_wow) {
    if (k_wow < 0.01f)
      return 1.0f;
    return 1.0f + (pitch_lfo.Process() * (k_wow * 0.05f));
  }
  void ProcessTremolo(float &sig, float enc_trem, float bpm) {
    if (enc_trem < 0.01f) {
      trem_tgt_ = 1.0f;
    } else if (trem_lfo_div_ == 0) {
      float hz = (bpm / 60.0f) * 2.0f;
      float step = 2.0f * PI * hz / sr_;
      trem_phase_ += step * (float)kTremLfoDiv;
      if (trem_phase_ > 2.0f * PI)
        trem_phase_ -= 2.0f * PI;
      if (trem_phase_ < 0.0f)
        trem_phase_ += 2.0f * PI;
      float s = sinf(trem_phase_);
      float sine_shaped = (s + 1.0f) * 0.5f;
      float sq_shaped = (s >= 0.0f) ? 1.0f : 0.0f;
      float depth, lfo_val;
      if (enc_trem < 0.5f) {
        depth = enc_trem * 2.0f;
        lfo_val = sine_shaped;
      } else {
        depth = 1.0f;
        float m = (enc_trem - 0.5f) * 2.0f;
        lfo_val = sine_shaped * (1.0f - m) + sq_shaped * m;
      }
      depth = fminf(depth, 0.88f);
      trem_tgt_ = 1.0f - depth * lfo_val;
      trem_tgt_ = fmaxf(0.07f, fminf(1.0f, trem_tgt_));
    }
    trem_lfo_div_++;
    if (trem_lfo_div_ >= kTremLfoDiv)
      trem_lfo_div_ = 0;
    trem_applied_ += trem_smooth_coef_ * (trem_tgt_ - trem_applied_);
    sig *= trem_applied_;
  }
};
static FreezeModEngine masterFTG;

static float sr_ = 48000.0f;
static float mixBlend_sm = 0.15f;
static float mixBlend_step = 0.0f;
static float bpm_ = 120.0f;

static void armSuppressFocusBrief() {
  uint32_t t = HAL_GetTick() + 350U;
  if (t > bellis_suppress_focus_until_ms)
    bellis_suppress_focus_until_ms = t;
}

void bellisFreezeInit(float sample_rate) {
  sr_ = sample_rate;
  rec_ptr = 0;
  p1 = p2 = p3 = p4 = 0.0f;
  freeze_vol = 1.0f;
  freeze_active = false;
  freeze_onset_gain = 1.0f;
  trigger_snapshot = false;
  s_last_fs1 = false;
  mixBlend_sm = 0.15f;
  mixBlend_step = 0.0f;
  bpm_ = 120.0f;
  s_tes_pitch_hz = 130.0f;
  for (int i = 0; i < BUF_SIZE; i++) {
    rec_buffer[i] = 0.0f;
    play_buffer[i] = 0.0f;
  }
  masterFreezeFlanger.Init(sr_);
  masterFTG.Init(sr_);
  mixBlend_sm = mixBlend.value;
}

void bellisFreezeAudioBlockBegin(size_t block_samples, float mix_blend_target,
                                 float bpm) {
  if (trigger_snapshot) {
    int read_idx = rec_ptr;
    for (int i = 0; i < BUF_SIZE; i++) {
      play_buffer[i] = rec_buffer[read_idx];
      read_idx++;
      if (read_idx >= BUF_SIZE)
        read_idx = 0;
    }
    s_tes_pitch_hz =
        bellisFreezeEstimatePitchHzFromBuffer(play_buffer, BUF_SIZE, sr_);
    p1 = p2 = p3 = p4 = 0.0f;
    bellisStemsOnFreezeSnapshot();
    freeze_vol = 1.0f;
    trigger_snapshot = false;
  }

  bpm_ = bpm;
  float inv = (block_samples > 0) ? (1.0f / (float)block_samples) : 1.0f;
  mixBlend_step = (mix_blend_target - mixBlend_sm) * inv;
}

__attribute__((section(".itcmtext")))
void bellisFreezeWriteRec(float sig_pre_fx_mono) {
  rec_buffer[rec_ptr] = sig_pre_fx_mono;
  rec_ptr++;
  if (rec_ptr >= BUF_SIZE)
    rec_ptr = 0;
}

__attribute__((section(".itcmtext")))
float bellisFreezeWetLinear(float &wf_out) {
  mixBlend_sm += mixBlend_step;
  float wf = mixBlend_sm;
  if (wf < 0.0f)
    wf = 0.0f;
  if (wf > 1.0f)
    wf = 1.0f;
  wf_out = wf;

  float xfade = 2400.0f + (encGliss.value * 8000.0f);
  float speed_mod = masterFTG.GetPitchMod(encWow.value);

  float pad = (readLoopSpeed(p1, L1, speed_mod, xfade) +
               readLoopSpeed(p2, L2, speed_mod, xfade) +
               readLoopSpeed(p3, L3, speed_mod, xfade) +
               readLoopSpeed(p4, L4, speed_mod, xfade)) *
              0.15f;
  masterFreezeFlanger.Process(pad, encFlanger.value, bpm_);
  masterFTG.ProcessTremolo(pad, encTrem.value, bpm_);

  const float kFreezeStemGain = 2.75f;
  if (!freeze_active)
    freeze_onset_gain = 1.0f;
  float freeze_raw = pad * freeze_vol * freeze_onset_gain * kFreezeStemGain;

  return wf * BELLIS_MIX_STEM_GAIN_FREEZE * freeze_raw;
}

void bellisFreezeLoopPoll() {
  bool down = bellisFsComboFreeze();
  if (down && !s_last_fs1) {
    trigger_snapshot = true;
    freeze_active = true;
    freeze_vol = 1.0f;
    freeze_onset_gain = 1.0f;
    armSuppressFocusBrief();
  }
  s_last_fs1 = down;
}
