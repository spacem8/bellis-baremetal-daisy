/*
 * BellisRhythmSection — implementation (hentet fra sketch_mar20b).
 */
#include "BellisRhythmSection.h"
#include "BellisTapTempo.h"
#include "main.h"

int bellis_tdm_nav_page = BELLIS_TDM_NAV_DENSITY;
int bellis_tdm_focus_lane = 0;

int bellis_tes_nav_page = BELLIS_TES_NAV_DENSITY;
int bellis_tes_focus_lane = 0;

void bellisTdmNavReset(void) {
  bellis_tdm_nav_page = BELLIS_TDM_NAV_DENSITY;
  bellis_tdm_focus_lane = 0;
}

void bellisTdmNavOnTap(int encoder_idx) {
  if (bellis_current_mode != MODE_FOCUS_TDM) return;
  if (encoder_idx < 0 || encoder_idx > 3) return;
  int k = encoder_idx;

  if (bellis_tdm_nav_page == BELLIS_TDM_NAV_DENSITY) {
    bellis_tdm_focus_lane = k;
    bellis_tdm_nav_page = BELLIS_TDM_NAV_DESIGNER;
  } else if (bellis_tdm_nav_page == BELLIS_TDM_NAV_DESIGNER) {
    bellis_tdm_nav_page = BELLIS_TDM_NAV_ROTATION;
  } else {
    bellis_tdm_nav_page = BELLIS_TDM_NAV_DENSITY;
  }
}

void bellisTesNavReset(void) {
  bellis_tes_nav_page = BELLIS_TES_NAV_DENSITY;
  bellis_tes_focus_lane = 0;
}

void bellisTesNavOnTap(int encoder_idx) {
  if (bellis_current_mode != MODE_FOCUS_TES) return;
  if (encoder_idx < 0 || encoder_idx > 3) return;
  int k = encoder_idx;

  if (bellis_tes_nav_page == BELLIS_TES_NAV_DENSITY) {
    bellis_tes_focus_lane = k;
    bellis_tes_nav_page = BELLIS_TES_NAV_DESIGNER;
  } else if (bellis_tes_nav_page == BELLIS_TES_NAV_DESIGNER) {
    bellis_tes_nav_page = BELLIS_TES_NAV_ROTATION;
  } else {
    bellis_tes_nav_page = BELLIS_TES_NAV_DENSITY;
  }
}

bool isEuclideanHit(uint32_t step, int pulses, int steps) {
  if (pulses <= 0) return false;
  if (pulses >= steps) return true;
  const uint32_t pulses_u = static_cast<uint32_t>(pulses);
  const uint32_t steps_u = static_cast<uint32_t>(steps);
  return ((step * pulses_u) % steps_u) < pulses_u;
}

int tdm_lane_page[4] = {1, 1, 1, 1};
int mom_lane_page[4] = {1, 1, 1, 1};
int ftg_lane_page[4] = {1, 1, 1, 1};

int step_samples = 8000;
int step_counter = 0;
volatile uint32_t global_step = 0;
static uint32_t step_interval_ms = 10;
static uint32_t last_step_tick_ms = 0;

bool drum_active = true;
bool seq_active = true;

void bellisRhythmSectionRecalcStepSamples() {
  float bpm = encTempo.value;
  if (bpm < encTempo.min_val) bpm = encTempo.min_val;
  if (bpm > encTempo.max_val) bpm = encTempo.max_val;
  step_samples = (int)((60000.0f / bpm) * 12.0f);
  if (step_samples < 1) step_samples = 1;
  step_interval_ms = static_cast<uint32_t>(60000.0f / (bpm * 4.0f));
  if (step_interval_ms < 1U) step_interval_ms = 1U;
}

void bellisRhythmSectionInit() {
  step_counter = 0;
  global_step = 0;
  bellisRhythmSectionRecalcStepSamples();
  last_step_tick_ms = HAL_GetTick();
}

bool bellisRhythmSectionAdvanceOneSample() {
  const uint32_t now = HAL_GetTick();
  if ((now - last_step_tick_ms) >= step_interval_ms) {
    last_step_tick_ms = now;
    global_step++;
    bellisTapTempoOnClockTick();
    return true;
  }
  return false;
}

void bellisRhythmSectionOnAudioSamples(size_t n) {
  (void)n;
  const uint32_t now = HAL_GetTick();
  while ((now - last_step_tick_ms) >= step_interval_ms) {
    last_step_tick_ms += step_interval_ms;
    global_step++;
    bellisTapTempoOnClockTick();
  }
}

void bellisRhythmSectionComputeTesSteps(int s_steps[4], int s_pulses[4]) {
  for (int j = 0; j < 4; j++) {
    s_steps[j] = 4 + (int)(tesDens[j].value * 28.0f);
    s_pulses[j] = (int)(tesDens[j].value * 22.0f);
    if (s_pulses[j] > s_steps[j]) s_pulses[j] = s_steps[j];
  }
}
