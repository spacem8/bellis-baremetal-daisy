/*
 * BellisPlayEncoders — implementation (del med sketch_mar20b Play-mode).
 */
#include "BellisPlayEncoders.h"
#include "main.h"
#include "BellisInputs.h"
#include "BellisRhythmSection.h" // BELLIS_EUCLID_ROT_MAX (TDM/TES encoder arrays)
#include <math.h>

#ifndef BELLIS_TDM_SOUND_MAX_INIT_KICK
#define BELLIS_TDM_SOUND_MAX_INIT_KICK 0
#endif
#ifndef BELLIS_TDM_SOUND_MAX_INIT_SNARE
#define BELLIS_TDM_SOUND_MAX_INIT_SNARE 0
#endif
#ifndef BELLIS_TDM_SOUND_MAX_INIT_HIHAT
#define BELLIS_TDM_SOUND_MAX_INIT_HIHAT 0
#endif
#ifndef BELLIS_TDM_SOUND_MAX_INIT_PERC
#define BELLIS_TDM_SOUND_MAX_INIT_PERC 0
#endif

#ifndef BELLIS_CENTER_HOLD_MS
#define BELLIS_CENTER_HOLD_MS 220
#endif

void bellisIntegerApplyDelta(IntegerEncoder& enc, float d) {
  if (d == 0.0f) return;
  int sign = (d > 0.0f) ? 1 : -1;
  uint32_t now = HAL_GetTick();
  int steps = 1; // hard single-step for stable center snap behavior
  while (steps-- > 0) {
    int old = enc.value;
    if (enc.min_val < 0 && enc.max_val > 0 && old != 0) {
      bool crossing_zero = (old > 0 && sign < 0) || (old < 0 && sign > 0);
      if (crossing_zero) {
        enc.value = 0;
        enc.center_hold_dir = sign;
        enc.center_hold_until = now + BELLIS_CENTER_HOLD_MS;
        continue;
      }
    }
    if (enc.min_val < 0 && enc.max_val > 0 && old == 0 && sign == enc.center_hold_dir &&
        now < enc.center_hold_until) {
      continue;
    }
    enc.value = old + sign;
    if (enc.value <= enc.min_val) {
      enc.value = enc.min_val;
      flash_limit_led = true;
    }
    if (enc.value >= enc.max_val) {
      enc.value = enc.max_val;
      flash_limit_led = true;
    }
  }
}

void bellisVelocityApplyDelta(VelocityEncoder& enc, float d) {
  if (d == 0.0f) return;
  uint32_t now = HAL_GetTick();
  int sign = (d > 0.0f) ? 1 : -1;
  float span = enc.max_val - enc.min_val;
  float per = span / 100.0f;
  enc.value += per * (float)sign;
  // Snap hard to min when near zero on the way down (stable "null")
  if (sign < 0 && enc.value > enc.min_val + 1e-6f && enc.value <= enc.min_val + per * 1.35f) {
    enc.value = enc.min_val;
    flash_limit_led = true;
    enc.zero_sticky_until = now + 140;
  }
  if (enc.value <= enc.min_val + 1e-6f) {
    enc.value = enc.min_val;
    flash_limit_led = true;
    enc.zero_sticky_until = now + 140;
  }
  if (enc.value >= enc.max_val - 1e-6f) {
    enc.value = enc.max_val;
    flash_limit_led = true;
  }
}

volatile float enc_delta[4] = {0, 0, 0, 0};
volatile uint32_t enc_last_tick_ms[4] = {0, 0, 0, 0};

static GPIO_TypeDef* const kEncAPort[4] = {ENCODER1_A_PORT, ENCODER2_A_PORT, ENCODER3_A_PORT, ENCODER4_A_PORT};
static const uint16_t kEncAPin[4] = {ENCODER1_A_PIN, ENCODER2_A_PIN, ENCODER3_A_PIN, ENCODER4_A_PIN};
static GPIO_TypeDef* const kEncBPort[4] = {ENCODER1_B_PORT, ENCODER2_B_PORT, ENCODER3_B_PORT, ENCODER4_B_PORT};
static const uint16_t kEncBPin[4] = {ENCODER1_B_PIN, ENCODER2_B_PIN, ENCODER3_B_PIN, ENCODER4_B_PIN};
static uint8_t s_enc_quad_state[4];

/* PJRC-lignende 2-bit Gray-transition → -1 | 0 | +1 */
static const int8_t kEncQuadTable[16] = {
    0, -1, +1, 0, +1, 0, 0, -1, -1, 0, 0, +1, 0, +1, -1, 0,
};

