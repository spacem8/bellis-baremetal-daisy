/*
 * Stabil drum-synth: Kick m. drive/asym-clip, Snare m. BandPass, Hat m. HighPass, Perc m. FM.
 * Omskrevet til O(1) simpel rå-matematik for at garantere 0 FPU timeouts og ingen buffer-zippers!
 */
#include "BellisDrumSynth.h"
#include "BellisPlayEncoders.h"
#include <cstdint>
#include <cmath>

#ifndef PI
#define PI 3.14159265f
#endif

struct DrumVoice {
  float e0;
  float e1;
  float ph;
  float ph2;
  float nz1;
  float nz2;
  uint8_t active;
};

static DrumVoice s_v[4];
static float s_sr = 48000.0f;
static uint32_t s_prng_state = 0xA341316Cu;

static inline float bellisFastNoiseSigned() {
  // Xorshift32: tiny, deterministic, and fast enough for per-sample noise.
  uint32_t x = s_prng_state;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  s_prng_state = x;
  return ((float)(x >> 8) * (1.0f / 8388607.5f)) - 1.0f;
}

void bellisDrumSynthInit(float sample_rate_hz) {
  s_sr = (sample_rate_hz > 1000.0f) ? sample_rate_hz : 48000.0f;
  for (int i = 0; i < 4; i++) {
    s_v[i].e0 = s_v[i].e1 = s_v[i].ph = s_v[i].ph2 = 0.0f;
    s_v[i].nz1 = s_v[i].nz2 = 0.0f;
    s_v[i].active = 0;
  }
}

void bellisDrumSynthTrig(int lane) {
  if (lane < 0 || lane > 3) return;
  DrumVoice& v = s_v[lane];
  v.active = 1;
  v.e0 = 1.0f;
  v.e1 = 1.0f;
  /* IIR støj-filter (snare): nulstil ved trig så hvert slag får frisk wire — undgår “død” follower. */
  if (lane == 1) v.nz1 = v.nz2 = 0.0f;
  // Intentionally NOT resetting v.ph and v.ph2 to prevent phase-cut zipper artifacts
}

static float clamp01(float x) {
  if (x < 0.0f) return 0.0f;
  if (x > 1.0f) return 1.0f;
  return x;
}

static float asymClip(float x, float drive) {
  float driven = x * (1.0f + drive * 8.0f);
  float d = (driven > 0.0f) ? driven : driven * 1.25f;
  // x / (1 + |x|) polynomial soft clipping is vastly cheaper than tanhf()
  float abs_d = (d > 0.0f) ? d : -d;
  return d / (1.0f + abs_d);
}

