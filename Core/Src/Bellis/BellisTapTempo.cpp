/*
 * BellisTapTempo — mar20b fs2 logik; stigende kant for robust fod.
 */
#include "BellisTapTempo.h"
#include "BellisRhythmSection.h"
#include "main.h"

extern bool bellisFsComboSeq();
extern bool bellisFsComboDrums();
extern uint32_t bellis_suppress_focus_until_ms;

static volatile bool s_tempo_pending = false;
static volatile float s_tempo_pending_bpm = 120.0f;
static volatile uint32_t s_tempo_apply_step = 0;
static volatile bool s_tempo_ramp_active = false;
static volatile int s_tempo_ramp_updates_left = 0;
static volatile float s_tempo_ramp_step_bpm = 0.0f;
static volatile uint32_t s_tempo_ramp_interval_steps = 16;

static uint32_t s_fs2_last_tap_ms = 0;
static uint32_t s_fs2_ramp_start_after_ms = 0;
static float s_fs2_target_bpm = 120.0f;
static bool s_tempo_first_set_done = false;

static bool s_last_fs2_combo = false;

static constexpr uint32_t kFs2RampSilenceMs = 350;
static constexpr int kFs2RampUpdates = 8;
/** For lang pause mellem stomps: start forfra (undgå absurd BPM fra gammel tidsstempel). */
/** Max ms mellem stomps før “ny første”; ~4500 tillader ~13 BPM to-slag. */
static constexpr uint32_t kTapGapResetMs = 4500;

static void armSuppressFocusBrief() {
  uint32_t t = HAL_GetTick() + 400U;
  if (t > bellis_suppress_focus_until_ms) bellis_suppress_focus_until_ms = t;
}

static bool fs2ComboDown() {
#if BELLIS_FS2_TAP_USE_SEQ
  return bellisFsComboSeq();
#else
  return bellisFsComboDrums();
#endif
}

static void fs2OnStompDown() {
  uint32_t now = HAL_GetTick();
  armSuppressFocusBrief();

  if (s_fs2_last_tap_ms == 0) {
    s_fs2_last_tap_ms = now;
    return;
  }

  uint32_t dt_ms = now - s_fs2_last_tap_ms;
  s_fs2_last_tap_ms = now;
  if (dt_ms < 80) return;
  if (dt_ms > kTapGapResetMs) {
    s_fs2_last_tap_ms = now;
    return;
  }

  float bpm = 60000.0f / (float)dt_ms;
  if (bpm < encTempo.min_val) bpm = encTempo.min_val;
  if (bpm > encTempo.max_val) bpm = encTempo.max_val;

  if (!s_tempo_first_set_done) {
    __disable_irq();
    encTempo.value = bpm;
    bellisRhythmSectionRecalcStepSamples();
    s_tempo_pending = false;
    s_tempo_ramp_active = false;
    s_tempo_ramp_updates_left = 0;
    s_tempo_ramp_step_bpm = 0.0f;
    __enable_irq();

    s_tempo_first_set_done = true;
  } else {
    s_fs2_target_bpm = bpm;
    s_fs2_ramp_start_after_ms = now + kFs2RampSilenceMs;

    __disable_irq();
    s_tempo_pending = false;
    s_tempo_ramp_active = false;
    s_tempo_ramp_updates_left = 0;
    s_tempo_ramp_step_bpm = 0.0f;
    __enable_irq();
  }
}

void bellisTapTempoInit() {
  s_last_fs2_combo = false;
  s_fs2_last_tap_ms = 0;
}

void bellisTapTempoLoopPoll() {
  if (s_tempo_first_set_done && s_fs2_ramp_start_after_ms != 0 && HAL_GetTick() >= s_fs2_ramp_start_after_ms &&
      !s_tempo_ramp_active && !s_tempo_pending) {
    __disable_irq();
    float start_bpm = encTempo.value;
    float target_bpm = s_fs2_target_bpm;
    float diff = target_bpm - start_bpm;
    if (diff * diff > 1e-6f) {
      s_tempo_ramp_active = true;
      s_tempo_ramp_updates_left = kFs2RampUpdates;
      s_tempo_ramp_step_bpm = diff / (float)kFs2RampUpdates;
      s_tempo_pending_bpm = start_bpm + s_tempo_ramp_step_bpm;
      s_tempo_apply_step = global_step + s_tempo_ramp_interval_steps;
      s_tempo_pending = true;
    }
    s_fs2_ramp_start_after_ms = 0;
    __enable_irq();
  }

  bool down = fs2ComboDown();
  if (down && !s_last_fs2_combo) fs2OnStompDown();
  s_last_fs2_combo = down;
}

void bellisTapTempoOnClockTick() {
  if (s_tempo_pending && global_step >= s_tempo_apply_step) {
    float bpm = s_tempo_pending_bpm;
    if (bpm < encTempo.min_val) bpm = encTempo.min_val;
    if (bpm > encTempo.max_val) bpm = encTempo.max_val;
    encTempo.value = bpm;
    bellisRhythmSectionRecalcStepSamples();

    if (s_tempo_ramp_active && s_tempo_ramp_updates_left > 1) {
      s_tempo_ramp_updates_left--;
      s_tempo_pending_bpm = s_tempo_pending_bpm + s_tempo_ramp_step_bpm;
      s_tempo_apply_step = global_step + s_tempo_ramp_interval_steps;
      s_tempo_pending = true;
    } else {
      s_tempo_pending = false;
      s_tempo_ramp_active = false;
      s_tempo_ramp_updates_left = 0;
    }
  }
}