void bellisEncoderQuadratureInit() {
  for (int i = 0; i < 4; ++i) {
    uint8_t a = HAL_GPIO_ReadPin(kEncAPort[i], kEncAPin[i]) == GPIO_PIN_SET ? 1u : 0u;
    uint8_t b = HAL_GPIO_ReadPin(kEncBPort[i], kEncBPin[i]) == GPIO_PIN_SET ? 1u : 0u;
    s_enc_quad_state[i] = (uint8_t)((a << 1) | b);
  }
}

void bellisEncoderQuadraturePoll() {
  for (int pass = 0; pass < 16; ++pass) {
    bool progressed = false;
    for (int i = 0; i < 4; ++i) {
      uint8_t a = HAL_GPIO_ReadPin(kEncAPort[i], kEncAPin[i]) == GPIO_PIN_SET ? 1u : 0u;
      uint8_t b = HAL_GPIO_ReadPin(kEncBPort[i], kEncBPin[i]) == GPIO_PIN_SET ? 1u : 0u;
      uint8_t curr = (uint8_t)((a << 1) | b);
      uint8_t prev = s_enc_quad_state[i];
      if (curr == prev) continue;
      progressed = true;
      int8_t step = kEncQuadTable[(prev << 2) | curr];
      if (step != 0) enc_delta[i] += (float)step;
      s_enc_quad_state[i] = curr;
    }
    if (!progressed) break;
  }
}

bool flash_limit_led = false;

VelocityEncoder encTempo(90.0f, 40.0f, 240.0f);

VelocityEncoder mixFX(1.00f, 0.0f, 1.5f);
VelocityEncoder mixDrums(0.0f, 0.0f, 1.0f);
VelocityEncoder mixSeq(0.0f, 0.0f, 1.0f);
VelocityEncoder mixBlend(0.15f, 0.0f, 1.0f);

VelocityEncoder momS1e1(0.0f, 0.0f, 1.0f);
VelocityEncoder momS1e2(0.0f, 0.0f, 1.0f);
VelocityEncoder momS1e3(0.0f, 0.0f, 1.0f);
VelocityEncoder momS1e4(0.0f, 0.0f, 1.0f);
VelocityEncoder momS2e1(0.0f, 0.0f, 1.0f);
VelocityEncoder momS2e2(0.0f, 0.0f, 1.0f);
VelocityEncoder momS2e3(0.0f, 0.0f, 1.0f);
VelocityEncoder momS2e4(0.0f, 0.0f, 1.0f);
VelocityEncoder momS3e1(0.0f, 0.0f, 1.0f);
VelocityEncoder momS3e2(0.0f, 0.0f, 1.0f);
VelocityEncoder momS3e3(0.0f, 0.0f, 1.0f);
VelocityEncoder momS3e4(0.0f, 0.0f, 1.0f);

IntegerEncoder tdmPulses[4] = {
    IntegerEncoder(4, 0, 16), IntegerEncoder(0, 0, 16), IntegerEncoder(0, 0, 16), IntegerEncoder(0, 0, 16)};
IntegerEncoder tdmRot[4] = {
    IntegerEncoder(0, -BELLIS_EUCLID_ROT_MAX, BELLIS_EUCLID_ROT_MAX),
    IntegerEncoder(0, -BELLIS_EUCLID_ROT_MAX, BELLIS_EUCLID_ROT_MAX),
    IntegerEncoder(0, -BELLIS_EUCLID_ROT_MAX, BELLIS_EUCLID_ROT_MAX),
    IntegerEncoder(0, -BELLIS_EUCLID_ROT_MAX, BELLIS_EUCLID_ROT_MAX)};
// Start-max; SD MODE 1: skrues ind til faktisk antal filer i bellisDrumSdInit (clamp).
IntegerEncoder tdmSound[4] = {IntegerEncoder(0, 0, BELLIS_TDM_SOUND_MAX_INIT_KICK),
                              IntegerEncoder(0, 0, BELLIS_TDM_SOUND_MAX_INIT_SNARE),
                              IntegerEncoder(0, 0, BELLIS_TDM_SOUND_MAX_INIT_HIHAT),
                              IntegerEncoder(0, 0, BELLIS_TDM_SOUND_MAX_INIT_PERC)};