float bellisDrumSynthStepLane(int lane) {
  if (lane < 0 || lane > 3) return 0.0f;
  DrumVoice& v = s_v[lane];
  if (!v.active && v.e0 < 1e-6f && v.e1 < 1e-6f) return 0.0f;

  const float inv_sr = 1.0f / s_sr;
  float p = clamp01(drumParam[lane].value);
  float n = clamp01(tdmSynthNoise[lane].value);
  float d = clamp01(tdmSynthDecay[lane].value);
  float drive = clamp01(tdmSynthDrive[lane].value); 
  
  // Lynhurtig PRNG-stoej (xorshift32), bedre egnet til audio end libc rand().
  float noise = bellisFastNoiseSigned();

  // Kick (Lane 0)
  if (lane == 0) {
    v.e0 *= (0.9975f + d * 0.0024f); 
    // Pitch drop speed driven by Drive knob
    float pitch_drop_speed = 0.992f + (1.0f - drive) * 0.006f;
    v.e1 *= pitch_drop_speed;

    float base_freq = 30.0f + p * 30.0f;
    float drop_amount = (1.0f + drive * 2.0f) * 250.0f; 
    v.ph += (base_freq + v.e1 * drop_amount) * inv_sr;
    if (v.ph > 1.0f) v.ph -= 1.0f;
    
    float body = sinf(v.ph * 2.0f * PI) * v.e0;
    float click = (v.e1 > 0.8f) ? (v.e1 - 0.8f) * 3.0f * n : 0.0f;
    
    float out = asymClip(body + click, drive);
    if (v.e0 < 1e-5f && v.e1 < 1e-5f) v.active = 0;
    return out * 0.8f; 
  }

  // Snare (Lane 1)
  if (lane == 1) {
    v.e0 *= (0.9980f + d * 0.0010f); // Body decay
    v.e1 *= (0.9920f + d * 0.0040f); // Snap decay
    
    // Body (2 detuned oscillators)
    float f1 = 180.0f + p * 120.0f;
    v.ph += f1 * inv_sr;
    v.ph2 += (f1 * 1.5f) * inv_sr; // Harmonically related upper overtone
    if (v.ph > 1.0f) v.ph -= 1.0f;
    if (v.ph2 > 1.0f) v.ph2 -= 1.0f;
    
    float body = (sinf(v.ph * 2.0f * PI) * 0.7f + sinf(v.ph2 * 2.0f * PI) * 0.3f) * v.e0;
    
    // Lightweight pseudo-bandpass noise so NOISE actually gives a snare-wire character.
    v.nz1 += 0.22f * (noise - v.nz1); // lowpass
    float hp = noise - v.nz1;         // highpass residual
    v.nz2 += (0.05f + 0.22f * p) * (hp - v.nz2); // "band" center follows tone knob a bit
    float snap = v.nz2 * v.e1 * (0.20f + 4.50f * n);
    
    float out = asymClip(body + snap, drive);
    if (v.e0 < 1e-5f && v.e1 < 1e-5f) v.active = 0;
    return out * 0.85f;
  }

  // Hat (Lane 2)
  if (lane == 2) {
    v.e0 *= (0.990f + d * 0.009f); // Shorter decay curve than body
    
    // High Pass effect via simpel differens for at undgå SVF-filter blowups
    float hp = noise - v.nz1;
    v.nz1 = noise;
    
    float color = p * 0.8f;
    float out = asymClip(hp * v.e0 * (0.6f + n + color), drive * 0.5f);
    if (v.e0 < 1e-5f) v.active = 0;
    return out * 1.1f;
  }

  // Perc (Lane 3) - FM Synthesis
  v.e0 *= (0.990f + d * 0.008f); 
  v.e1 *= (0.980f + d * 0.012f); // Mod index decay
  
  float carrier_f = 200.0f + p * 800.0f;
  float mod_ratio = 1.0f + floorf(n * 5.0f); // integer ratios for clean FM
  float mod_index = v.e1 * (1.0f + drive * 4.0f);
  
  // Modulator oscillator manuelt for at undgå daisysp-overhead
  v.ph2 += (carrier_f * mod_ratio) * inv_sr;
  if (v.ph2 > 1.0f) v.ph2 -= 1.0f;
  float fm_mod = sinf(v.ph2 * 2.0f * PI) * mod_index * carrier_f;
  
  v.ph += (carrier_f + fm_mod) * inv_sr;
  if (v.ph > 1.0f) v.ph -= 1.0f;
  if (v.ph < 0.0f) v.ph += 1.0f;
  
  float tone = sinf(v.ph * 2.0f * PI) * v.e0;
  
  if (v.e0 < 1e-5f && v.e1 < 1e-5f) v.active = 0;
  return asymClip(tone, drive) * 0.9f;
}

void bellisDrumSynthProcessFrame(float out_lanes[4]) {
  if (!out_lanes) return;
  out_lanes[0] = bellisDrumSynthStepLane(0);
  out_lanes[1] = bellisDrumSynthStepLane(1);
  out_lanes[2] = bellisDrumSynthStepLane(2);
  out_lanes[3] = bellisDrumSynthStepLane(3);
}

void bellisDrumSynthProcessBlock(float* out_interleaved_lanes, size_t frames) {
  if (!out_interleaved_lanes) return;
  for (size_t i = 0; i < frames; ++i) {
    float* frame = &out_interleaved_lanes[i * 4U];
    bellisDrumSynthProcessFrame(frame);
  }
}
