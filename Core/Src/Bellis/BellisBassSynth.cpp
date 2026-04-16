#include "BellisBassSynth.h"
#include "BellisPlayEncoders.h"
#include "daisysp.h"
#include <cmath>

static daisysp::Svf s_filter[4];
static float s_sr = 48000.0f;

void bellisBassSynthInit(float sample_rate_hz) {
  float sr = (sample_rate_hz > 1000.0f) ? sample_rate_hz : 48000.0f;
  s_sr = sr;
  for (int i = 0; i < 4; i++) {
    s_filter[i].Init(sr);
    s_filter[i].SetRes(0.2f);
  }
}

void bellisBassSynthReset() {
  bellisBassSynthInit(s_sr);
}

float bellisBassSynthProcessLane(int lane, float raw_sig, float env_gate) {
  if (lane < 0 || lane > 3) return 0.0f;

  float cutoff = tesCutoff[lane].value;
  float env_mod = tesEnvMod[lane].value;
  float decay = tesDecay[lane].value;

  float applied_env = env_gate;
  if (decay < 0.5f) {
    applied_env = env_gate * env_gate;
  }

  float base_hz = 60.0f + cutoff * 3000.0f;
  float mod_hz = env_mod * 12000.0f * applied_env;

  float f = base_hz + mod_hz;
  if (f > 7500.0f) f = 7500.0f;
  if (f < 20.0f) f = 20.0f;

  s_filter[lane].SetFreq(f);
  s_filter[lane].SetRes(0.1f + cutoff * 0.6f);

  float in_sig = raw_sig;
  if (std::fabs(in_sig) < 1e-20f) in_sig += 1e-10f;

  s_filter[lane].Process(in_sig);
  float y = s_filter[lane].Low();
  if (y != y || y > 50.0f || y < -50.0f) {
    s_filter[lane].Init(s_sr);
    s_filter[lane].SetFreq(f);
    s_filter[lane].SetRes(0.1f + cutoff * 0.6f);
    return raw_sig;
  }
  return y;
}

void bellisBassSynthProcessLaneBlock(int lane, const float* in, const float* env_gate, float* out, size_t frames) {
  if (!in || !out || !env_gate) return;
  for (size_t i = 0; i < frames; ++i) {
    out[i] = bellisBassSynthProcessLane(lane, in[i], env_gate[i]);
  }
}