VelocityEncoder tdmDens[4] = {
    VelocityEncoder(0.25f, 0, 1), VelocityEncoder(0.0f, 0, 1), VelocityEncoder(0.0f, 0, 1), VelocityEncoder(0.0f, 0, 1)};
VelocityEncoder drumParam[4] = {
    VelocityEncoder(0.5f, 0, 1), VelocityEncoder(0.5f, 0, 1), VelocityEncoder(0.5f, 0, 1), VelocityEncoder(0.5f, 0, 1)};
VelocityEncoder tdmSynthNoise[4] = {
    VelocityEncoder(0.22f, 0, 1), VelocityEncoder(0.35f, 0, 1), VelocityEncoder(0.5f, 0, 1), VelocityEncoder(0.35f, 0, 1)};
VelocityEncoder tdmSynthDecay[4] = {
    VelocityEncoder(0.55f, 0, 1), VelocityEncoder(0.55f, 0, 1), VelocityEncoder(0.55f, 0, 1), VelocityEncoder(0.55f, 0, 1)};
VelocityEncoder tdmSynthDrive[4] = {
    VelocityEncoder(0.0f, 0, 1), VelocityEncoder(0.0f, 0, 1), VelocityEncoder(0.0f, 0, 1), VelocityEncoder(0.0f, 0, 1)};

VelocityEncoder tesDens[4] = {
    VelocityEncoder(0.45f, 0, 1), VelocityEncoder(0.22f, 0, 1), VelocityEncoder(0.0f, 0, 1), VelocityEncoder(0.0f, 0, 1)};
IntegerEncoder tesRot[4] = {
    IntegerEncoder(0, -BELLIS_EUCLID_ROT_MAX, BELLIS_EUCLID_ROT_MAX),
    IntegerEncoder(0, -BELLIS_EUCLID_ROT_MAX, BELLIS_EUCLID_ROT_MAX),
    IntegerEncoder(0, -BELLIS_EUCLID_ROT_MAX, BELLIS_EUCLID_ROT_MAX),
    IntegerEncoder(0, -BELLIS_EUCLID_ROT_MAX, BELLIS_EUCLID_ROT_MAX)};

IntegerEncoder tesPitchShift[4] = {
    IntegerEncoder(-5, -5, 5), IntegerEncoder(-1, -5, 5), IntegerEncoder(1, -5, 5), IntegerEncoder(5, -5, 5)};
VelocityEncoder tesEnvMod[4] = {
    VelocityEncoder(0.07f, 0, 1), VelocityEncoder(0.07f, 0, 1), VelocityEncoder(0.07f, 0, 1), VelocityEncoder(0.07f, 0, 1)};
VelocityEncoder tesDecay[4] = {
    VelocityEncoder(0.2f, 0, 1), VelocityEncoder(0.2f, 0, 1), VelocityEncoder(0.2f, 0, 1), VelocityEncoder(0.2f, 0, 1)};
VelocityEncoder tesCutoff[4] = {
    VelocityEncoder(0.3f, 0, 1), VelocityEncoder(0.3f, 0, 1), VelocityEncoder(0.3f, 0, 1), VelocityEncoder(0.3f, 0, 1)};

void bellisTdmSoundCycleStep(int lane, float d) {
  if (lane < 0 || lane > 3 || d == 0.0f) return;
  static uint32_t s_last_step_ms[4] = {0, 0, 0, 0};
  uint32_t now = HAL_GetTick();
  if (s_last_step_ms[lane] != 0u && (now - s_last_step_ms[lane]) < (uint32_t)BELLIS_TDM_SOUND_STEP_MIN_MS) return;
  s_last_step_ms[lane] = now;
  IntegerEncoder& enc = tdmSound[lane];
  int sign = (d > 0.0f) ? 1 : -1;
  enc.value += sign;
  // Clamp instead of wrap to avoid apparent "random jumps" from max->min under noisy detents.
  if (enc.value > enc.max_val) enc.value = enc.max_val;
  else if (enc.value < enc.min_val) enc.value = enc.min_val;
}

VelocityEncoder encFlanger(0.0f, 0.0f, 1.0f);
VelocityEncoder encTrem(0.0f, 0.0f, 1.0f);
VelocityEncoder encWow(0.0f, 0.0f, 1.0f);
VelocityEncoder encGliss(0.1f, 0.0f, 1.0f);
VelocityEncoder encFuzz(0.0f, 0.0f, 1.0f);
VelocityEncoder encComp(0.0f, 0.0f, 1.0f);
VelocityEncoder encSwell(0.0f, 0.0f, 1.0f);

static int bellis_dom_active = -1;
static int bellis_dom_credit = 0;
static int bellis_dom_stolen[3] = {0, 0, 0};
static constexpr float kBellisVolTick = 0.01f;

static int bellisVolSteps(float v) {
  int s = (int)lroundf(v / kBellisVolTick);
  if (s < 0) s = 0;
  if (s > 100) s = 100;
  return s;
}

static void bellisSetVolSteps(VelocityEncoder& e, int steps) {
  if (steps < 0) steps = 0;
  if (steps > 100) steps = 100;
  e.value = (float)steps * kBellisVolTick;
}

static bool bellisMixTickStable(VelocityEncoder& enc, float d) {
  if (d == 0.0f) return false;
  int dir = (d > 0.0f) ? 1 : -1;
  int st = bellisVolSteps(enc.value);
  st += dir; // one detent per ISR delta: no multi-step bursts from fast quadrature
  if (st < 0) {
    st = 0;
    flash_limit_led = true;
  }
  if (st > 100) {
    st = 100;
    flash_limit_led = true;
  }
  int old_st = bellisVolSteps(enc.value);
  bellisSetVolSteps(enc, st);
  return st != old_st;
}

static bool bellisAtMax(const VelocityEncoder& e) {
  return e.value >= (e.max_val - 0.0005f);
}

static void bellisDomClearNoRestore() {
  bellis_dom_active = -1;
  bellis_dom_credit = 0;
  bellis_dom_stolen[0] = bellis_dom_stolen[1] = bellis_dom_stolen[2] = 0;
}

static void bellisDomStealOneStep(int dom_kind, VelocityEncoder& mixDrums, VelocityEncoder& mixSeq, VelocityEncoder& mixBlend) {
  VelocityEncoder* encs[3] = {&mixDrums, &mixSeq, &mixBlend};
  for (int t = 0; t < 3; ++t) {
    if (t == dom_kind) continue;
    int st = bellisVolSteps(encs[t]->value);
    if (st > 0) {
      st -= 1;
      bellisSetVolSteps(*encs[t], st);
      bellis_dom_stolen[t] += 1;
    }
  }
}

static void bellisDomRestoreOneStep(int dom_kind, VelocityEncoder& mixDrums, VelocityEncoder& mixSeq, VelocityEncoder& mixBlend) {
  VelocityEncoder* encs[3] = {&mixDrums, &mixSeq, &mixBlend};
  for (int t = 0; t < 3; ++t) {
    if (t == dom_kind) continue;
    if (bellis_dom_stolen[t] > 0) {
      int st = bellisVolSteps(encs[t]->value);
      if (st < 100) st += 1;
      bellisSetVolSteps(*encs[t], st);
      bellis_dom_stolen[t] -= 1;
    }
  }
}

void bellisMixHandleDominanceMove(int kind, float d,
                                  VelocityEncoder& mixDrums, VelocityEncoder& mixSeq, VelocityEncoder& mixBlend) {
  if (d == 0.0f) return;
  VelocityEncoder* encs[3] = {&mixDrums, &mixSeq, &mixBlend};
  if (kind < 0 || kind > 2) return;

  int dir = (d > 0.0f) ? 1 : -1;
  VelocityEncoder& enc = *encs[kind];

  if (bellis_dom_credit > 0 && bellis_dom_active != kind) bellisDomClearNoRestore();

  if (bellis_dom_credit > 0 && bellis_dom_active == kind) {
    if (dir > 0) {
      if (bellis_dom_credit < 100 && bellisAtMax(enc)) {
        bellis_dom_credit += 1;
        bellisDomStealOneStep(kind, mixDrums, mixSeq, mixBlend);
      }
      enc.value = enc.max_val;
    } else {
      if (bellis_dom_credit > 0 && bellisAtMax(enc)) {
        bellisDomRestoreOneStep(kind, mixDrums, mixSeq, mixBlend);
        bellis_dom_credit -= 1;
        enc.value = enc.max_val;
        if (bellis_dom_credit <= 0) bellisDomClearNoRestore();
      } else {
        bellisMixTickStable(enc, d);
      }
    }
    return;
  }

  if (dir > 0 && bellis_dom_credit == 0 && bellisAtMax(enc)) {
    bellisDomClearNoRestore();
    bellis_dom_active = kind;
    bellis_dom_credit = 1;
    bellis_dom_stolen[0] = bellis_dom_stolen[1] = bellis_dom_stolen[2] = 0;
    bellisDomStealOneStep(kind, mixDrums, mixSeq, mixBlend);
    enc.value = enc.max_val;
    return;
  }

  bellisMixTickStable(enc, d);
}

float bellisGetGuitarDominanceDuck() {
  if (bellis_dom_credit <= 0) return 1.0f;
  float norm = (float)bellis_dom_credit * 0.01f;
  if (norm > 1.0f) norm = 1.0f;
  return 1.0f - (norm * 0.80f);
}

void handleEncoder(int idx) {
  static GPIO_PinState last_a[4] = {GPIO_PIN_SET, GPIO_PIN_SET, GPIO_PIN_SET, GPIO_PIN_SET};
  uint32_t now = HAL_GetTick();
  if (now - enc_last_tick_ms[idx] < 1) return;

  GPIO_PinState a = HAL_GPIO_ReadPin(kEncAPort[idx], kEncAPin[idx]);
  int dir = 0;
  if (last_a[idx] == GPIO_PIN_SET && a == GPIO_PIN_RESET)
    dir = (HAL_GPIO_ReadPin(kEncBPort[idx], kEncBPin[idx]) == GPIO_PIN_SET) ? 1 : -1;
  last_a[idx] = a;

  if (dir != 0) {
    enc_delta[idx] += (float)dir;
    enc_last_tick_ms[idx] = now;
  }
}

void ISR_enc1() { handleEncoder(0); }
void ISR_enc2() { handleEncoder(1); }
void ISR_enc3() { handleEncoder(2); }
void ISR_enc4() { handleEncoder(3); }

VelocityEncoder::VelocityEncoder(float start_val, float min_v, float max_val_in)
    : value(start_val),
      min_val(min_v),
      max_val(max_val_in),
      last_tick_time(0),
      last_direction(0),
      zero_sticky_until(0),
      center_hold_until(0),
      center_hold_dir(0) {}

bool VelocityEncoder::tick(int direction) {
  if (direction == 0) return false;
  uint32_t now = HAL_GetTick();
  if (direction > 0 && value <= (min_val + 1e-6f) && now < zero_sticky_until) return false;
  uint32_t dt = now - last_tick_time;
  if (dt < 5) return false;
  if (last_direction != 0 && direction != last_direction && dt < 40) return false;
  last_tick_time = now;

  float step = (max_val - min_val) / 100.0f;
  if (dt < 15)
    step *= 3.0f;
  else if (dt < 40)
    step *= 1.5f;

  last_direction = direction;
  float max_step = (max_val - min_val) * 0.06f;
  if (step > max_step) step = max_step;

  float old_val = value;
  value += (direction > 0) ? step : -step;

  if (value <= min_val) {
    value = min_val;
    flash_limit_led = true;
    zero_sticky_until = now + 140;
  }
  if (value >= max_val) {
    value = max_val;
    flash_limit_led = true;
  }
  return (value != old_val);
}

bool VelocityEncoder::tick(float delta_multiplier) {
  if (delta_multiplier > 0.0f) return tick(1);
  if (delta_multiplier < 0.0f) return tick(-1);
  return false;
}

IntegerEncoder::IntegerEncoder(int start, int min_v, int max_val_in)
    : value(start), min_val(min_v), max_val(max_val_in), center_hold_until(0), center_hold_dir(0) {}

bool IntegerEncoder::tick(int direction) {
  if (direction == 0) return false;
  int old_val = value;
  uint32_t now = HAL_GetTick();
  // Center snap for bipolar encoders: first pass hits 0, second pass moves across.
  if (min_val < 0 && max_val > 0 && old_val != 0) {
    bool crossing_zero = (old_val > 0 && direction < 0) || (old_val < 0 && direction > 0);
    if (crossing_zero) {
      value = 0;
      center_hold_dir = direction;
      center_hold_until = now + BELLIS_CENTER_HOLD_MS;
      return true;
    }
  }
  if (min_val < 0 && max_val > 0 && old_val == 0 && direction == center_hold_dir &&
      now < center_hold_until) {
    return false;
  }
  value += direction;
  if (value <= min_val) {
    value = min_val;
    flash_limit_led = true;
  }
  if (value >= max_val) {
    value = max_val;
    flash_limit_led = true;
  }
  return (value != old_val);
}

bool IntegerEncoder::tick(float delta_multiplier) {
  if (delta_multiplier > 0.0f) return tick(1);
  if (delta_multiplier < 0.0f) return tick(-1);
  return false;
}
